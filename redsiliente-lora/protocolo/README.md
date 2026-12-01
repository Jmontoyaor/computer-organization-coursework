# Protocolo Redsiliente en C (trama LoRa, HMAC8, ACK y línea UART)

Librería en **C11** (sin memoria dinámica ni dependencias) con la parte del sistema que
no depende del hardware: la trama que arma el nodo ESP32, las reglas con las que el
gateway STM32 la valida, el ACK y la línea que el gateway manda al PC por **LPUART1 →
ST-LINK (VCP), 115200 8N1**. Incluye SHA-256 y HMAC-SHA256 propios y pruebas en el PC,
entre ellas una prueba de integración por un **pseudo-terminal POSIX** configurado como
el puerto serie real.

Es una **reimplementación limpia** del comportamiento observable de los firmwares del
repositorio de referencia (`firmware/node_reporter` y `firmware/gateway_receiver`) y de
la lectura del puerto en el PC (`backend/app/lora/revision.py`). No contiene código de
ese repositorio; se comparó contra él con un diferencial local (sección 6).

Los encabezados usan enlace C (`extern "C"`), así que se pueden compilar dentro del
firmware Arduino (C++) sin cambios.

| Archivo | Contenido |
|---|---|
| `include/sha256.h`, `src/sha256.c` | SHA-256 según FIPS 180-4 (incremental y de un paso) |
| `include/hmac_sha256.h`, `src/hmac_sha256.c` | HMAC-SHA256 (RFC 2104) y `hmac8_hex` |
| `include/trama.h`, `src/trama.c` | Trama del nodo, validación del gateway, registro de nodos, ACK |
| `include/uart_linea.h`, `src/uart_linea.c` | Línea gateway → PC: formato, emulador del gateway, lector de líneas y clasificador del PC |
| `tests/prueba.h` | Aserciones mínimas propias |
| `tests/test_*.c` | Pruebas (sección 5) |
| `tests/protocolo_cli.c`, `tests/cruce_python.py` | CLI de la librería y cruce contra Python |
| `Makefile` | `make`, `make test`, `make clean` (todo queda en `build/`, ignorado por git) |

## 1. Trama del nodo (aire, nodo → gateway)

Texto ASCII de 10 campos separados por `|`:

```
DEVICE_ID|SEQ|EVENT_CODE|LAT|LON|GPS_FIX|BATT_MV|ACCEL_G|QTY|HMAC8
NODE-02|14|2|5.0714|-75.5246|1|3920|0.48|3|60da5124        (51 bytes)
```

| # | Campo | Cómo lo escribe el nodo | Qué exige el gateway | Qué exige el PC (`revision.py`) |
|---|---|---|---|---|
| 0 | `DEVICE_ID` | `NODE-%02d` (número del nodo) | registrado: `NODE-01` o `NODE-02` | registrado |
| 1 | `SEQ` | `%lu` del contador de 32 bits (persistente en NVS) | 1 a 10 dígitos decimales | `int()` y ≥ 0 |
| 2 | `EVENT_CODE` | un carácter: `0`–`9` o `H` (latido) | `H` o un dígito | `H` o `int()` en 0..9 |
| 3 | `LAT` | `%.4f` | **no se revisa** | `float()` |
| 4 | `LON` | `%.4f` | **no se revisa** | `float()` |
| 5 | `GPS_FIX` | `0` (el firmware actual no tiene GPS) | exactamente `0` o `1` | **no se revisa** |
| 6 | `BATT_MV` | `%d` (ADC × 2) | **no se revisa** | `int()` |
| 7 | `ACCEL_G` | `%.2f` de un `float` (0.02 simulado, 0.65 en el evento 5) | **no se revisa** | `float()` |
| 8 | `QTY` | `%d`, recortado a 0..99 | 1 o 2 dígitos, ≤ 99 | `int()` en 0..99 |
| 9 | `HMAC8` | 8 hex en minúscula | 8 caracteres | igual al calculado, sin distinguir mayúsculas |

**HMAC8** = los 4 primeros bytes de `HMAC-SHA256(llave, texto)` escritos como 8
caracteres hex en **minúscula**, donde `texto` es todo lo anterior al último `|` (los 9
primeros campos, incluido `QTY`). Llave de demostración: `REDSILIENTE_KEY_2026`.

Con esa llave, `trama_construir` reproduce byte a byte el ejemplo de los README
(`...|3|60da5124`), el del líder en el contrato de datos (`...|0|858a6a28`) y cuatro
tramas reales capturadas de las placas (firmadas por mbedTLS en el ESP32).

## 2. ACK (aire, gateway → nodo)

```
ACK|DEVICE_ID|SEQ|HMAC8        HMAC8 sobre "ACK|DEVICE_ID|SEQ"
ACK|NODE-01|14|1dcf7874        (23 bytes)
```

- El gateway lo manda **solo si la firma de la trama es correcta** y copia `DEVICE_ID` y
  `SEQ` tal como llegaron (`ack_construir`).
- El nodo lo compara **exacto** contra `ACK|NODE-%02d|%lu|<hmac8>` (`ack_verificar`):
  no acepta mayúsculas, otro nodo, otro `SEQ` ni bytes de más.

## 3. Validación en el gateway y códigos de error

`trama_validar` primero **sanea** como el gateway (quita `\r`, `\n` y `\0`; cambia todo
byte fuera de 0x20..0x7E por `?`; como mucho 255 bytes) y luego aplica las reglas **en el
mismo orden** que el gateway. Gana la primera que falla. Con un rechazo, la estructura de
salida **no se toca**.

| Código | Motivo (texto del log `# [RECHAZADA] ...`) | Qué hace el gateway |
|---|---|---|
| `TRAMA_OK` | — | reenvía al PC y responde con ACK |
| `TRAMA_FIRMA_INVALIDA` | `HMAC8 invalido, sin ACK` (log `# [FIRMA]`) | **reenvía** al PC, sin ACK |
| `TRAMA_ERR_CAMPOS` | `numero de campos != 10` | rechaza |
| `TRAMA_ERR_DEVICE_ID` | `DEVICE_ID no registrado` | rechaza |
| `TRAMA_ERR_SEQ` | `SEQ no numerico` | rechaza |
| `TRAMA_ERR_EVENT_CODE` | `EVENT_CODE fuera de 0..9 y distinto de H` | rechaza |
| `TRAMA_ERR_GPS_FIX` | `GPS_FIX distinto de 0/1` | rechaza |
| `TRAMA_ERR_QTY` | `QTY fuera de 0..99` | rechaza |
| `TRAMA_ERR_HMAC8` | `HMAC8 no tiene 8 caracteres` | rechaza |
| `TRAMA_ERR_TAMANO` | carga de más de 255 bytes | *(propio de la librería: el gateway no puede recibir más de 255 B y recorta)* |
| `TRAMA_ERR_ARGUMENTO` | argumento inválido | — |

Una firma alterada **no es un rechazo** del gateway: la trama se reenvía al PC (con
`firma_ok = 0`) y no recibe ACK. Por eso `trama_validar` devuelve un código propio y sí
llena la salida.

## 4. Línea UART gateway → PC

- Puerto: LPUART1 (PA2/PA3) → VCP del ST-LINK; **115200 baudios, 8N1**.
- Una línea por mensaje, terminada en **`\r\n`** (`Serial.println` del core STM32duino).
- Datos: la trama saneada + `|RSSI` en dBm enteros (`lroundf`, la mitad se aleja de cero):

  ```
  NODE-02|14|2|5.0714|-75.5246|1|3920|0.48|3|60da5124|-84\r\n      (57 bytes ≈ 4,9 ms)
  ```
- Diagnóstico: empieza por `#` y el PC lo ignora. Por paquete, el gateway escribe en este
  orden (lo reproduce `uart_gateway_procesar`, con el estado de cada nodo):
  `# [NODO] NODE-01 (Lider Palogrande) ONLINE` (primera trama del nodo),
  `# [NODO] NODE-01 SEQ reiniciado` (SEQ menor), la línea de datos y luego
  `# [ACK] ACK|NODE-01|14|1dcf7874 enviado` o `# [FIRMA] NODE-02 SEQ 58: HMAC8 invalido, sin ACK`.
  Un rechazo deja solo `# [RECHAZADA] <motivo> rssi=-70 raw=<trama saneada>`.

Del lado del PC, `uart_lector_agregar` arma líneas hasta `\n` (como `readline()` de
pyserial) y `uart_clasificar` decide con los mismos pasos que `revision.py`: descarta los
bytes ≥ 0x80, hace `strip()` (incluye 0x1C–0x1F, como Python), descarta vacías y `#`,
busca `NODE-\d+(?:\|[^|\s]*){10}` al final de la línea (tolera basura delante), lee los
números con la sintaxis de `int()`/`float()` de Python (signo, `_` entre dígitos, `inf`,
`nan`), verifica la firma y aplica las reglas del backend.

| Clase (`uart_clase`) | Estado en `revision.py` |
|---|---|
| `UART_VACIA`, `UART_DIAGNOSTICO`, `UART_NO_TRAMA` | DESCARTADA |
| `UART_NODO_NO_REGISTRADO`, `UART_CAMPOS_ILEGIBLES`, `UART_FIRMA_INVALIDA` | RECHAZADA |
| `UART_LATIDO` (`EVENT_CODE = H`) | LATIDO |
| `UART_TODO_BIEN` (`EVENT_CODE = 0`) | IGNORADA |
| `UART_LIDER_DESAPARECIDOS` (NODE-01 con 6) | RECHAZADA |
| `UART_COORDENADA_INVALIDA` (LAT fuera de ±90 o LON de ±180, al guardar) | RECHAZADA |
| `UART_REPORTE` | ACEPTADA (DUPLICADA si la base ya tiene ese `SEQ`) |

## 5. Compilar y probar

Requiere `gcc` y `make`; `python3` (solo biblioteca estándar) es opcional para el cruce.

```bash
make -C protocolo test     # desde redsiliente-lora/
```

Compila con `gcc -std=c11 -Wall -Wextra -Werror -pedantic -O2`, corre todo, imprime el
total y termina con error si algo falla.

| Prueba | Qué comprueba |
|---|---|
| `test_sha256` | Vectores de FIPS 180-4: `""`, `"abc"`, el mensaje de 448 bits (dos bloques), el de 896 bits y un millón de `a` (de una vez y en trozos de 1, 55, 63, 64, 65, 1000 y 4096 B); largos 55, 56, 63, 64, 65, 119 y 120 |
| `test_hmac` | RFC 4231 casos 1, 2, 3, 4, 6 y 7; llaves de 0, 64 y 65 bytes; HMAC8 `60da5124` y `1dcf7874` |
| `test_trama` | Trama del README, del contrato y 4 reales byte a byte; recorte de `QTY`; cada rechazo con su código y la salida intacta; orden de las reglas; saneado; 255 vs 256 bytes; firma alterada; ACK (incluido el ejemplo `b8905636` del README del gateway, ver sección 7) |
| `test_uart_pty` | Formato de línea y del log, emulador del gateway (ONLINE, duplicado, hueco, reinicio, firma, rechazo, sin log, sin ACK), clasificador del PC, lector de líneas y **la prueba por pty** |
| `cruce_python.py` | 6100 casos al azar (semilla fija) contra `hashlib`/`hmac` de Python y una referencia en Python con los pasos de `revision.py` |

**Prueba por pty.** Se abre un pseudo-terminal con `posix_openpt`; el PC abre el esclavo
por su ruta `/dev/pts/N`, como abriría `/dev/ttyACM0`, y ambos extremos se configuran
**115200 8N1 en modo crudo** (se verifica leyendo de vuelta el `termios`). Un proceso hijo
hace de gateway: pasa por la librería una sesión realista (arranque `# [LoRa] OK  f=915.0
MHz ...`, reportes de NODE-01 y NODE-02, un reintento, un latido, una trama firmada con
otra llave, un paquete rechazado, un `TODO_BIEN`, una línea cortada y bytes basura antes de
una línea) y la escribe por el maestro en trozos de 1 a 200 bytes al ritmo de 115200
baudios. El padre lee, arma y clasifica. Se comprueba que llegan los mismos bytes (el
enlace no traduce `\r\n`), los conteos por clase, los campos leídos (nodo, `SEQ`, RSSI;
−66,5 dBm llega como −67) y que el PC ve la desconexión al cerrarse el maestro.

### Resultados (observados en el PC de desarrollo, Ubuntu 24.04, gcc 13.3, Python 3.12)

```
test_sha256      29 pasaron, 0 fallaron
test_hmac        13 pasaron, 0 fallaron
test_trama      254 pasaron, 0 fallaron
pty ok: 1077 bytes a 115200 8N1, 22 lineas
test_uart_pty   174 pasaron, 0 fallaron
  cruce sha256         600/600 iguales a Python
  cruce hmac           1500/1500 iguales a Python
  cruce trama          1200/1200 iguales a Python
  cruce ack            300/300 iguales a Python
  cruce clasificacion  2500/2500 iguales a Python
cruce_python   6100 pasaron, 0 fallaron
TOTAL: 6570 verificaciones, 6570 pasaron, 0 fallaron
RESULTADO: OK
```

Las pruebas se escribieron antes que la implementación: con funciones vacías el mismo
`make test` dio **152 pasaron, 6387 fallaron** (fase roja).

## 6. Diferencial contra el firmware de referencia (local, no versionado)

En un directorio temporal fuera del repositorio se compiló con `g++` en el PC el código
del repositorio de referencia (`hmac_sha256.cpp`, `message_processor.cpp` y
`node_registry.cpp` del gateway, con un *stub* mínimo de Arduino que reproduce
`Serial.print`/`println` y el `strtol` de 32 bits del STM32) y se comparó con esta
librería sobre las mismas entradas al azar:

| Comparación | Casos | Iguales |
|---|---|---|
| `hmacSha256` / `hmac8Hex` del gateway vs `hmac_sha256` / `hmac8_hex` (mensajes de 0 a 400 B, con 59–75 casos de cada largo 0, 1, 55, 56, 63, 64, 65, 119, 120, 128 y 300; llaves de 0 a 200 B) | 3000 + 3000 | 6000 |
| `MessageProcessor::process` vs `uart_gateway_procesar` (5000 paquetes seguidos, con estado: válidos, reintentos, huecos, reinicios, `SEQ` > 2³¹, firmas malas, campos cambiados, bytes de control, recortes, > 255 B): resultado, **texto exacto escrito al puerto** y ACK | 5000 | 5000 |
| Formato de `sendFrame()` del nodo vs `trama_construir` | 3000 | 3000 |
| `ackMatches()` del nodo vs `ack_verificar` | 2000 | 2000 |
| **Total** | **16000** | **16000 (0 diferencias)** |

El resultado es el mismo con `char` con signo (x86) y sin signo (como en ARM).

## 7. Hallazgos al contrastar nodo, gateway, PC y documentación

1. El ejemplo `ACK|NODE-01|14|b8905636` del README del gateway (y de `GATEWAY_SERIAL.md`)
   está mal: con la llave de demo el ACK de `SEQ` 14 es `1dcf7874`; `b8905636` es el de
   **`SEQ` 70**.
2. El latido de ejemplo de `GATEWAY_SERIAL.md` (`NODE-01|7|H|...|0|128aac9a`) tampoco
   coincide: su HMAC8 con la llave de demo es `c073449f`.
3. Firma mala: el gateway la reenvía al PC sin ACK, y el contrato dice que el backend la
   "marca como no verificada", pero `revision.py` la **rechaza** (no la guarda).
4. Mayúsculas en el HMAC8: el gateway (`strcasecmp`) y `revision.py` (`.lower()`) las
   aceptan; `gateway_monitor.py` y el ejemplo de `GATEWAY_SERIAL.md` comparan exacto; el
   nodo compara el ACK exacto (`strcmp`).
5. El gateway no revisa `LAT`, `LON`, `BATT_MV` ni `ACCEL_G` (reenvía `norte` como latitud)
   y el backend no revisa `GPS_FIX`: cada lado deja pasar algo que el otro rechazaría.
6. `gateway_monitor.py` usa `[^|\s]+` sin exigir el fin de línea: muestra líneas de 12 o
   más campos que `revision.py` descarta, y no acepta campos vacíos que `revision.py` sí.
7. El modo `test_rx` del nodo imprime `trama|RSSI` con `\n`, mientras el gateway termina
   en `\r\n`.
8. El gateway acepta `SEQ` con ceros a la izquierda (`014`) y lo copia así en el ACK; el
   nodo espera `%lu` (`14`), así que no lo reconocería (el nodo nunca manda ceros).
9. El gateway acepta `SEQ` de hasta 10 dígitos (9 999 999 999 > 2³²) y lo convierte con
   `strtol` a `int32_t`: en el STM32 satura en 2 147 483 647, así que el conteo de
   duplicados y perdidos deja de servir por encima de 2³¹ (en la práctica inalcanzable).
10. El contrato habla de "unos 65 bytes" por trama; las reales miden 51–52 bytes.
11. El ejemplo de trama de los README lleva `GPS_FIX = 1` y `ACCEL_G = 0.48`, valores que
    el firmware actual nunca envía (siempre `0` y 0.02/0.65); la firma del ejemplo sí es
    correcta.
12. `hmac_sha256.h` del gateway menciona `tools/hosttest`, que no está en el código
    entregado; los "1244 casos" de la sección 9 del README principal no se pueden
    repetir con él (el diferencial de la sección 6 los reemplaza).
13. El comentario de `main.cpp` y el `platformio.ini` del gateway dicen USART2; el
    `Serial` de esa placa es LPUART1 (ya anotado en la sección 10 del README principal).
14. La sección 9 del README principal escribe `# [LoRa] OK f=915.0 MHz BW=...` con un
    espacio; el firmware escribe dos (`OK  f=`, `MHz  BW=`).

## 8. Límites

- No se emulan las tareas por tiempo del gateway (`# [STATS]` cada 30 s, `OFFLINE` a los
  11 min) ni la base de datos del backend (`DUPLICADA` depende de lo ya guardado).
- El nodo firma con mbedTLS; aquí se usa el HMAC propio, comprobado contra Python, contra
  el del gateway y contra cuatro tramas reales firmadas por el ESP32.
- `uart_clasificar` descarta líneas de más de 1023 caracteres ASCII (Python no tiene
  límite); el lector arma líneas de hasta 511 y marca las más largas.
- Todo se verificó en el PC: no hay medición sobre las placas.
