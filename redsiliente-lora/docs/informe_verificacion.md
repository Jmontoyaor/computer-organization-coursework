# Informe técnico: Redsiliente — verificación de firmware y comunicación

Análisis del proyecto `redsiliente-lora`, complemento con lo pedido en clase (dos
firmwares ESP32 y STM32, tipos de test, comunicación gateway–UART, proyecto en C,
conexiones, concurrencia del superloop con una prueba de eventos cercanos en el tiempo y
el camino de una entrada hasta la salida) y **matriz de verificación** al final, separada
en *Test → Software* y *Test → Firmware*. Versión PDF: [`informe/informe_verificacion.pdf`](informe/informe_verificacion.pdf).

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
- Explicar cómo se coordinan y temporizan las tareas del superloop sin bloquearse, y probarlo con eventos cercanos en el tiempo.
- Mostrar el camino de una entrada (comando o botón) hasta la salida observable y justificar una decisión técnica con evidencia.
- Clasificar los tipos de test de firmware y aplicar los que no requieren las placas.
- Reunir los resultados en una matriz de verificación separada en *Test → Software* y *Test → Firmware*, con casos normales y condiciones límite.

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
| **Veredicto automático** de la simulación en Renode | `firmware/gateway_cli_pwm/sim/verificar_simulacion.py` | PASA 13 / 13 casos verificables |
| Prueba de **eventos cercanos en el tiempo** (fade, botón con rebotes y dos comandos en la misma ráfaga) | `firmware/gateway_cli_pwm/sim/concurrencia.resc` | 7 de 7 comprobaciones; 2 expectativas previas no cumplidas por el emulador (sec. 9.4) |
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

Después, en la rama `feat/redsiliente-concurrencia`, se agregaron la sección de concurrencia
(sec. 9) con el caso 14 en Renode, la sección de la entrada a la salida (sec. 14) y las
etiquetas de caso normal y condición límite de la matriz (sec. 16).

## 4. Contraste con lo pedido

Tabla: Contraste entre lo pedido y el repositorio.

| Punto pedido | Qué había en el repo | Qué se agregó | Estado |
|---|---|---|---|
| Firmware – 2 (ESP32, STM32): periféricos #, líneas #, entradas # | Tablas de pines y periféricos sin conteos; el ESP32 fuera del repo | Conteos por firmware: periféricos, líneas de código y líneas de señal, entradas y salidas (sec. 5); script `tools/metricas_firmware.py` | Cumplido |
| Tipo de test de firmware | Simulación sin veredicto; pruebas de campo históricas | Clasificación de 8 tipos y cuáles se aplicaron (sec. 10) | Cumplido |
| Comunicación gateway – UART | Formato descrito en el README | Contrato completo, librería C y prueba por pseudo-terminal 115200 8N1 (sec. 7) | Cumplido (falta captura real en Logic 2) |
| Proyecto → C | Todo en C++/Arduino | Lógica de `gateway_cli_pwm` y protocolo en C11 con enlace C (sec. 8) | Cumplido |
| Matriz de verificación (al final) con Test → Software y Test → Firmware | No existía | Sec. 16 | Cumplido |
| Conexiones / tipo de conexiones | Diagrama y tablas de pines | Tabla de cada enlace con su tipo (sec. 6) | Cumplido |
| Documento | README | Este informe en md y PDF | Cumplido |
| Concurrencia: cómo se coordinan las tareas sin bloquearse, con una prueba de eventos cercanos | Una línea en el README: `loop()` cooperativo sin `delay()` | Tabla de tareas, tiempos y esperas, patrón del receptor LoRa y caso 14 en Renode con esperado y observado (sec. 9) | Cumplido (falta medir en la placa) |
| Requisitos → pruebas con un caso normal y una condición límite | Matriz sin esa distinción | Etiquetas Normal / Límite / Concurrencia y por qué esos límites (sec. 16) | Cumplido |
| De la entrada a la salida, con una decisión técnica justificada | Respuesta corta en el README del firmware (pregunta 8) | Camino de `set duty 50` y del botón con funciones y mediciones; antirrebote justificado; guion de demostración (sec. 14) | Cumplido (la demostración requiere la placa) |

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
  USART2; ver sec. 11).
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

## 9. Concurrencia: superloop cooperativo

Ninguno de los dos firmwares del STM32 usa un RTOS. Los dos son un *superloop* cooperativo:
`loop()` llama en orden a funciones de actualización; cada una revisa su estado, hace lo que
corresponde en ese instante y devuelve el control sin esperar, comparando `millis()` con una
marca de tiempo en lugar de usar `delay()`. En `gateway_cli_pwm` avanzan a la vez el
antirrebote del botón, la recepción de líneas por la UART, la interpretación de comandos y el
fade del PWM; la onda PWM la genera TIM3 por hardware y no ocupa la CPU.

### 9.1 Tareas de `loop()` en `gateway_cli_pwm`

Tabla: Tareas del superloop de gateway_cli_pwm.

| Paso | Función | Cuándo actúa | Temporización | Lee | Escribe o entrega | ¿Espera? |
|---|---|---|---|---|---|---|
| 1 | `button_task(now_ms)` → `button_fsm_step()` | Cada vuelta | Antirrebote: `now_ms - state_since_ms >= 20` (resta sin signo, tolera la vuelta de `millis()`) | PB2 (`digitalRead`) | Estado y contadores de `ButtonFsm`; devuelve `true` una vez por pulsación | No |
| 2 | `application_on_button_press()` | Solo si el paso 1 devolvió `true` | En la misma vuelta | Modo y nivel | Nivel siguiente (o LEVEL 0 % desde MANUAL o FADE) → `pwm_set_duty_permille()` → CCR2 | No |
| 3 | `serial_task(&line)` → `line_buffer_feed()` | Cada vuelta | Consume lo que dejó la ISR del LPUART1 y vuelve en el primer terminador | Buffer RX del core (64 B) | `LineBuffer` (64 caracteres + `'\0'`) y eco | Solo si el buffer TX está lleno (sec. 9.2) |
| 4 | `cli_process_line()` + `cli_print_prompt()` (o `cli_report_overflow()`) | Con `SERIAL_LINE_READY` (u `OVERFLOW`) | Una línea por vuelta | La línea | `application_*`, `pwm_*`, `system_clock_set_mco()`; respuesta con `serial_printf()` | Sí: respuestas de más de 63 B y `radio` (sec. 9.2) |
| 5 | `application_task(now_ms)` | Cada vuelta; solo actúa en FADE | `now_ms - g_last_fade_step_ms >= 20` → ±1 % de brillo | Modo, brillo, sentido | `pwm_set_duty_permille()` → CCR2 | No |

`now_ms = millis()` se lee una sola vez al empezar la vuelta y lo usan los pasos 1 y 5.

**Interrupciones.** El firmware no tiene ISR propias: el botón se lee por sondeo (sin EXTI) y
TIM3 genera el PWM sin interrupciones (`HardwareTimer` solo las habilita si se le adjunta una
función de *callback*, y no se adjunta ninguna). Corren dos ISR del core STM32duino:
**SysTick**, cada 1 ms, que avanza el contador de `millis()`, y la del **LPUART1**
(`RNG_LPUART1_IRQHandler`), que guarda cada byte recibido en un buffer circular de 64 B y saca
los bytes del buffer de transmisión, también de 64 B. Esos dos buffers y el contador de ticks
son lo único que se comparte con una interrupción, y los maneja el core.

**Cómo pasan los eventos.** Los módulos no comparten variables globales; `main.cpp` los
enlaza. `button_task()` devuelve un `bool` y `main` llama a `application_on_button_press()`;
`serial_task()` devuelve un puntero a la línea, válido hasta la siguiente llamada, y `main` se
lo pasa a `cli_process_line()`; la CLI llama a `application` y a `pwm`. El duty solo lo escribe
`application` mediante `pwm_set_duty_permille()`; `set frequency` recalcula CCR con el duty
pedido y `pwm on/off` solo cambia el modo de la salida. Como todo corre en un único hilo, no
hay carreras entre tareas, y el orden dentro de la vuelta es fijo: botón → línea → fade. Si una
pulsación saca al fade de su modo, `application_task()` de esa misma vuelta ya no da otro paso.

### 9.2 Qué puede esperar y cuánto

Tabla: Esperas dentro de loop() de gateway_cli_pwm.

| Causa | Dónde | Duración | Origen del dato |
|---|---|---|---|
| Comando `radio` | `radio_probe_read()`: esperas de 5 ms, 0,2 ms y 6 ms con `delay()` | ≈ 11 ms, más la impresión de su respuesta | Código |
| Respuesta de más de 63 B | `Uart::write()` del core espera mientras el buffer TX de 64 B está lleno | (N − 63) × 86,8 µs, con N = bytes de la respuesta y el prompt: `help` 1054 B → 86 ms; `mco on` 448 B → 33 ms; `clock` 429 B → 32 ms; `status` 271 B → 18 ms; `timer` 174 B → 9,6 ms; `radio` 138 B → 6,5 ms; `button` 106 B → 3,7 ms; `set frequency` 78–79 B → 1,4 ms; el resto cabe en el buffer | Calculado para la placa con los bytes de `uart.txt` |
| Arranque | `button_init()`: espera de 50 µs | 50 µs, solo en `setup()` | Código |
| Cualquier otra vuelta | — | Microsegundos: en Renode la CLI respondió 44 y 67 µs después del terminador de cada línea | Medido (caso 14) |

**Peor caso del lazo.** En la placa lo fija `help` (≈ 86 ms, calculado), no `radio`. Mientras
dura, el botón no se muestrea: una pulsación se cuenta igual si dura más que la espera más
20 ms, pero se confirma más tarde. El paso del fade se atrasa y no se recupera
(`g_last_fade_step_ms = now_ms`), así que ese ciclo de 4 s se alarga. Los bytes que lleguen los
guarda la ISR, que admite 63 (≈ 5,5 ms de línea continua a 115 200 baudios): escribiendo a mano
no se llena, pero pegar más de 63 B mientras se imprime `help` perdería caracteres. Renode no
muestra estas esperas porque su LPUART transmite sin tiempo de línea (sec. 9.4).

### 9.3 El receptor LoRa (`gateway_receiver`)

El firmware del gateway en producción (repositorio privado; aquí solo se describe) usa el mismo
patrón, con una interrupción real:

Tabla: Pasos de loop() en gateway_receiver.

| Paso | Qué hace | Temporización | ¿Espera? |
|---|---|---|---|
| ISR de DIO0 (EXTI, PB4) | Solo pone en `true` una bandera `volatile`; no toca SPI ni `Serial` | Flanco de RxDone del SX1276 | No |
| `update()` de `LoRaReceiver` | Máquina POWER_UP_TCXO → INIT_RADIO → START_RX → LISTENING (y ERROR_BACKOFF). En LISTENING, si la bandera está puesta, la borra con las interrupciones deshabilitadas, lee el FIFO por SPI a una cola circular de 4 paquetes (llena: descarta el más viejo y cuenta `queueOverflows`) y vuelve a recepción continua | TCXO 5 ms y reintento a los 2 s, con `millis()` | Solo `begin()` de RadioLib, al arrancar o tras un error |
| Vaciar la cola: `process()` de `MessageProcessor` | Valida los 10 campos, reenvía `trama|RSSI` por `Serial` y, si la firma es correcta, transmite el ACK | Por paquete | Sí: `sendFrame()` → `transmit()` espera el fin del ACK en el aire (≈ 61,7 ms para 23 B, calculado en la sec. 5 del README) |
| Errores de CRC | Si el contador cambió, destello rojo | Cada vuelta | No |
| `update()` de `MessageProcessor` | Nodo sin tramas más de 660 s → OFFLINE; estadísticas cada 30 s | `millis()` | No |
| `update()` de `StatusLed` | LD1 40 ms por trama válida, LD4 200 ms por error, LD3 a 1 Hz escuchando y a 5 Hz en error | `millis()` | No |

Mientras transmite el ACK la radio no escucha: una trama que llegue en esos ≈ 62 ms se pierde y
el nodo la reintenta (hasta 3 intentos, cada uno con 1,5 s de espera del ACK). Para no perder
una trama ya recibida, `sendFrame()` la pasa a la cola antes de transmitir, y al terminar borra
la bandera que la ISR levantó por TxDone (en transmisión, DIO0 indica TxDone). La línea de datos
que se reenvía al PC (57 B) cabe en el buffer TX de 64 B del mismo core.

### 9.4 Prueba con eventos cercanos en el tiempo (caso 14)

`sim/concurrencia.resc` ejecuta el `.elf` en Renode con `fade gamma` en curso. En t0 B1 se pulsa
con 3 rebotes de 1 ms; en t0 + 1 ms llegan `set frequency 2000` y `status` en una misma ráfaga
de 26 B, y B1 queda estable en t0 + 7 ms; luego se suelta con un rebote. Una sonda registra PB5
y cada byte que transmite el LPUART1 con el tiempo virtual. Lo esperado se escribió a partir del
código **antes** de ejecutar el escenario, y `verificar_simulacion.py` decide.

Tabla: Caso 14: esperado antes de correr y observado en Renode.

| # | Esperado | Observado | Estado |
|---|---|---|---|
| 14.1 | Los dos comandos se atienden en orden, una línea por vuelta, sin perder caracteres | Eco completo de los dos, en orden; respuesta exacta a `set frequency 2000` | PASA |
| 14.2 | `status` durante el antirrebote: `Mode: fade`, `DEBOUNCE_PRESS`, `presses: 0`, 2000 Hz | Igual; brillo 31 %, duty 7,6 % (CCR = 1216) | PASA |
| 14.3 | Respuestas antes de 1 ms desde la inyección | No se cumplió: 3,466 y 5,183 ms, porque Renode entregó un byte cada 179,8 µs. Desde el terminador de cada línea: 44 y 67 µs | PASA con criterio revisado |
| 14.4 | 1 ms → 500 µs con a lo sumo 1 periodo irregular, antes de 1 ms desde la inyección | 999,97 → 499,97 µs con 1 periodo irregular de 1,33 ms. La latencia no se cumplió: 4,459 ms desde la inyección, 1,037 ms desde el terminador (el modelo completa un periodo con el ARR anterior) | PASA con criterio revisado |
| 14.5 | El fade sigue dando pasos cada 20 ms ± 1 ms durante los eventos | 6 pasos a 19,999–20,331 ms, 2 de ellos durante los eventos; sin paso extra al cambiar a 2 kHz | PASA |
| 14.6 | PWM en 0 entre 19,0 y 20,6 ms después del último rebote | 19,458 ms; ningún flanco después | PASA |
| 14.7 | 10 flancos → 1 pulsación y 4 rebotes; estado final LEVEL 0 % | Igual | PASA |

Las tareas avanzaron sin bloquearse entre sí: mientras llegaban los bytes y rebotaba B1, el lazo
contó los 10 flancos (no se perdió ninguno), atendió cada línea en decenas de microsegundos y el
fade mantuvo su ritmo de 20 ms hasta que la pulsación lo detuvo. Las dos expectativas que no se
cumplieron suponían que Renode entrega la ráfaga de una vez y que el periodo nuevo empieza al
ejecutar `refresh()`; ninguna de las dos cosas depende del firmware, y el veredicto mide desde el
terminador de cada línea (detalle en la sec. 12 del README del firmware y en `veredicto.md`). En
la placa la impresión de `status` (271 B) detendría el lazo ≈ 18 ms (sec. 9.2); eso se observa en
la demostración de la sec. 14.4.

## 10. Tipos de test de firmware

Tabla: Tipos de test de firmware.

| Tipo | Qué verifica | Herramienta | Aplicado |
|---|---|---|---|
| Unitario en el PC (*host*) | Lógica pura: cálculos, máquinas de estado, parsers | gcc + `make` | **Sí** — 54 + 4 suites |
| Integración de comunicación | Enlace serie real del SO (tty) con la librería en ambos extremos | pseudo-terminal POSIX | **Sí** |
| Cruce con referencia | Resultados contra una implementación independiente | Python `hashlib`/`hmac` | **Sí** |
| Diferencial | La reimplementación C contra el firmware original | g++ + stubs de Arduino | **Sí** (local) |
| Compilación / estático | Que compila para el MCU real, sin advertencias, y cabe en memoria | PlatformIO `-Wall` | **Sí** — 3 firmwares |
| Simulación (emulador) | El `.elf` real corriendo en un STM32L072 emulado | Renode 1.17.1 + veredicto automático | **Sí** — 13 / 13, incluidos los eventos cercanos en el tiempo |
| *Hardware in the loop* | Señales en la placa: PWM, MCO, UART, SPI | Saleae Logic 2 | **Pendiente** (requiere placas) |
| Prueba de campo | Sistema completo con las 3 placas | Placas + PC | Histórica (README sec. 9) |

## 11. Hallazgos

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
11. Los comentarios del gateway privado dicen USART2; el `Serial` real es LPUART1. Lo mismo pasa en `serial_line.h` y `serial_line.cpp` de `gateway_cli_pwm`.
12. `cli.h` dice que ningún comando bloquea más de unos milisegundos, y el README del firmware decía que la única espera era `radio`. Con el buffer de transmisión de 64 B del core, en la placa `help` detiene el lazo ≈ 86 ms y `clock` ≈ 32 ms (calculado, sec. 9.2). Se corrigió el README; el comentario del código queda igual porque esta rama no cambia el firmware.

## 12. Pendientes y limitaciones

- **Captura con Logic 2 sobre las placas** (PWM, MCO 2 MHz, UART, SPI del nodo): pendiente.
- **Tiempos del lazo en la placa:** la espera por respuestas largas (`help`, `status`) y el inicio del periodo nuevo tras `set frequency` (en Renode el TIM3 completa un periodo con el ARR anterior) están calculados, no medidos; la demostración de la sec. 14.4 requiere la placa.
- Renode no modela el **MCO**, el **SX1276** ni los canales internos del **ADC**: casos 11–13 quedan *no verificables en emulador*.
- `pwm_simulado.png` es la figura anterior al paso a C (no hay `matplotlib` en el PC); las mediciones numéricas sí son nuevas.
- El código del nodo ESP32 y del receptor LoRa es **privado**: aquí solo hay su contrato reimplementado en C; la compilación y el diferencial contra ese código se hicieron localmente.

## 13. Cómo reproducir

```bash
cd redsiliente-lora
make -C firmware/gateway_cli_pwm/test/host                 # pruebas de la lógica STM32 en C
make -C protocolo test                                     # protocolo, UART por pty, cruce con Python
(cd firmware/gateway_cli_pwm && pio run)                   # compilación para el STM32L072
python3 firmware/gateway_cli_pwm/sim/correr_simulacion.py --renode <ruta>/renode   # casos 1-14 + veredicto
python3 firmware/gateway_cli_pwm/sim/correr_simulacion.py --renode <ruta>/renode --escenario concurrencia   # solo el caso 14
python3 tools/metricas_firmware.py firmware/gateway_cli_pwm protocolo             # líneas de código
```

## 14. De la entrada a la salida

Se sigue una orden desde el teclado del PC hasta el LED, y una pulsación desde B1 hasta el LED,
con las funciones que intervienen y lo medido.

### 14.1 `set duty 50`: del terminal a PB5

1. **Terminal del PC.** Se escribe `set duty 50` y Enter; `pio device monitor` envía `set duty 50\r\n` (13 B; `monitor_eol = CRLF` en `platformio.ini`).
2. **USB → ST-LINK V2-1 → PA3.** El ST-LINK presenta un puerto COM virtual y reenvía los bytes por su UART a **PA3 (LPUART1_RX, AF6)** a 115 200 8N1: 86,8 µs por byte, ≈ 1,04 ms hasta el `\r`.
3. **ISR del LPUART1 (core).** Cada byte entra por `RNG_LPUART1_IRQHandler` y `Uart::_rx_complete_irq()` lo guarda en el buffer circular de 64 B. `loop()` no espera la línea: sigue con las demás tareas.
4. `serial_task()` (`serial_line.cpp`) saca los bytes con `Serial.read()` y se los da a `line_buffer_feed()` (`line_buffer.c`), que los acumula y pide su eco. Con el `\r` devuelve `LINE_BUFFER_READY` (el `\n` que sigue se descarta) y `serial_task()` entrega `"set duty 50"`.
5. `cli_process_line()` (`cli.cpp`): `cli_tokenize()` (`cli_parse.c`) la parte en `set`, `duty` y `50`; la tabla `COMMANDS` lleva a `cmd_set()` → `set_duty()`, y `cli_parse_uint()` comprueba que sean solo dígitos y que el valor no pase de 100.
6. `application_set_duty_percent(50)` (`application.c`) pasa a modo MANUAL y llama a `pwm_set_duty_permille(500)` (`pwm.cpp`), que calcula el valor de comparación con `pwm_compare_for()` (`pwm_timing.c`) y lo escribe con `setCaptureCompare()` en el registro **CCR2 de TIM3**.
7. **TIM3.** CCR2 tiene *preload* (OC2PE = 1; el firmware escribe CCMR1 = 0x6800): el valor nuevo se carga en el siguiente evento de actualización, al empezar un periodo, así que no hay pulsos cortados. En PWM modo 1 la salida está en alto mientras `CNT < CCR2` y sale por **PB5 (AF4, TIM3_CH2)** al **LED LD1** y al pin D4 del conector Arduino.
8. **Respuesta.** `cmd_duty()` relee PSC, ARR y CCR2 de los registros (`pwm_get_status()`) e imprime `OK, applied Duty cycle: 50.0 % = 32000 / (63999 + 1)`; los bytes pasan por el buffer TX del core a **PA2 (LPUART1_TX)** → ST-LINK → USB → terminal, y `cli_print_prompt()` escribe `> `.

**Resultado medido (Renode, caso 4, a 500 Hz).** La terminal muestra exactamente esa respuesta y
PB5 pasa de estar fijo en 0 a un periodo de 2,0000 ms con 1000,00 µs en alto (50,00 %, 7 ciclos).
El primer pulso empieza 2,276 ms después de escribir la orden en el LPUART emulado: ese tiempo
incluye la llegada byte a byte de la línea, el proceso (44–67 µs desde el terminador en el caso 14)
y la espera hasta el inicio del siguiente periodo de 2 ms. En la placa la cota es la misma:
llegada de la línea (≈ 1,04 ms), proceso y a lo sumo un periodo PWM.

### 14.2 Botón B1: del pulsador al LED

1. B1 cambia el nivel de **PB2** (GPIO de entrada; no hay EXTI).
2. `button_task()` (`button.cpp`) lee `digitalRead(PB2)` en cada vuelta y se lo pasa a `button_fsm_step()` (`button_fsm.c`): RELEASED → DEBOUNCE_PRESS → (20 ms estable) PRESSED; un cambio antes de los 20 ms vuelve al estado previo y cuenta un rebote.
3. Al confirmar, la función devuelve `true` una sola vez y `main` llama a `application_on_button_press()`: siguiente nivel de `BRIGHTNESS_LEVELS` (0, 20, 40, 60, 80, 100 %), o LEVEL 0 % si estaba en MANUAL o FADE.
4. `brightness_to_duty_permille()` (`brightness.c`, gamma 2.2) da el duty y `pwm_set_duty_permille()` lo escribe en CCR2 → PB5 → LD1.

Medido en Renode: en el caso 9, 8 flancos con 3 rebotes dan 1 pulsación y el brillo pasa de 0 a
20 % (duty 2,90 %, 29,00 µs de 999,97 µs); en el caso 14, 10 flancos con 4 rebotes y dos comandos
en medio dan 1 pulsación, y PB5 deja de pulsar 19,458 ms después del último rebote.

### 14.3 Decisión justificada: antirrebote sin `delay()`

**Decisión.** El antirrebote es una máquina de estados que se consulta en cada vuelta y mide
20 ms con `millis()`; no usa `delay()` ni una interrupción por flanco.

**Alternativas descartadas.** Esperar con `delay(20)` al detectar un cambio detiene todo el lazo
al menos 20 ms por pulsación, y más con cada rebote: en ese tiempo no se atiende la CLI ni avanza
el fade. Una interrupción por flanco recibe también cada rebote y de todos modos necesita medir
el tiempo.

**Evidencia.**

- *Código:* `button_fsm_step()` solo compara `now_ms - state_since_ms >= BUTTON_DEBOUNCE_MS` y vuelve; un rebote durante DEBOUNCE_PRESS cuenta en `rejected_bounces` y regresa a RELEASED.
- *Prueba en el PC:* `test_button_fsm.c` reproduce la secuencia de la simulación (8 flancos → 1 pulsación, 3 rebotes), mantiene el botón 1 min sin eventos extra y prueba la vuelta de `millis()` (SW-03).
- *Medición en Renode (caso 14):* con el antirrebote en curso, la CLI respondió 44 y 67 µs después de cada terminador, el fade siguió dando pasos cada 19,999 ms y la pulsación se confirmó una sola vez; el PWM quedó en 0 a 19,458 ms del último rebote, dentro de lo que predice el código (19 a 20 ms, más hasta un periodo PWM).

### 14.4 Guion de demostración en vivo

> Requiere la placa B-L072Z-LRWAN1 conectada por CN7 y, para los tiempos, el analizador lógico (montaje de la sec. 10 del README del firmware). No se ejecutó para este informe: queda PENDIENTE (hardware).

Tabla: Guion de demostración en la placa.

| Paso | Qué hacer | Qué se debe observar |
|---|---|---|
| 1 | `pio run -t upload` y `pio device monitor` | `Redsiliente gateway - CLI/PWM (B-L072Z-LRWAN1)` y el prompt `> ` |
| 2 | `status` | `System clock: 32000000 Hz (PLL)`, `TIM3 CH2`, `1000.000 Hz`, duty `0.0 %` |
| 3 | `set frequency 500` y `set duty 50` | `OK, applied ...`; LD1 a media intensidad; en Logic 2 (D0 = PB5) periodo de 2 ms y 1 ms en alto |
| 4 | `fade gamma` | LD1 sube y baja en 4 s |
| 5 | Durante el fade, pulsar B1 y enseguida escribir `set frequency 2000` | La pulsación detiene el fade (LD1 apagado, LEVEL 0 %); la orden responde `OK, applied PWM frequency: 2000.000 Hz ...` |
| 6 | `button` | `valid presses` sube en 1 por pulsación aunque `Raw edges` suba más (rebotes reales) |
| 7 | Pulsar B1 varias veces | Brillo 0 → 20 → 40 → 60 → 80 → 100 → 0 % |
| 8 | `fade gamma` y luego `help`, con D1 = PA2 en Logic 2 | ≈ 91 ms de texto en PA2 (1054 B); en D0, un intervalo entre cambios de duty ≈ 86 ms más largo (espera de la sec. 9.2, calculada) |
| 9 | `set duty 150` y `hola` | Mensajes de error; el PWM no cambia |

## 15. Conclusiones

- La lógica del firmware STM32 que no depende del hardware quedó en C y se prueba en el PC en segundos: 54 pruebas y 439 verificaciones sin fallas. Al ejecutar el firmware en Renode, la salida es idéntica a la de antes del cambio, así que el paso a C no alteró el comportamiento.
- El contrato nodo → gateway → PC quedó escrito en una librería C y comprobado de tres formas independientes: vectores normativos (FIPS 180-4, RFC 4231), cruce con Python (6100 casos) y diferencial contra el firmware original (16 000 casos), todas sin diferencias.
- La comunicación gateway–UART se probó a 115200 8N1 sobre un pseudo-terminal real del sistema operativo, con las líneas de datos y de diagnóstico que escribe el gateway.
- La simulación pasó de registrar salidas a dar un veredicto automático con tolerancias explícitas: 13 de 13 casos verificables pasan, incluido el de eventos cercanos en el tiempo.
- Los firmwares del STM32 son superloops cooperativos sin RTOS. En el caso 14 (Renode), con el fade en curso, una pulsación con 4 rebotes y dos comandos en la misma ráfaga, el firmware contó una sola pulsación, respondió cada línea 44–67 µs después de su terminador y el fade mantuvo sus pasos de 20 ms. Dos expectativas escritas antes de correr no se cumplieron por el emulador (bytes recibidos cada 179,8 µs y un periodo extra del timer tras `refresh()`), y quedan documentadas.
- En la placa, la espera más larga del lazo no es la de `radio` sino imprimir respuestas largas con el buffer de 64 B del core (`help` ≈ 86 ms, calculado); queda por medir.
- La matriz marca casos de operación normal (500 Hz al 50 %, sesión UART) y condiciones límite (1 Hz y 100 kHz, línea de 64 y 65 caracteres, trama de 255 B, rebotes de menos de 20 ms).
- Contrastar el código con la documentación reveló 12 inconsistencias, entre ellas un ejemplo de ACK con la firma equivocada y una política distinta para tramas con firma inválida en el gateway y en el backend.
- Lo que falta depende del hardware: la captura con Logic 2 sobre las placas, la verificación del MCO, el SX1276 y el ADC, que el emulador no modela, y la medición de los tiempos del lazo.

## 16. Matriz de verificación

Métodos: **I** inspección, **A** análisis, **D** demostración, **P** prueba. Etiquetas en la
columna Requisito: **Normal** = caso de operación normal; **Límite** = condición límite;
**Concurrencia** = eventos cercanos en el tiempo (sec. 9.4).

**Por qué esos límites.** 1 Hz y 100 kHz son los extremos que acepta `set frequency`: en 1 Hz el
timer de 16 bits necesita prescaler (PSC = 488) y la frecuencia ya no es exacta (0,99998 Hz); en
100 kHz quedan 320 cuentas por periodo, así que el duty se ajusta de a 0,31 %. Fuera del rango
(0 Hz, 100 001 Hz) la orden debe rechazarse sin tocar el timer. La línea de 64 y 65 caracteres
prueba el borde del arreglo fijo de `line_buffer.c` (64 caracteres más `'\0'`): el carácter 65 no
puede escribirse fuera del arreglo y la línea siguiente debe funcionar. La trama de 255 B es el
máximo del FIFO del SX1276 y el tamaño de los buffers del gateway. Los rebotes de menos de 20 ms y
varios eventos dentro de una misma ventana de antirrebote (caso 14) son el borde de la máquina del
botón, que decide si una pulsación se cuenta una vez.

### 16.1 Test → Software (lógica y comunicación, ejecutadas en el PC)

Tabla: Matriz de verificación: Test → Software.

| ID | Requisito | Componente | Método | Test | Criterio | Resultado observado | Estado |
|---|---|---|---|---|---|---|---|
| SW-01 | **Límite:** PSC / ARR / CCR correctos en los extremos 1 Hz y 100 kHz; 0 y 100 001 Hz rechazados | STM32 `pwm_timing.c` | P | `test/host` `pwm_timing` (8 pruebas) | Tabla sec. 5 del README del firmware | 1 Hz → 488 / 65439 / 32720; 100 kHz → 0 / 319 / 160; 500 Hz → 0 / 63999 / 32000; 0 y 100 001 Hz rechazados | PASA |
| SW-02 | Curvas gamma 2.2 y lineal | STM32 `brightness.c` | P | `brightness` (5) | CCR 0 / 928 / 4256 / 10400 / 19584 / 32000 | Iguales | PASA |
| SW-03 | **Límite:** un evento por pulsación con rebotes de menos de 20 ms y vuelta de `millis()` | STM32 `button_fsm.c` | P | `button_fsm` (9) | 8 flancos, 3 rebotes → 1 pulsación | Igual | PASA |
| SW-04 | **Límite:** líneas de 64 caracteres sí y de 65 no (CR / LF / CRLF, retroceso) | STM32 `line_buffer.c` | P | `line_buffer` (8) | 64 aceptados, 65 → error y recupera | Igual | PASA |
| SW-05 | Validación de argumentos de la CLI | STM32 `cli_parse.c` | P | `cli_parse` (7) | Solo dígitos, máx. 9; máx. 4 palabras | Igual | PASA |
| SW-06 | Decodificación de RCC | STM32 `clock_decode.c` | P | `clock_decode` (6) | Divisores AHB / APB y reloj de timers | Igual | PASA |
| SW-07 | Modos LEVEL / MANUAL / FADE y ciclo 0→…→100→0 | STM32 `application.c` | P | `application` (11) | Ciclo y fade de 4 s | Igual | PASA |
| SW-08 | Total lógica STM32 | STM32 | P | `make -C firmware/gateway_cli_pwm/test/host` | 0 fallas | 54 pruebas, 439 verificaciones, 0 fallas | PASA |
| SW-09 | SHA-256 según FIPS 180-4 | `protocolo/sha256.c` | P | `test_sha256` | Vectores NIST | 29 / 29 | PASA |
| SW-10 | HMAC-SHA256 según RFC 2104 / 4231 | `protocolo/hmac_sha256.c` | P | `test_hmac` | RFC 4231 casos 1–4, 6, 7 | 13 / 13 | PASA |
| SW-11 | **Límite:** trama de 10 campos y HMAC8 como el nodo; validación como el gateway, hasta 255 B | `protocolo/trama.c` | P | `test_trama` | Ejemplo `...|60da5124` byte a byte; trama de 255 B aceptada; cada rechazo con su código | 254 / 254 | PASA |
| SW-12 | ACK `ACK|ID|SEQ|HMAC8` | `protocolo/trama.c` | P | `test_trama` | `ACK|NODE-01|14` → `1dcf7874` | Igual | PASA |
| SW-13 | Línea UART `trama|RSSI\r\n` y clasificación en el PC | `protocolo/uart_linea.c` | P | `test_uart_pty` (parte unitaria) | Formato y clases de `revision.py` | Incluido en 174 / 174 | PASA |
| SW-14 | **Normal:** comunicación gateway–PC a 115200 8N1 con una sesión realista | `protocolo` + tty POSIX | P | `test_uart_pty` (pty) | Bytes íntegros, conteos por clase, desconexión | 1077 B, 22 líneas; 174 / 174 | PASA |
| SW-15 | Coincidencia con una referencia independiente | `protocolo` | A / P | `cruce_python.py` | 0 diferencias | 6100 / 6100 | PASA |
| SW-16 | Equivalencia con el firmware original | `protocolo` vs firmware privado | A / P | Diferencial local (no versionado) | 0 diferencias | 16 000 / 16 000 | PASA |
| SW-17 | Total protocolo | `protocolo` | P | `make -C protocolo test` | 0 fallas | 6570 / 6570 | PASA |

### 16.2 Test → Firmware (binario para el MCU, emulador y placa)

Tabla: Matriz de verificación: Test → Firmware.

| ID | Requisito | Componente | Método | Test | Criterio | Resultado observado | Estado |
|---|---|---|---|---|---|---|---|
| FW-01 | Compila para el ESP32 sin advertencias | Nodo `node_reporter` | P | `pio run` (4 entornos) | SUCCESS, 0 warnings | RAM 25 332 B (7,7 %), Flash 364 470 B (27,8 %) | PASA |
| FW-02 | Compila para el STM32L072 | Gateway `gateway_receiver` | P | `pio run` | SUCCESS, 0 warnings | RAM 4004 B (19,6 %), Flash 60 668 B (30,9 %) | PASA |
| FW-03 | Compila tras el paso a C | `gateway_cli_pwm` | P | `pio run` | SUCCESS, 0 warnings | RAM 2036 B (9,9 %), Flash 46 168 B (23,5 %) | PASA |
| FW-04 | `help` lista los comandos | `gateway_cli_pwm` | P (Renode) | Caso 1 | 16 usos | 16 de 16 | PASA |
| FW-05 | `status` desde registros | ídem | P (Renode) | Caso 2 | 32 MHz, TIM3 CH2 | 32000000 Hz, PSC=0 ARR=31999 | PASA |
| FW-06 | `set frequency 500` | ídem | P (Renode) | Caso 3 | ARR = 63999 | Igual; salida en 0 (duty 0 %) | PASA |
| FW-07 | **Normal:** 500 Hz 50 % | ídem | P (Renode) | Caso 4 | 2 ms / 1 ms ±0,1 % | 2,0000 ms / 1000,00 µs (50,00 %) | PASA |
| FW-08 | 1 kHz conserva duty | ídem | P (Renode) | Caso 5 | 1 ms / 500 µs | 999,97 µs / 500,00 µs | PASA |
| FW-09 | **Normal:** 1 kHz 25 % | ídem | P (Renode) | Caso 6 | 250 µs | 250,00 µs (25,00 %) | PASA |
| FW-10 | Comando desconocido no altera el PWM | ídem | P (Renode) | Caso 7 | Error y PWM igual | Error; 25,00 % | PASA |
| FW-11 | **Límite:** rechazo de 0 Hz, 200 000 Hz, duty 150 %, texto y línea de más de 64 caracteres | ídem | P (Renode) | Caso 8 | Error con rango | 6 rechazadas, incl. línea > 64 | PASA |
| FW-12 | **Límite:** botón con rebotes de 1–3 ms: una pulsación | ídem | P (Renode) | Caso 9 | 1 evento con rebotes | 8 flancos, 1 pulsación, 3 rebotes; 2,90 % | PASA |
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
| FW-23 | **Concurrencia:** dos comandos en la misma ráfaga durante el fade y el antirrebote | `gateway_cli_pwm` | P (Renode) | Caso 14.1–14.3 | En orden, sin pérdidas; respuesta < 1 ms desde el terminador | Eco completo; respuestas a 44 y 67 µs; `status` con `DEBOUNCE_PRESS` | PASA |
| FW-24 | **Concurrencia:** cambio de frecuencia con el fade en curso | ídem | P (Renode) | Caso 14.4–14.5 | 1 ms → 500 µs con ≤ 1 periodo irregular; pasos del fade cada 20 ms ± 1 ms | 999,97 → 499,97 µs, 1 irregular; pasos a 19,999–20,331 ms | PASA |
| FW-25 | **Concurrencia y límite:** pulsación con 4 rebotes dentro de la misma ventana | ídem | P (Renode) | Caso 14.6–14.7 | 1 pulsación; PWM en 0 entre 19,0 y 20,6 ms tras el último rebote | 10 flancos, 1 pulsación, 4 rebotes; 19,458 ms | PASA |
| FW-26 | Espera del lazo por respuestas largas en la placa | `gateway_cli_pwm` | D | Logic 2 (sec. 14.4, paso 8) | `help` ≈ 86 ms (calculado) | — | PENDIENTE (hardware) |

**Resumen de la matriz:** 17 de 17 pruebas de software pasan; en firmware pasan 20 (2 de
ellas históricas), 3 no son verificables en el emulador y 3 están pendientes de hardware.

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
