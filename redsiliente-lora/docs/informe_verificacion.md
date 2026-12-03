# Informe técnico: Redsiliente — verificación de firmware y comunicación

Análisis del proyecto `redsiliente-lora`, complemento con lo pedido en clase (dos
firmwares ESP32 y STM32, tipos de test, comunicación gateway–UART, proyecto en C,
conexiones) y **matriz de verificación** al final, separada en *Test → Software* y
*Test → Firmware*. Versión PDF: [`informe/informe_verificacion.pdf`](informe/informe_verificacion.pdf).

> Todos los resultados de este documento se obtuvieron ejecutando las pruebas en el PC de
> desarrollo (Ubuntu, gcc 13, Python 3.12, PlatformIO, Renode 1.17.1). Lo que necesita las
> placas y el analizador lógico queda marcado **PENDIENTE (hardware)**.

## 1. Objetivos

### 1.1 Objetivo general

Verificar los firmwares del proyecto Redsiliente (nodo ESP32 y gateway STM32L072) y su comunicación hasta el PC, con pruebas ejecutables cuyos resultados queden registrados en una matriz de verificación.

### 1.2 Objetivos específicos

- Contar los periféricos, las líneas (de código y de señal) y las entradas de cada firmware.
- Describir cada conexión del sistema y su tipo.
- Documentar y probar la comunicación serie gateway → PC (LPUART1, 115200 8N1).
- Escribir en C la lógica que no depende del hardware y probarla en el PC.
- Clasificar los tipos de test de firmware y aplicar los que no requieren las placas.
- Reunir los resultados en una matriz de verificación separada en *Test → Software* y *Test → Firmware*.

## 2. Resumen

Redsiliente es una red de reporte de daños para emergencias sin señal celular: dos
**nodos ESP32** (LILYGO T3 v1.6.1) envían reportes por **LoRa P2P a 915 MHz** a un
**gateway STM32L072** (B-L072Z-LRWAN1), que los reenvía por **UART (LPUART1 → ST-LINK →
USB)** al PC del PMU. En esta rama se agregó:

Tabla: Aportes de esta rama y su resultado.

| Aporte | Dónde | Resultado |
|---|---|---|
| Lógica del firmware STM32 pasada a **C** con pruebas en el PC | `firmware/gateway_cli_pwm/src/*.c`, `test/host/` | 54 pruebas, 439 verificaciones, 0 fallas |
| **Librería del protocolo en C** (trama, HMAC-SHA256, ACK, línea UART) con pruebas | `protocolo/` | 6570 de 6570 verificaciones |
| Prueba de la **comunicación UART** por pseudo-terminal a 115200 8N1 | `protocolo/tests/test_uart_pty.c` | 174 de 174 |
| Diferencial contra el firmware original (privado, local) | no versionado | 16 000 de 16 000 iguales |
| **Veredicto automático** de la simulación en Renode | `firmware/gateway_cli_pwm/sim/verificar_simulacion.py` | PASA 12 / 12 casos verificables |
| Compilación de los 3 firmwares sin advertencias | PlatformIO | OK (tamaños en la sec. 5) |
| Este informe (md + PDF) | `docs/` | — |

## 3. Análisis del repositorio

Tabla: Partes del repositorio y su estado antes de esta rama.

| Parte | Qué es | Estado antes de esta rama |
|---|---|---|
| `README.md` | Documento del proyecto: conexión, bloques, máquina de estados, pines, SX1276, periféricos, librerías, materiales, depuración, guía STM32 | Completo; capturas de Logic 2 pendientes |
| `firmware/gateway_cli_pwm/` | Firmware de la guía *"STM32, PWM, CLI y código limpio"* sobre la placa del gateway: reloj 32 MHz, PWM en TIM3_CH2, fade gamma, botón con antirrebote, CLI por LPUART1, ADC, SPI al SX1276 | Arduino **C++**, sin pruebas automáticas |
| `firmware/gateway_cli_pwm/sim/` | Simulación en Renode (STM32L072 emulado) con sonda en PB5 | Registraba salidas, **sin criterio de pasa / falla** |
| `img/`, `tools/generar_figuras.py` | Figuras y cálculo de tiempo en aire / PSC-ARR | Completo |
| Firmware del nodo ESP32 y del receptor LoRa | `OMANROQUI/Redsiliente` (**privado**): `firmware/node_reporter`, `firmware/gateway_receiver` | Solo referenciados; no están en este repo público |

Commits de esta rama (`feat/redsiliente-verificacion`):

Tabla: Commits de la rama.

| Commit | Contenido |
|---|---|
| `4c18dab` | `refactor(gateway_cli_pwm)`: lógica independiente del hardware a módulos C + pruebas en el PC |
| `78c6226` | `feat(protocolo)`: librería C del protocolo y sus pruebas (unitarias, pty, cruce con Python) |
| `2624ea0` | `test(gateway_cli_pwm)`: veredicto automático de la simulación en Renode |
| (este) | `docs`: métricas, informe md + PDF |

## 4. Contraste con lo pedido

Tabla: Contraste entre lo pedido y el repositorio.

| Punto pedido | Qué había en el repo | Qué se agregó | Estado |
|---|---|---|---|
| Firmware – 2 (ESP32, STM32): periféricos #, líneas #, entradas # | Tablas de pines y periféricos sin conteos; el ESP32 fuera del repo | Conteos por firmware: periféricos, líneas de código y líneas de señal, entradas y salidas (sec. 5); script `tools/metricas_firmware.py` | Cumplido |
| Tipo de test de firmware | Simulación sin veredicto; pruebas de campo históricas | Clasificación de 8 tipos y cuáles se aplicaron (sec. 9) | Cumplido |
| Comunicación gateway – UART | Formato descrito en el README | Contrato completo, librería C y prueba por pseudo-terminal 115200 8N1 (sec. 7) | Cumplido (falta captura real en Logic 2) |
| Proyecto → C | Todo en C++/Arduino | Lógica de `gateway_cli_pwm` y protocolo en C11 con enlace C (sec. 8) | Cumplido |
| Matriz de verificación (al final) con Test → Software y Test → Firmware | No existía | Sec. 14 | Cumplido |
| Conexiones / tipo de conexiones | Diagrama y tablas de pines | Tabla de cada enlace con su tipo (sec. 6) | Cumplido |
| Documento | README | Este informe en md y PDF | Cumplido |

## 5. Los dos firmwares: periféricos, líneas y entradas

**Cómo se interpretó "Líneas".** Se dan las dos lecturas: **líneas de código** (contadas
con `tools/metricas_firmware.py`: sin líneas en blanco ni de solo comentario) y **líneas de
señal** (pines del microcontrolador usados). Las entradas y salidas se cuentan sobre las
líneas de señal; un pin bidireccional (I2C SDA, SWDIO) se cuenta aparte.

### 5.1 Nodo — ESP32 (`node_reporter`, LILYGO T3 v1.6.1)

Tabla: Nodo ESP32: periféricos, líneas y entradas.

| Concepto | Cantidad | Detalle |
|---|---|---|
| Periféricos internos del MCU | **6** | VSPI, I2C, UART0, GPIO, ADC1 (canal 7), NVS (flash) |
| Dispositivos externos | 3 | SX1276 (radio), OLED SSD1306, teclado 4x4 |
| Líneas de código | **417** (516 totales) | 2 archivos `.cpp` (`main.cpp` + `tools/keytest.cpp`) |
| Líneas de señal | **20** | 4 SPI + RESET + DIO0 + DIO1 + 2 I2C + ADC + 8 teclado + 2 UART0 |
| Entradas | **9** | IO19 MISO, IO26 DIO0, IO33 DIO1, IO35 ADC batería, IO14 / IO12 / IO13 / IO15 filas, IO3 RX |
| Salidas | **10** | IO5 SCK, IO27 MOSI, IO18 NSS, IO23 RESET, IO22 SCL, IO2 / IO0 / IO4 / IO25 columnas, IO1 TX |
| Bidireccionales | 1 | IO21 SDA |
| Compilación (PlatformIO, `nodo_01`) | RAM 25 332 B (7,7 %), Flash 364 470 B (27,8 %) | 0 advertencias; también `nodo_02`, `test_rx`, `keytest` |

Derivación: 9 + 10 + 1 = 20 líneas de señal (tabla "Nodo (ESP32)" de la sec. 4 del README).

### 5.2 Gateway — STM32L072 (`gateway_receiver`, B-L072Z-LRWAN1)

Tabla: Gateway STM32L072: periféricos, líneas y entradas.

| Concepto | Cantidad | Detalle |
|---|---|---|
| Periféricos internos del MCU | **5** | SPI1, LPUART1, GPIO, EXTI, SWD (depuración) |
| Dispositivos externos / del módulo | 4 | SX1276, TCXO 32 MHz, conmutador de antena, LEDs LD1 / LD3 / LD4 |
| Líneas de código | **771** (1114 totales) | 12 archivos (`.cpp` 604, `.h` 167) |
| Líneas de señal | **18** | 3 SPI1 + NSS + RESET + DIO0 + DIO1 + TCXO + 3 antena + 2 LPUART1 + 3 LEDs + 2 SWD |
| Entradas | **4** | PA6 MISO, PB4 DIO0 (EXTI), PB1 DIO1, PA3 RX |
| Salidas | **12** | PA7 MOSI, PB3 SCK, PA15 NSS, PC0 RESET, PA12 TCXO, PA1 / PC1 / PC2 antena, PA2 TX, PB5 / PB6 / PB7 LEDs |
| Depuración | 2 | PA13 SWDIO (bidireccional), PA14 SWCLK |
| Compilación | RAM 4004 B (19,6 %), Flash 60 668 B (30,9 %) | 0 advertencias |

Derivación: 4 + 12 + 2 = 18 (PA5/LD2 no se usa: comparte pin con DIO4).

### 5.3 Firmware de la guía — STM32L072 (`gateway_cli_pwm`, misma placa)

Tabla: Firmware de la guía en el STM32L072: periféricos, líneas y entradas.

| Concepto | Cantidad | Detalle |
|---|---|---|
| Periféricos internos del MCU | **6** | RCC (+MCO), TIM3 (PWM), GPIO, LPUART1, ADC1, SPI1 |
| Líneas de código | **1248** (1751 totales) | 30 archivos: `.c` 277, `.cpp` 685, `.h` 286 |
| Líneas de señal | **11** | PB5 PWM, PB2 botón, PA8 MCO, PA2 / PA3 UART, PB3 / PA6 / PA7 SPI1, PA15 NSS, PC0 RESET, PA12 TCXO |
| Entradas | **3** (+2 internas) | PB2 botón, PA3 RX, PA6 MISO; ADC: VREFINT y sensor de temperatura (sin pin) |
| Salidas | **8** | PB5, PA8, PA2, PB3, PA7, PA15, PC0, PA12 |
| Compilación | RAM 2036 B (9,9 %), Flash 46 168 B (23,5 %) | 0 advertencias (antes del paso a C: 46 052 B) |

La librería `protocolo/` (C, independiente de placa) suma **940** líneas de código
(`.c` 737, `.h` 203).

## 6. Conexiones y tipo de conexiones

Tabla: Conexiones del sistema y su tipo.

| Enlace | Extremos | Tipo | Sincronía / dúplex | Topología | Medio | Velocidad / nivel |
|---|---|---|---|---|---|---|
| Teclado 4x4 | ESP32 IO14 / 12 / 13 / 15 (filas, entrada pull-up) ↔ IO2 / 0 / 4 / 25 (columnas, salida) | Paralelo, matriz por barrido | — (sondeo, antirrebote 30 ms) | Matriz 4x4 | Cable dupont externo (8 hilos) | 3,3 V CMOS |
| SPI nodo | ESP32 VSPI ↔ SX1276 | Serie | Síncrono, full dúplex | Punto a punto (maestro–esclavo, NSS) | Pistas de la PCB | 2 MHz, modo 0, 3,3 V |
| I2C | ESP32 IO21 / IO22 ↔ OLED SSD1306 (0x3C) | Serie | Síncrono, semidúplex | Bus de 2 hilos con direcciones | PCB | 400 kHz típ., drenador abierto |
| ADC batería | Divisor 100k / 100k → IO35 | Analógico | — | Punto a punto | PCB | 12 bits, 0–3,3 V (×2) |
| UART0 | ESP32 IO1 / IO3 ↔ puente USB ↔ PC | Serie | Asíncrono, full dúplex | Punto a punto | PCB + cable USB | 115200 8N1 |
| DIO0 / DIO1 | SX1276 → ESP32 IO26 / IO33 / STM32 PB4 / PB1 | Digital discreta | Interrupción (EXTI en el gateway) / sondeo (nodo) | Punto a punto | PCB / interno al módulo | Flanco de subida |
| Radio LoRa | SX1276 nodo ↔ SX1276 gateway | RF, serie | Asíncrono por paquetes, **semidúplex** | Estrella (nodos → gateway) | Inalámbrico 915 MHz | SF7, BW 125 kHz, CR 4 / 5 ≈ 5,5 kbit / s |
| SPI1 gateway | STM32 PA7 / PA6 / PB3 + PA15 ↔ SX1276 | Serie | Síncrono, full dúplex | Punto a punto | Interno al módulo Murata | 2 MHz, modo 0 |
| TCXO / antena | STM32 PA12, PA1, PC1, PC2 → TCXO y conmutador RF | Digital de control | — | Punto a punto | Interno al módulo | 3,3 V |
| **LPUART1 (gateway → PC)** | STM32 PA2 / PA3 ↔ ST-LINK V2-1 (VCP) ↔ USB ↔ PC | Serie | **Asíncrono, full dúplex** | Punto a punto | PCB + cable micro-USB (CN7) | **115200 8N1**, BRR = 71111 |
| SWD | ST-LINK ↔ STM32 PA13 / PA14 | Serie | Síncrono, semidúplex (SWDIO) | Punto a punto | PCB | Depuración / programación |
| LEDs | STM32 PB5 / PB6 / PB7 → LD1 / LD3 / LD4 | Digital | Salida temporizada | Punto a punto | PCB | 3,3 V |
| PWM | TIM3_CH2 → PB5 (LD1) | Digital, ancho de pulso | Salida periódica | Punto a punto | PCB | 1 Hz–100 kHz |
| Botón B1 | PB2 ← pulsador | Digital | Entrada (sondeo + antirrebote 20 ms) | Punto a punto | PCB | 3,3 V |
| MCO | RCC → PA8 | Reloj | Salida continua | Punto a punto | PCB → punta del analizador | SYSCLK / 16 = 2 MHz |

## 7. Comunicación gateway – UART

- **Periférico:** LPUART1 en PA2 (TX) / PA3 (RX), función alternativa AF6. En esta placa el
  `Serial` de STM32duino es LPUART1, no USART2 (los comentarios del firmware privado dicen
  USART2; ver sec. 10).
- **Formato:** 115200 baudios, 8 bits, sin paridad, 1 de parada. `BRR = 256·32 MHz/115200 = 71111`.
- **Línea de datos:** la trama recibida por LoRa + `|RSSI` + `\r\n`:
  ```
  NODE-02|14|2|5.0714|-75.5246|1|3920|0.48|3|60da5124|-84\r\n   (57 B ≈ 4,9 ms a 115200)
  ```
  Trama: `DEVICE_ID|SEQ|EVENT_CODE|LAT|LON|GPS_FIX|BATT_MV|ACCEL_G|QTY|HMAC8`;
  `HMAC8` = 4 primeros bytes de HMAC-SHA256 sobre los 9 primeros campos, en hex minúscula.
- **Diagnóstico:** líneas que empiezan con `#` (`# [LoRa] OK ...`, `# [NODO] ... ONLINE`,
  `# [ACK] ... enviado`, `# [FIRMA] ... sin ACK`, `# [RECHAZADA] ...`); el PC las descarta.
- **ACK por radio:** `ACK|NODE-01|14|1dcf7874`, solo si la firma es correcta.

**Cómo se probó** (detalle en [`protocolo/README.md`](../protocolo/README.md)):

Tabla: Pruebas de la comunicación gateway–UART.

| Prueba | Qué hace | Resultado |
|---|---|---|
| `test_uart_pty` | Abre un pseudo-terminal, configura ambos extremos a 115200 8N1 crudo; un proceso "gateway" escribe una sesión realista en trozos de 1–200 B al ritmo de 115200; el "PC" lee, arma líneas y clasifica | 174 / 174; 1077 B y 22 líneas íntegras; detecta la desconexión |
| `cruce_python.py` | 6100 casos al azar contra `hashlib`/`hmac` de Python y la lógica del backend | 6100 / 6100 |
| Diferencial local | El `MessageProcessor::process` original (compilado en el PC con g++) vs la librería C: 5000 paquetes, texto serie y ACK | 5000 / 5000 iguales |

## 8. Proyecto en C

Decisión: la lógica que no depende del hardware se escribió en **C11** con enlace C
(`extern "C"` en los `.h`), y el pegamento con Arduino/HAL (HardwareTimer, `Serial`,
`digitalRead`, SPI) queda en C++ porque el core STM32duino es C++. Así la misma lógica corre
en el STM32 y en el PC, donde se prueba con `gcc -std=c11 -Wall -Wextra -Werror -pedantic`.

Tabla: Módulos escritos en C.

| Módulo C | Origen | Qué hace |
|---|---|---|
| `pwm_timing.c` | `pwm.cpp` | PSC / ARR / CCR mínimos para f y duty pedidos |
| `brightness.c` | `brightness.cpp` | Curvas lineal y gamma 2.2 |
| `button_fsm.c` | `button.cpp` | Máquina de 4 estados con antirrebote de 20 ms |
| `line_buffer.c` | `serial_line.cpp` | Armado de líneas (CR / LF / CRLF, retroceso, límite de 64) |
| `cli_parse.c` | `cli.cpp` | Separación en palabras y validación de números |
| `clock_decode.c` | `system_clock.cpp` | Decodificación de los campos de RCC |
| `application.c` | `application.cpp` | Modos LEVEL / MANUAL / FADE |
| `protocolo/` (`sha256.c`, `hmac_sha256.c`, `trama.c`, `uart_linea.c`) | nuevo | Contrato nodo ↔ gateway ↔ PC |

Comprobación de que el paso a C **no cambió el comportamiento**: el firmware compila sin
advertencias y, ejecutado en Renode, la salida de la terminal (`uart.txt`) es **idéntica
byte a byte** a la de antes del cambio y PB5 tiene los mismos 1172 flancos en el mismo orden
(desplazados entre 0,17 y 1,77 µs de tiempo virtual).

## 9. Tipos de test de firmware

Tabla: Tipos de test de firmware.

| Tipo | Qué verifica | Herramienta | Aplicado |
|---|---|---|---|
| Unitario en el PC (*host*) | Lógica pura: cálculos, máquinas de estado, parsers | gcc + `make` | **Sí** — 54 + 4 suites |
| Integración de comunicación | Enlace serie real del SO (tty) con la librería en ambos extremos | pseudo-terminal POSIX | **Sí** |
| Cruce con referencia | Resultados contra una implementación independiente | Python `hashlib`/`hmac` | **Sí** |
| Diferencial | La reimplementación C contra el firmware original | g++ + stubs de Arduino | **Sí** (local) |
| Compilación / estático | Que compila para el MCU real, sin advertencias, y cabe en memoria | PlatformIO `-Wall` | **Sí** — 3 firmwares |
| Simulación (emulador) | El `.elf` real corriendo en un STM32L072 emulado | Renode 1.17.1 + veredicto automático | **Sí** — 12 / 12 |
| *Hardware in the loop* | Señales en la placa: PWM, MCO, UART, SPI | Saleae Logic 2 | **Pendiente** (requiere placas) |
| Prueba de campo | Sistema completo con las 3 placas | Placas + PC | Histórica (README sec. 9) |

## 10. Hallazgos

Al contrastar nodo, gateway, PC y documentación (evidencia en `protocolo/README.md` sec. 7):

1. El ejemplo de ACK `ACK|NODE-01|14|b8905636` del README privado es incorrecto: con la llave de demo vale `1dcf7874`; `b8905636` corresponde a `SEQ = 70`.
2. El ejemplo de latido de `GATEWAY_SERIAL.md` tiene una firma que no corresponde (debería ser `c073449f`).
3. Una trama con firma inválida: el gateway la **reenvía** sin ACK; la documentación dice que el backend la marca "no verificada", pero `revision.py` la **rechaza**.
4. `HMAC8` en mayúsculas: lo aceptan el gateway y el backend, no `gateway_monitor.py` ni el nodo.
5. Validaciones asimétricas: el gateway no revisa LAT/LON/BATT_MV/ACCEL_G; el backend no revisa GPS_FIX.
6. `gateway_monitor.py` usa otra expresión regular que `revision.py` (acepta 12+ campos, rechaza vacíos).
7. El modo `test_rx` del nodo termina en `\n`; el gateway en `\r\n`.
8. `SEQ` con ceros a la izquierda: el gateway lo acepta y lo devuelve en el ACK, el nodo no lo reconocería (latente).
9. `SEQ` > 2³¹−1 satura en `strtol` del STM32 (contador de 32 bits sin signo en el nodo).
10. El contrato dice ~65 B por trama; las reales miden 51–52 B.
11. Los comentarios del gateway privado dicen USART2; el `Serial` real es LPUART1.

## 11. Pendientes y limitaciones

- **Captura con Logic 2 sobre las placas** (PWM, MCO 2 MHz, UART, SPI del nodo): pendiente.
- Renode no modela el **MCO**, el **SX1276** ni los canales internos del **ADC**: casos 11–13 quedan *no verificables en emulador*.
- `pwm_simulado.png` es la figura anterior al paso a C (no hay `matplotlib` en el PC); las mediciones numéricas sí son nuevas.
- El código del nodo ESP32 y del receptor LoRa es **privado**: aquí solo hay su contrato reimplementado en C; la compilación y el diferencial contra ese código se hicieron localmente.

## 12. Cómo reproducir

```bash
cd redsiliente-lora
make -C firmware/gateway_cli_pwm/test/host                 # pruebas de la lógica STM32 en C
make -C protocolo test                                     # protocolo, UART por pty, cruce con Python
(cd firmware/gateway_cli_pwm && pio run)                   # compilación para el STM32L072
python3 firmware/gateway_cli_pwm/sim/correr_simulacion.py --renode <ruta>/renode   # simulación + veredicto
python3 tools/metricas_firmware.py firmware/gateway_cli_pwm protocolo             # líneas de código
```

## 13. Conclusiones

- La lógica del firmware STM32 que no depende del hardware quedó en C y se prueba en el PC en segundos: 54 pruebas y 439 verificaciones sin fallas. Al ejecutar el firmware en Renode, la salida es idéntica a la de antes del cambio, así que el paso a C no alteró el comportamiento.
- El contrato nodo → gateway → PC quedó escrito en una librería C y comprobado de tres formas independientes: vectores normativos (FIPS 180-4, RFC 4231), cruce con Python (6100 casos) y diferencial contra el firmware original (16 000 casos), todas sin diferencias.
- La comunicación gateway–UART se probó a 115200 8N1 sobre un pseudo-terminal real del sistema operativo, con las líneas de datos y de diagnóstico que escribe el gateway.
- La simulación pasó de registrar salidas a dar un veredicto automático con tolerancias explícitas: 12 de 12 casos verificables pasan.
- Contrastar el código con la documentación reveló 11 inconsistencias, entre ellas un ejemplo de ACK con la firma equivocada y una política distinta para tramas con firma inválida en el gateway y en el backend.
- Lo que falta depende del hardware: la captura con Logic 2 sobre las placas y la verificación del MCO, el SX1276 y el ADC, que el emulador no modela.

## 14. Matriz de verificación

Métodos: **I** inspección, **A** análisis, **D** demostración, **P** prueba.

### 14.1 Test → Software (lógica y comunicación, ejecutadas en el PC)

Tabla: Matriz de verificación: Test → Software.

| ID | Requisito | Componente | Método | Test | Criterio | Resultado observado | Estado |
|---|---|---|---|---|---|---|---|
| SW-01 | PSC / ARR / CCR correctos de 1 Hz a 100 kHz | STM32 `pwm_timing.c` | P | `test/host` `pwm_timing` (8 pruebas) | Tabla sec. 5 del README del firmware | 500 Hz → 0 / 63999 / 32000; 1 Hz → 488 / 65439 / 32720; rangos rechazados | PASA |
| SW-02 | Curvas gamma 2.2 y lineal | STM32 `brightness.c` | P | `brightness` (5) | CCR 0 / 928 / 4256 / 10400 / 19584 / 32000 | Iguales | PASA |
| SW-03 | Un evento por pulsación con antirrebote 20 ms | STM32 `button_fsm.c` | P | `button_fsm` (9) | 8 flancos, 3 rebotes → 1 pulsación | Igual | PASA |
| SW-04 | Líneas con CR / LF / CRLF, retroceso, máx. 64 | STM32 `line_buffer.c` | P | `line_buffer` (8) | 64 aceptados, 65 → error y recupera | Igual | PASA |
| SW-05 | Validación de argumentos de la CLI | STM32 `cli_parse.c` | P | `cli_parse` (7) | Solo dígitos, máx. 9; máx. 4 palabras | Igual | PASA |
| SW-06 | Decodificación de RCC | STM32 `clock_decode.c` | P | `clock_decode` (6) | Divisores AHB / APB y reloj de timers | Igual | PASA |
| SW-07 | Modos LEVEL / MANUAL / FADE y ciclo 0→…→100→0 | STM32 `application.c` | P | `application` (11) | Ciclo y fade de 4 s | Igual | PASA |
| SW-08 | Total lógica STM32 | STM32 | P | `make -C firmware/gateway_cli_pwm/test/host` | 0 fallas | 54 pruebas, 439 verificaciones, 0 fallas | PASA |
| SW-09 | SHA-256 según FIPS 180-4 | `protocolo/sha256.c` | P | `test_sha256` | Vectores NIST | 29 / 29 | PASA |
| SW-10 | HMAC-SHA256 según RFC 2104 / 4231 | `protocolo/hmac_sha256.c` | P | `test_hmac` | RFC 4231 casos 1–4, 6, 7 | 13 / 13 | PASA |
| SW-11 | Trama de 10 campos y HMAC8 como el nodo; validación como el gateway | `protocolo/trama.c` | P | `test_trama` | Ejemplo `...|60da5124` byte a byte; cada rechazo con su código | 254 / 254 | PASA |
| SW-12 | ACK `ACK|ID|SEQ|HMAC8` | `protocolo/trama.c` | P | `test_trama` | `ACK|NODE-01|14` → `1dcf7874` | Igual | PASA |
| SW-13 | Línea UART `trama|RSSI\r\n` y clasificación en el PC | `protocolo/uart_linea.c` | P | `test_uart_pty` (parte unitaria) | Formato y clases de `revision.py` | Incluido en 174 / 174 | PASA |
| SW-14 | Comunicación gateway–PC a 115200 8N1 | `protocolo` + tty POSIX | P | `test_uart_pty` (pty) | Bytes íntegros, conteos por clase, desconexión | 1077 B, 22 líneas; 174 / 174 | PASA |
| SW-15 | Coincidencia con una referencia independiente | `protocolo` | A / P | `cruce_python.py` | 0 diferencias | 6100 / 6100 | PASA |
| SW-16 | Equivalencia con el firmware original | `protocolo` vs firmware privado | A / P | Diferencial local (no versionado) | 0 diferencias | 16 000 / 16 000 | PASA |
| SW-17 | Total protocolo | `protocolo` | P | `make -C protocolo test` | 0 fallas | 6570 / 6570 | PASA |

### 14.2 Test → Firmware (binario para el MCU, emulador y placa)

Tabla: Matriz de verificación: Test → Firmware.

| ID | Requisito | Componente | Método | Test | Criterio | Resultado observado | Estado |
|---|---|---|---|---|---|---|---|
| FW-01 | Compila para el ESP32 sin advertencias | Nodo `node_reporter` | P | `pio run` (4 entornos) | SUCCESS, 0 warnings | RAM 25 332 B (7,7 %), Flash 364 470 B (27,8 %) | PASA |
| FW-02 | Compila para el STM32L072 | Gateway `gateway_receiver` | P | `pio run` | SUCCESS, 0 warnings | RAM 4004 B (19,6 %), Flash 60 668 B (30,9 %) | PASA |
| FW-03 | Compila tras el paso a C | `gateway_cli_pwm` | P | `pio run` | SUCCESS, 0 warnings | RAM 2036 B (9,9 %), Flash 46 168 B (23,5 %) | PASA |
| FW-04 | `help` lista los comandos | `gateway_cli_pwm` | P (Renode) | Caso 1 | 16 usos | 16 de 16 | PASA |
| FW-05 | `status` desde registros | ídem | P (Renode) | Caso 2 | 32 MHz, TIM3 CH2 | 32000000 Hz, PSC=0 ARR=31999 | PASA |
| FW-06 | `set frequency 500` | ídem | P (Renode) | Caso 3 | ARR = 63999 | Igual; salida en 0 (duty 0 %) | PASA |
| FW-07 | 500 Hz 50 % | ídem | P (Renode) | Caso 4 | 2 ms / 1 ms ±0,1 % | 2,0000 ms / 1000,00 µs (50,00 %) | PASA |
| FW-08 | 1 kHz conserva duty | ídem | P (Renode) | Caso 5 | 1 ms / 500 µs | 999,97 µs / 500,00 µs | PASA |
| FW-09 | 1 kHz 25 % | ídem | P (Renode) | Caso 6 | 250 µs | 250,00 µs (25,00 %) | PASA |
| FW-10 | Comando desconocido no altera el PWM | ídem | P (Renode) | Caso 7 | Error y PWM igual | Error; 25,00 % | PASA |
| FW-11 | Rechazo de entradas inválidas | ídem | P (Renode) | Caso 8 | Error con rango | 6 rechazadas, incl. línea > 64 | PASA |
| FW-12 | Botón: una pulsación | ídem | P (Renode) | Caso 9 | 1 evento con rebotes | 8 flancos, 1 pulsación, 3 rebotes; 2,90 % | PASA |
| FW-13 | Gamma vs lineal | ídem | P (Renode) | Caso 10 | 2,90 / 13,30 / 32,50 / 61,20 % y 20 / 40 / 60 / 80 % | Iguales | PASA |
| FW-14 | MCO = 2 MHz | ídem | P | Caso 11 | 2,000 MHz en PA8 | Registro `SYSCLK/16 = 2000000 Hz`; Renode no genera la señal | NO VERIFICABLE EN EMULADOR |
| FW-15 | SX1276 responde por SPI | ídem | P | Caso 12 | `RegVersion = 0x12` | `0x00` (sin SX1276 en el emulador) | NO VERIFICABLE EN EMULADOR |
| FW-16 | ADC: VDDA ≈ 3300 mV | ídem | P | Caso 13 | VDDA ≈ 3300 mV | `ERROR: VREFINT reads 0` | NO VERIFICABLE EN EMULADOR |
| FW-17 | `pwm off` fuerza nivel bajo | ídem | P (Renode) | Caso "—" | 0 flancos | PB5 fijo en 0 durante 22 ms | PASA |
| FW-18 | El paso a C no cambia el comportamiento | ídem | A | `uart.txt` vs línea base | Idéntico | Idéntico byte a byte | PASA |
| FW-19 | PWM, MCO y UART medidos en la placa | `gateway_cli_pwm` | D | Logic 2 (README firmware sec. 10) | Periodos y 2 MHz | — | PENDIENTE (hardware) |
| FW-20 | SPI, DIO0 y UART del enlace LoRa en la placa | Nodo + gateway | D | Logic 2 (README sec. 2) | ToA ≈ 102,7 ms; línea ≈ 4,9 ms | — | PENDIENTE (hardware) |
| FW-21 | Recepción de los 2 nodos y ACK | Sistema | D | Prueba de campo (README sec. 9) | `RECIBIDO POR PMU` | Correcto (histórico, no repetido aquí) | PASA (histórico) |
| FW-22 | `SEQ` persistente y estado `NO RESPONDE` | Nodo | D | Prueba de campo (README sec. 9) | SEQ crece; OK → NO RESPONDE → OK | Correcto tras corrección (histórico) | PASA (histórico) |

**Resumen de la matriz:** 17 de 17 pruebas de software pasan; en firmware pasan 17 (2 de
ellas históricas), 3 no son verificables en el emulador y 2 están pendientes de hardware.

## Referencias

1. Semtech. *SX1276/77/78/79 — 137 MHz to 1020 MHz Low Power Long Range Transceiver*, hoja de datos, rev. 7, 2020.
2. STMicroelectronics. *RM0367: Ultra-low-power STM32L0x3 advanced Arm-based 32-bit MCUs*, manual de referencia.
3. STMicroelectronics. *UM2115: Discovery kit for LoRaWAN, Sigfox and LPWAN protocols with STM32L0 (B-L072Z-LRWAN1)*, manual de usuario.
4. Espressif Systems. *ESP32 Technical Reference Manual*.
5. NIST. *FIPS PUB 180-4: Secure Hash Standard (SHS)*, 2015.
6. H. Krawczyk, M. Bellare y R. Canetti. *RFC 2104: HMAC — Keyed-Hashing for Message Authentication*, IETF, 1997.
7. M. Nystrom. *RFC 4231: Identifiers and Test Vectors for HMAC-SHA-224, -256, -384 and -512*, IETF, 2005.
8. Antmicro. *Renode 1.17.1 documentation*, https://renode.readthedocs.io
9. Repositorio del proyecto: https://github.com/Jmontoyaor/computer-organization-coursework (carpeta `redsiliente-lora`).
