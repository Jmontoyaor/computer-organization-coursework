# gateway_cli_pwm — reloj, PWM, botón y CLI en el gateway

Firmware para la **B-L072Z-LRWAN1**, la misma placa del gateway LoRa de Redsiliente.
Cubre la guía del curso *"STM32, PWM, CLI y código limpio"*: configuración del reloj
y su comprobación, PWM por hardware, fade con corrección gamma, botón con máquina de
estados, CLI por el puerto serie del ST-LINK, y práctica de ADC y SPI (leyendo el
identificador del SX1276 del propio proyecto). Todo lo que informa la CLI sale de los
**registros** del microcontrolador, para poder contrastarlo con Logic 2.

> Es un firmware aparte del receptor LoRa (`firmware/gateway_receiver` en el
> [repositorio de referencia](https://github.com/OMANROQUI/Redsiliente)) porque los dos
> usan el mismo puerto serie: el receptor lo dedica a las tramas que lee el backend.

Compilado con PlatformIO (`platformio/ststm32@20.0.0`): RAM 2036 B (9,9 %),
Flash 46 168 B (23,5 %), sin advertencias con `-Wall`. La lógica que no depende del
hardware está en módulos en **C** que también se prueban en el PC (sección 13).

## 1. Conexiones y requisitos

| Señal | Pin STM32 | Conector Arduino | Periférico | Uso |
|---|---|---|---|---|
| PWM / LED LD1 (verde) | PB5 | D4 | TIM3_CH2 (AF4) | Salida PWM; el LED de la placa ya está en ese pin |
| Botón B1 USER | PB2 | D6 | GPIO entrada | Cambia el nivel de brillo |
| MCO | PA8 | D7 | RCC MCO (AF0) | SYSCLK / 16 = 2 MHz para medir el reloj |
| UART TX | PA2 | D1 | LPUART1 (AF6) | CLI → PC (ST-LINK VCP) |
| UART RX | PA3 | D0 | LPUART1 (AF6) | PC → CLI |
| SPI1 SCK / MISO / MOSI | PB3 / PA6 / PA7 | interno | SPI1 | SX1276 (dentro del módulo Murata) |
| NSS / RESET / TCXO | PA15 / PC0 / PA12 | interno | GPIO | Control del SX1276 |
| ADC | — | — | ADC1 canales internos | VREFINT y sensor de temperatura |

**PB5 sí tiene PWM por hardware**: el mapa de pines del core
(`PeripheralPins_B_L072Z_LRWAN1.c`) lo asigna a `TIM3_CH2` con AF4 (y como
alternativa a `TIM22_CH2`). El firmware no lo da por hecho: busca el timer y el canal
en ese mapa al arrancar y `status` / `timer` los informan. **LD2 (PA5) no se usa**
porque comparte pin con DIO4 del SX1276.

**Botón:** el firmware toma como nivel de reposo el que tiene PB2 al arrancar, así que
no hay que pulsarlo durante el reset. `button` muestra el nivel activo detectado. Si
`Raw edges` sube sin tocar el botón, la entrada está flotando: compilar con
`-D BUTTON_INTERNAL_PULLUP=1` en `platformio.ini`.

**Necesario:** placa B-L072Z-LRWAN1 y cable micro-USB a CN7, VS Code + PlatformIO,
controlador ST-LINK, analizador lógico con Logic 2 (GND común con la placa).

## 2. Compilar, cargar y usar

```bash
cd redsiliente-lora/firmware/gateway_cli_pwm
pio run                  # compilar
pio run -t upload        # cargar por ST-LINK
pio device monitor       # CLI a 115200 8N1 (cerrarlo antes de volver a cargar)
make -C test/host        # pruebas en C en el PC, sin placa (sección 13)
```

| Comando | Qué hace |
|---|---|
| `help` | Lista de comandos |
| `status` | Reloj, timer, frecuencia y duty reales, salida, modo, botón |
| `frequency` / `duty` | Valor leído del timer con su fórmula |
| `set frequency <1-100000>` | Recalcula PSC y ARR, conserva el duty y muestra lo aplicado |
| `set duty <0-100>` | Duty fijo (modo manual) |
| `set brightness <0\|20\|40\|60\|80\|100>` | Nivel de brillo a través de la curva |
| `set curve <linear\|gamma>` | Curva brillo → duty |
| `fade <linear\|gamma\|off>` | Barrido 0 → 100 → 0 % en 4 s para comparar curvas |
| `pwm <on\|off>` | Habilita la salida o la fuerza a nivel inactivo |
| `clock` | RCC decodificado desde registros, reloj de timers y baudios reales |
| `mco <on\|off>` | SYSCLK/16 en PA8 |
| `timer` | Modo de conteo, modo PWM, polaridad, preload y registros |
| `button` | Estado, flancos crudos, pulsaciones válidas y rebotes descartados |
| `adc` | VDDA y temperatura con la calibración de fábrica |
| `radio` | Lee `RegVersion`, `RegOpMode` y `RegFrf` del SX1276 por SPI |

Ejemplo de sesión (salida del firmware ejecutado en el emulador Renode; ver la
sección 12):

```text
> status
System clock: 32000000 Hz (PLL)
Timer clock: 32000000 Hz (TIM3 CH2)
PWM frequency: 1000.000 Hz (requested 1000 Hz)
Duty cycle: 0.0 % (PSC=0 ARR=31999 CCR=0)
PWM output: enabled
Mode: level (button), curve: gamma 2.2, brightness: 0 %
Button: RELEASED, presses: 0
> set frequency 500
OK, applied PWM frequency: 500.000 Hz = 32000000 / ((0 + 1) * (63999 + 1))
> set duty 50
OK, applied Duty cycle: 50.0 % = 32000 / (63999 + 1)
> set duty 150
ERROR: duty must be an integer between 0 and 100 %
> hola
ERROR: unknown command 'hola'. Type 'help'.
```

## 3. Arquitectura

![Arquitectura](../../img/cli-arquitectura.png)

| Módulo | Lenguaje | Responsabilidad | Depende de |
|---|---|---|---|
| `main.cpp` | C++ | Inicializa y reparte turnos en `loop()` | todos |
| `system_clock.cpp` | C++ | `SystemClock_Config()` y lectura de RCC/FLASH/PWR; MCO | HAL, `clock_decode` |
| `clock_decode.c` | C | Interpreta campos de RCC: divisores AHB/APB, reloj de timers, baudios del LPUART | — |
| `pwm.cpp` | C++ | Configuración del timer y lectura de sus registros | HardwareTimer, `pwm_timing` |
| `pwm_timing.c` | C | Cálculo de PSC/ARR/CCR, rango de frecuencia y lectura inversa (frecuencia y duty desde los registros) | — |
| `button.cpp` | C++ | Lee el pin y detecta el nivel de reposo al arrancar | GPIO, `button_fsm` |
| `button_fsm.c` | C | Máquina de estados y antirrebote; un evento por pulsación y los contadores | — |
| `serial_line.cpp` | C++ | Lee la UART sin bloquear y hace el eco | `Serial`, `line_buffer` |
| `line_buffer.c` | C | Junta caracteres en líneas (terminadores, retroceso, filtro, límite de 64) | — |
| `cli.cpp` | C++ | Busca en la tabla de comandos, valida rangos y responde | módulos de abajo, `cli_parse` |
| `cli_parse.c` | C | Parte la línea en palabras (máx. 4) y valida números, curvas y `on`/`off` | `brightness` |
| `application.c` | C | Modos LEVEL / MANUAL / FADE; decide el duty | `pwm`, `brightness` |
| `brightness.c` | C | Curvas lineal y gamma | `pwm_timing` (escala del duty) |
| `adc_monitor.cpp` | C++ | VREFINT y temperatura | ADC |
| `radio_probe.cpp` | C++ | Registros del SX1276 por SPI1 | SPI |

**Lógica en C, hardware en C++.** Los módulos `.c` son C puro: no incluyen `Arduino.h` ni
la HAL, y sus cabeceras llevan `extern "C"`, así que el código C++ del firmware los llama
sin cambios y el mismo código se compila en el PC para las pruebas (sección 13). Los
`.cpp` quedan como capa delgada sobre el core de STM32duino: leen y escriben registros,
pines y la UART, y pasan los valores a los módulos en C. `pwm.h` también tiene enlace C
porque `application.c` llama a `pwm_set_duty_permille()`.

Decisiones:
- **Sin `delay()` en el bucle.** Cada tarea compara `millis()` con su marca de tiempo y vuelve.
  La única espera explícita es la del comando `radio` (≈ 11 ms: reset del SX1276), y solo cuando
  se pide. Hay otra implícita: `Serial` del core tiene un buffer de transmisión de 64 B y, si se
  llena, `write()` espera a que la interrupción lo vacíe (86,8 µs por byte a 115 200). En la
  placa, las respuestas largas detienen el lazo: `help` (1054 B) ≈ 86 ms, `clock` ≈ 32 ms,
  `status` ≈ 18 ms (calculado; Renode transmite sin tiempo de línea y no lo muestra).
- **La lectura del botón no sabe del PWM.** `button_task()` devuelve un evento y `main` se lo pasa
  a `application`; `serial_line` no conoce los comandos y `cli` no lee la UART.
- **Estado leído de registros.** `status`, `frequency`, `duty`, `timer` y `clock` leen PSC, ARR,
  CCRx, CR1, CCMRx, CCER, RCC_CFGR, LPUART1_BRR…; no repiten constantes del código.
- **Reutilizables:** `button_fsm`, `line_buffer`, `cli_parse`, `brightness`, `pwm_timing` y
  `clock_decode` son C puro y no dependen de esta placa; `pwm` funciona con cualquier pin que
  tenga timer en el mapa del core.

## 4. Reloj

| Parámetro | Valor | Cómo se comprueba |
|---|---|---|
| Fuente | HSI16 (16 MHz, RC interno ±1 %) | `clock`: `RCC_CFGR.SWS` = PLL y `PLLSRC` = HSI16 |
| PLL | ×4 → 64 MHz (VCO ≤ 96 MHz), /2 | `clock`: `PLLMUL`, `PLLDIV` decodificados |
| SYSCLK | **32 MHz** | `clock` (calculado de registros) vs `HAL_RCC_GetSysClockFreq()`; **MCO en PA8 = 2 MHz** medido con Logic 2 |
| HCLK | 32 MHz (AHB /1) | `RCC_CFGR.HPRE` |
| PCLK1 / PCLK2 | 32 MHz / 32 MHz (APB /1) | `RCC_CFGR.PPRE1/2` |
| Reloj de TIM3 | 32 MHz (APB1 /1, sin ×2) | `clock` y `timer` |
| LPUART1 | PCLK1, `BRR` = 71111 → 115 200 baudios | `clock`: 256·f/BRR |
| Flash | 1 estado de espera | `FLASH_ACR.LATENCY` |
| Regulador | Rango 1 (1,8 V) | `PWR_CR.VOS` |

**Por qué 32 MHz:** es el máximo del STM32L072 y da la mejor resolución al PWM (32 000
pasos a 1 kHz). **Por qué HSI16:** el TCXO de 32 MHz del módulo alimenta al SX1276 y solo
se enciende con PA12; el HSI basta para la UART. **Consumo:** el gateway va conectado al
PC, así que el consumo extra frente a MSI no importa; en un nodo a batería se bajaría.
Respecto a la configuración por defecto de la variante, se quitó el HSI48 (solo sirve
para USB, que esta placa no usa). La función propia reemplaza a la `WEAK` del core;
se comprobó en el `.map` que el enlazador usa la de `system_clock.cpp`.

## 5. Timer y PWM

TIM3, canal 2, **conteo ascendente alineado al flanco** (`CR1.DIR = 0`, `CMS = 00`),
**PWM modo 1** (`OC2M = 110`: salida activa mientras `CNT < CCR2`), **polaridad activa
alta** (`CC2P = 0`), salida habilitada con `CC2E = 1`, y **preload** en `ARR` y `CCR2`
para que los cambios entren al terminar el periodo, sin pulsos cortados.

```
f_PWM = f_TIM / ((PSC + 1)(ARR + 1))        D = CCR / (ARR + 1)
```

`pwm_compute_timing()` elige el **PSC más pequeño** que deja `ARR + 1 ≤ 65 536`
(timer de 16 bits), para tener la mayor resolución de duty. Al cambiar la frecuencia se
genera un evento de actualización (`refresh()`) para cargar el PSC y poner `CNT` a 0; si
no, al bajar ARR el contador podría quedar por encima y contar hasta 65 535.

Valores con f_TIM = 32 MHz (calculados por `tools/generar_figuras.py` con el mismo algoritmo y
comprobados contra `pwm_timing.c` por las pruebas de la sección 13):

| Pedido | PSC | ARR | CCR | f resultante | Periodo | t alto | t bajo |
|---|---|---|---|---|---|---|---|
| 500 Hz, 50 % | 0 | 63999 | 32000 | 500,000 Hz | 2 ms | 1 ms | 1 ms |
| 1000 Hz, 25 % | 0 | 31999 | 8000 | 1000,000 Hz | 1 ms | 250 µs | 750 µs |
| 1000 Hz, 50 % | 0 | 31999 | 16000 | 1000,000 Hz | 1 ms | 500 µs | 500 µs |
| 25 kHz, 25 % | 0 | 1279 | 320 | 25 000,000 Hz | 40 µs | 10 µs | 30 µs |
| 100 kHz, 50 % (máx.) | 0 | 319 | 160 | 100 000,000 Hz | 10 µs | 5 µs | 5 µs |
| 1 Hz, 50 % (mín.) | 488 | 65439 | 32720 | 0,99998 Hz | 1,00002 s | 0,5 s | 0,5 s |

En 1 Hz el valor aplicado difiere del pedido por la resolución (PSC + 1 = 489 no divide
exacto 32 MHz): 0,99998 Hz. La diferencia (0,002 %) queda por debajo de los milihercios
que muestra `status`, que imprime `1.000 Hz`; `frequency` muestra PSC y ARR para
recalcularla.

## 6. Fade perceptual

`D = (B / 100)^2.2`, con límites exactos en 0 y 100 %. A 1 kHz (ARR + 1 = 32 000):

| Brillo B | Duty gamma | CCR gamma | Duty lineal | CCR lineal |
|---|---|---|---|---|
| 0 % | 0,0 % | 0 | 0 % | 0 |
| 20 % | 2,9 % | 928 | 20 % | 6400 |
| 40 % | 13,3 % | 4256 | 40 % | 12800 |
| 60 % | 32,5 % | 10400 | 60 % | 19200 |
| 80 % | 61,2 % | 19584 | 80 % | 25600 |
| 100 % | 100,0 % | 32000 | 100 % | 32000 |

Con la curva lineal, casi todo el cambio visible ocurre entre 0 y 40 %, y de 60 a 100 %
apenas se nota, porque el ojo percibe el brillo de forma aproximadamente logarítmica. Con
gamma los pasos se ven más parejos. Se compara con `fade linear` y `fade gamma`, o con
`set curve` y el botón. La curva es una aproximación: también influyen el LED, su
resistencia y la luz ambiente.

## 7. Botón y máquina de estados

![Máquina de estados del botón](../../img/cli-boton-estados.png)

| Estado | Condición | Siguiente | Efecto |
|---|---|---|---|
| RELEASED | nivel activo | DEBOUNCE_PRESS | guarda t0 |
| DEBOUNCE_PRESS | vuelve a inactivo antes de 20 ms | RELEASED | cuenta un rebote |
| DEBOUNCE_PRESS | activo estable ≥ 20 ms | PRESSED | **evento de pulsación** (único) |
| PRESSED | nivel inactivo | DEBOUNCE_RELEASE | guarda t0 |
| DEBOUNCE_RELEASE | vuelve a activo antes de 20 ms | PRESSED | cuenta un rebote |
| DEBOUNCE_RELEASE | inactivo estable ≥ 20 ms | RELEASED | — |

Cada evento lleva al siguiente nivel: 0 → 20 → 40 → 60 → 80 → 100 → 0 %. Mantener el botón
pulsado no genera más eventos. `button` muestra los flancos crudos frente a las pulsaciones
válidas: la diferencia son los rebotes filtrados.

## 8. Comunicación serial y CLI

- **Interfaz física:** el `Serial` del core STM32duino en esta placa es **LPUART1** en
  PA2/PA3 (AF6), cableado al ST-LINK, que lo presenta en el PC como puerto COM virtual
  (`SERIAL_UART_INSTANCE 101` en `variant_B_L072Z_LRWAN1.h`).
- **Formato:** 115 200 baudios, 8 bits de datos, sin paridad, 1 bit de parada.
- **Recepción:** `serial_task()` lee lo disponible sin bloquear; la línea termina con `\r`,
  `\n` o `\r\n`; admite retroceso; hace eco; si pasa de 64 caracteres se descarta entera y se
  informa `ERROR: line longer than 64 characters`.
- **Interpretación:** `cli_process_line()` parte la línea en palabras (máx. 4), busca el
  comando en una tabla `{nombre, uso, ayuda, función}`, valida los números (solo dígitos,
  dentro de rango) y llama al módulo. El valor aplicado se informa tal como quedó en el timer.

## 9. Periféricos adicionales

| Periférico | Práctica | Evidencia |
|---|---|---|
| ADC | `adc`: VREFINT → VDDA = 3000 mV · VREFINT_CAL / raw; temperatura con los puntos de fábrica de 30 y 130 °C | VDDA cerca de 3300 mV (medir con multímetro en 3V3) |
| SPI | `radio`: reset del SX1276 y lectura de `RegVersion` (0x42) | Debe responder `0x12`; `RegFrf` en su valor de reset `0x6C8000` (434 MHz) |
| UART | CLI completa | Tramas decodificadas en Logic 2 |
| MCO | `mco on` | 2 MHz en PA8 |

El bus SPI1 del SX1276 está dentro del módulo Murata y no se puede sondear; su
evidencia es la respuesta `0x12`. El SPI sí se puede observar en los nodos LILYGO
(ver la sección 2 del [README del proyecto](../../README.md)).

## 10. Validación con Logic 2

Montaje: GND del analizador a GND de la placa; **D0 = PB5 (D4)**, **D1 = PA2 (D1, TX)**,
**D2 = PA8 (D7, MCO)**, **D3 = PB2 (D6, botón)**. Muestreo ≥ 25 MS/s (para ver el MCO
de 2 MHz); analizador **Async Serial** en D1 a 115200 8N1.

| Caso | Acción | Resultado esperado | Simulación en Renode (sec. 12) |
|---|---|---|---|
| 1 | `help` | Lista completa de comandos | ✅ lista los 16 usos |
| 2 | `status` | 32 MHz, TIM3 CH2, valores iguales a los de los registros | ✅ `32000000 Hz (PLL)`, `TIM3 CH2`, PSC/ARR/CCR leídos |
| 3 | `set frequency 500` | Periodo 2,000 ms en D0 | ✅ ARR = 63999; salida en 0 porque el duty aún es 0 % |
| 4 | `set duty 50` | Alto 1,000 ms / bajo 1,000 ms | ✅ periodo 2,0000 ms, alto 1,0000 ms (50,00 %) |
| 5 | `set frequency 1000` | Periodo 1,000 ms, duty conservado | ✅ 999,97 µs, alto 500,00 µs (50,00 %) |
| 6 | `set duty 25` | Alto 250 µs / bajo 750 µs | ✅ alto 250,00 µs, bajo 749,97 µs (25,00 %) |
| 7 | `hola` | `ERROR: unknown command`, el PWM sigue igual | ✅ error; PWM sigue en 250 µs / 1 ms |
| 8 | `set frequency 0`, `set duty 150` | Rechazo con el rango válido | ✅ 6 entradas inválidas rechazadas, incluida una línea de más de 64 caracteres |
| 9 | Pulsar B1 una vez | Un solo cambio de nivel | ✅ 8 flancos con 3 rebotes → 1 pulsación; 0 % → 20 % (2,9 % de duty) |
| 10 | Curva gamma vs lineal | Niveles más uniformes con gamma | ✅ duty medido 2,90 / 13,30 / 32,50 / 61,20 % vs 20 / 40 / 60 / 80 % |
| 11 | `mco on` | 2,000 MHz en D2 → SYSCLK = 32 MHz | ⚠️ registros: `SYSCLK/16 = 2000000 Hz`; Renode no genera la señal MCO |
| 12 | `radio` | `RegVersion 0x12` | ⚠️ `0x00`: Renode no tiene un SX1276 en el SPI1 |
| 13 | `adc` | VDDA ≈ 3300 mV | ⚠️ `ERROR: VREFINT reads 0`: el ADC de Renode no modela los canales internos |
| — | `pwm off` | Salida forzada a nivel bajo | ✅ PB5 queda en 0 y no hay más flancos |
| 14 | Con `fade gamma` en curso: pulsar B1 (con rebotes) y enviar `set frequency 2000` y `status` en la misma ráfaga | Una pulsación, los dos comandos respondidos, fade sin pausas, PWM a 2 kHz y luego en 0 % | ✅ 10 flancos → 1 pulsación; respuestas 44 y 67 µs después de cada terminador; pasos del fade cada 20 ms; PWM en 0 a 19,46 ms del último rebote (sec. 12) |

Los casos ✅ se comprobaron ejecutando **este mismo firmware compilado** en un STM32L072
emulado (sección 12). Los casos ⚠️ dependen de hardware que el emulador no modela y solo
se pueden confirmar en la placa. La simulación no reemplaza la captura con Logic 2 sobre
la placa; si se hace, guardarla en `redsiliente-lora/img/` (por ejemplo
`cli-logic2-500hz.png`).

## 11. Preguntas de sustentación (respuestas cortas)

1. **Frecuencia:** 32 MHz, HSI16 × 4 / 2. Se comprueba con `clock` (registros) y midiendo MCO = 2 MHz. Es el máximo del L072 y el gateway no va a batería.
2. **Periféricos:** TIM3 (PWM), GPIO (botón), LPUART1 (CLI), ADC1 (VREFINT, temperatura), SPI1 (SX1276), RCC/MCO.
3. **Pines:** tabla de la sección 1.
4. **PSC, ARR, CCR:** sección 5; PSC mínimo para ARR de 16 bits, CCR = D·(ARR+1).
5. **PWM medido:** sale de 32 MHz / ((PSC+1)(ARR+1)); cualquier diferencia viene del HSI (±1 %).
6. **Fade:** percepción logarítmica; gamma 2.2 (sección 6).
7. **Botón:** 4 estados, 20 ms con `millis()`, un evento al confirmar la pulsación.
8. **Comando:** terminal → USB → ST-LINK → LPUART1 RX (PA3) → `serial_task` → `cli_process_line` → módulo → respuesta por PA2.
9. **Validación:** solo dígitos, rango, número de argumentos; se informa lo aplicado.
10. **Reutilizables:** los módulos en C (`button_fsm`, `line_buffer`, `cli_parse`, `brightness`, `pwm_timing`, `clock_decode`, `application`), probados en el PC (sección 13), y la tabla de `cli`.
11. **Verificación:** sección 10, comparando `status` con la captura.

## 12. Verificación en simulación (Renode)

> **Esto es una simulación, no una medición sobre la placa.** Se ejecutó el `.elf`
> compilado de este firmware en el emulador [Renode](https://renode.io) 1.17.1, que
> modela el STM32L072. Sirve para comprobar que el firmware hace lo que reporta
> (registros, CLI, máquina del botón, tiempos del PWM), pero no reemplaza la captura con
> Logic 2: no reproduce la electrónica del LED, el ruido ni la tolerancia del HSI16.

### Cómo se hizo

| Archivo | Qué hace |
|---|---|
| [`sim/correr_simulacion.py`](sim/correr_simulacion.py) | Prepara la plataforma, ejecuta Renode, mide los flancos y al final llama al veredicto |
| [`sim/verificar_simulacion.py`](sim/verificar_simulacion.py) | Compara cada caso de la sección 10 con lo esperado y decide PASA / FALLA (ver abajo) |
| [`sim/simulacion.resc`](sim/simulacion.resc) | Escribe cada comando en el LPUART1 emulado, simula el botón y deja marcas por caso |
| [`sim/concurrencia.resc`](sim/concurrencia.resc) | Caso 14: eventos cercanos en el tiempo (fade, botón con rebotes y dos comandos en la misma ráfaga); salidas en `sim/resultados/concurrencia/` |
| [`sim/lrwan1_ajustes.repl`](sim/lrwan1_ajustes.repl) | Conecta TIM3_CH2 a PB5 con AF4 y pone una "sonda" en PB5 |
| [`sim/sonda.py`](sim/sonda.py) | Registra cada cambio de PB5 con el **tiempo virtual** del microcontrolador, como un canal de analizador lógico; en el caso 14 también cada byte que transmite el LPUART1 |
| [`sim/resultados/`](sim/resultados/) | `uart.txt` (terminal), `eventos.csv` (flancos), `mediciones.md`, `veredicto.md`, `pwm_simulado.png`, `renode.log` |

```bash
pio run                                                  # genera el .elf
python3 sim/correr_simulacion.py --renode <ruta>/renode  # los dos .resc, ≈ 40 s (renode.exe en Windows)
python3 sim/correr_simulacion.py --renode <ruta>/renode --escenario concurrencia  # solo el caso 14
python3 sim/verificar_simulacion.py                      # solo el veredicto, sin emular
```

Ajustes al modelo de Renode, todos justificados con documentación de ST:
- **Timers a 32 MHz.** El modelo crea los timers a 10 MHz fijos; el firmware los deja a
  32 MHz (HSI16 × 4 / 2, APB /1). El script genera la plataforma a partir de la de Renode
  cambiando solo ese valor. Primero se probó con `timer3 Frequency 32000000`, pero eso
  solo cambia el contador y no los comparadores: el tiempo en alto salía como CCR / 10 MHz
  (por ejemplo 800 µs para CCR = 8000).
- **PB5 con AF4 = TIM3_CH2.** Es lo que dice la tabla de funciones alternativas de la HAL
  (`stm32l0xx_hal_gpio_ex.h`) y lo que usa el core; el modelo de Renode lo tenía en AF2.

### Veredicto automático

`correr_simulacion.py` solo registra; [`sim/verificar_simulacion.py`](sim/verificar_simulacion.py)
(Python 3, solo biblioteca estándar) decide. Mide `eventos.csv` con las mismas funciones de
`correr_simulacion.py`, lee `uart.txt` y compara cada caso de la tabla de la sección 10 con
tolerancias explícitas: periodo ±0,1 %, tiempo en alto ±0,1 % (mínimo un ciclo de 32 MHz,
31,25 ns), duty ±0,01 puntos, al menos 5 ciclos por caso, salida fija sin flancos, y el texto
exacto de la terminal (`help` con los 16 usos, `status` con `32000000 Hz` y `TIM3 CH2`, cada
mensaje de error, `Raw edges: 8, valid presses: 1, bounces rejected: 3`). Los casos 11 (MCO),
12 (`radio`) y 13 (`adc`) salen como **NO VERIFICABLE EN EMULADOR** con el motivo, no como
falla. Imprime la tabla, escribe [`sim/resultados/veredicto.md`](sim/resultados/veredicto.md)
y termina con código 0 solo si pasan todos los casos verificables; `correr_simulacion.py` lo
llama al final (también con `--solo-analizar`) y devuelve ese mismo código.

**Resultado después de pasar la lógica a C** (sección 13): la simulación se volvió a correr
en Linux con Renode 1.17.1 portable sobre el firmware con los módulos en C. Veredicto:
**PASA**, 12 de 12 casos verificables y 3 no verificables en el emulador. `uart.txt` es
idéntico byte a byte al de la ejecución anterior a la refactorización. `eventos.csv` tiene los
mismos 1172 flancos de PB5 con la misma secuencia de niveles, desplazados entre 0,17 y
1,77 µs de tiempo virtual; periodos, tiempos en alto y duties no cambian (`mediciones.md`).
`simulacion.resc` agrega las marcas `pwm_off` y `fin_simulacion` para medir el caso
`pwm off`. El firmware termina las líneas con CRLF; el script guarda `uart.txt` con LF, como
está en el repositorio. En ese equipo no estaba matplotlib, así que `pwm_simulado.png` es la
de la ejecución anterior (el script la conserva y lo avisa).

**Resultado con el caso 14** (`correr_simulacion.py` con los dos escenarios, código de salida 0):
**PASA**, 13 de 13 casos verificables y 3 no verificables en el emulador. La corrida base dio
los mismos `uart.txt`, `eventos.csv` y `mediciones.md` que antes (solo cambian las horas de
`renode.log`), y dos corridas de `concurrencia.resc` dieron el mismo `eventos.csv`.

### Eventos cercanos en el tiempo (caso 14)

[`sim/concurrencia.resc`](sim/concurrencia.resc) arranca el firmware, envía `fade gamma` y deja
correr el fade 0,6 s. En t0 = 0,800 s (tiempo virtual) B1 se pulsa con 3 rebotes (flancos en
t0, +2, +3, +4, +5, +6 y +7 ms); en t0 + 1 ms llegan `set frequency 2000` y `status` en la misma
ráfaga (26 B), con B1 todavía rebotando. B1 queda pulsado 150 ms y se suelta con 1 rebote;
después se piden `button` y `status`. La sonda registra PB5 y cada byte que transmite el LPUART1.

Lo esperado se escribió a partir del código **antes** de ejecutar el escenario (está en
`ESPERADO_CONC` de `verificar_simulacion.py`):

| # | Esperado (antes de correr) | Observado (Renode, tiempo virtual) | Estado |
|---|---|---|---|
| 14.1 | Los dos comandos se atienden en orden, una línea por vuelta de `loop()`, sin perder caracteres (26 B < 64 B del buffer RX del core); respuesta exacta `OK, applied PWM frequency: 2000.000 Hz = 32000000 / ((0 + 1) * (15999 + 1))` | Eco completo de los dos y en orden; respuesta exacta | ✅ |
| 14.2 | `status` atendido durante el antirrebote: `Mode: fade`, `Button: DEBOUNCE_PRESS, presses: 0`, `PWM frequency: 2000.000 Hz` | `Mode: fade, curve: gamma 2.2, brightness: 31 %`, `Button: DEBOUNCE_PRESS, presses: 0`, `Duty cycle: 7.6 % (PSC=0 ARR=15999 CCR=1216)` | ✅ |
| 14.3 | Respuesta a `set frequency` y fin de la de `status` antes de 1 ms desde la inyección | **No se cumplió:** `OK, applied` a 3,466 ms y prompt final a 5,183 ms. Renode entregó los bytes recibidos uno cada 179,8 µs (marcas del eco); los terminadores llegaron a 3,422 y 4,682 ms y el firmware respondió **44 µs** y **67 µs** después de cada uno | ✅ con el criterio revisado (< 1 ms desde el terminador) |
| 14.4 | 1 ms → 500 µs con a lo sumo 1 periodo irregular; primer periodo de 500 µs antes de 1 ms desde la inyección | 999,97 µs → 499,97 µs con 1 periodo irregular de 1,3321 ms. **No se cumplió** la latencia: 4,459 ms desde la inyección, 1,037 ms desde el terminador. Tras `refresh()` el TIM3 de Renode completó un periodo más con el ARR anterior y sin pulso (lo mismo en el caso 5: 2 ms) | ✅ con el criterio revisado (≤ 1 periodo anterior + 0,1 ms desde el terminador) |
| 14.5 | El fade sigue: pasos cada 20 ms ± 1 ms antes y durante los eventos; el cambio de frecuencia conserva el duty | 6 pasos, intervalos 19,999 / 19,999 / 19,999 / 19,999 / 20,331 ms; 2 pasos entre la ráfaga y el paro; duty 5,20 → 5,60 → 6,10 → 6,60 → 7,10 → 7,60 → 8,20 %, sin paso extra al cambiar a 2 kHz | ✅ |
| 14.6 | La pulsación se confirma 19–20 ms después del último flanco de B1 → LEVEL 0 % → CCR2 = 0; primer periodo sin pulso entre 19,0 y 20,6 ms; luego 0 flancos | Último pulso a 18,958 ms y primer periodo sin pulso a **19,458 ms** del último flanco de B1; 0 flancos en los 263,5 ms siguientes, nivel 0 | ✅ |
| 14.7 | `Raw edges: 10, valid presses: 1, bounces rejected: 4`; estado final LEVEL 0 %, `RELEASED`, `presses: 1`, CCR = 0, 2000 Hz | Igual | ✅ |

**Qué no salió como se esperaba y por qué.** Las dos expectativas que fallaron suponían que
Renode entrega la ráfaga de una vez y que el evento de actualización forzado por `refresh()`
empieza el periodo nuevo enseguida. Ninguna de las dos cosas depende del firmware: medido desde
el terminador de cada línea, la CLI respondió en 44 y 67 µs, y el periodo nuevo apareció al
terminar el periodo que el modelo completa con el ARR anterior. En la placa, según el manual de
referencia (RM0367), el bit UG reinicia el contador y carga PSC, ARR y CCR en ese momento, así
que el periodo de 500 µs empezaría al ejecutar `refresh()`; eso queda por medir con Logic 2. El
veredicto usa el criterio revisado (`CRITERIO_REVISADO` en `verificar_simulacion.py`) y sigue
informando la expectativa original como no cumplida en
[`sim/resultados/veredicto.md`](sim/resultados/veredicto.md).

**En la placa** la misma secuencia tendría otra temporización (calculada, no medida): los 26 B
llegan en 2,3 ms (86,8 µs por byte) y la respuesta a `status` (271 B) ocupa 23,5 ms de línea;
como el buffer de transmisión del core es de 64 B, el lazo queda esperando ≈ 18 ms mientras se
imprime, sin muestrear B1 ni avanzar el fade. La pulsación igual se cuenta una vez (la máquina
ve el nivel al volver), pero se confirmaría más tarde y `Raw edges` podría ser menor que 10.

### Terminal (extracto de `sim/resultados/uart.txt`)

```text
> clock
SYSCLK source: PLL (HSI16 x4 /2)
SYSCLK: 32000000 Hz (from RCC registers), HAL: 32000000 Hz
HCLK:  32000000 Hz (AHB /1)
PCLK1: 32000000 Hz (APB1 /1)
PCLK2: 32000000 Hz (APB2 /1)
APB1 timers (TIM2/3): 32000000 Hz, APB2 timers (TIM21/22): 32000000 Hz
PWM uses TIM3, HardwareTimer reports 32000000 Hz
Serial = LPUART1 (PA2/PA3), clock PCLK1, BRR=71111 -> 115200 baud
Flash latency: 1 WS, voltage range: 1
MCO (PA8): off
> set frequency 500
OK, applied PWM frequency: 500.000 Hz = 32000000 / ((0 + 1) * (63999 + 1))
> set duty 50
OK, applied Duty cycle: 50.0 % = 32000 / (63999 + 1)
> set frequency 1000
OK, applied PWM frequency: 1000.000 Hz = 32000000 / ((0 + 1) * (31999 + 1))
> set duty 25
OK, applied Duty cycle: 25.0 % = 8000 / (31999 + 1)
> timer
TIM3 channel 2, input clock 32000000 Hz
Counter: up, edge-aligned
Output compare mode: 6 (PWM mode 1), CCR preload: off
Polarity: active high
PSC=0 ARR=31999 CCR=8000
> hola
ERROR: unknown command 'hola'. Type 'help'.
> set duty 150
ERROR: duty must be an integer between 0 and 100 %
> button
State: RELEASED, pin now: LOW, active level: HIGH
Raw edges: 8, valid presses: 1, bounces rejected: 3
```

### PWM medido en PB5 emulado

![PWM simulado](sim/resultados/pwm_simulado.png)

| Caso | Periodo | Frecuencia | Tiempo alto | Duty | Esperado |
|---|---|---|---|---|---|
| 500 Hz, 50 % | 2,0000 ms | 500,008 Hz | 1,0000 ms | 50,00 % | 2 ms / 1 ms |
| 1000 Hz, 50 % | 999,97 µs | 1000,031 Hz | 500,00 µs | 50,00 % | 1 ms / 500 µs |
| 1000 Hz, 25 % | 999,97 µs | 1000,031 Hz | 250,00 µs | 25,00 % | 1 ms / 250 µs |
| Tras comandos inválidos | 999,97 µs | 1000,031 Hz | 250,00 µs | 25,00 % | sin cambios |
| Una pulsación de B1 (0 → 20 %, gamma) | 999,97 µs | 1000,031 Hz | 29,00 µs | 2,90 % | 2,9 % |
| Gamma 20 / 40 / 60 / 80 % | 999,97 µs | 1000,03 Hz | 29 / 133 / 325 / 612 µs | 2,90 / 13,30 / 32,50 / 61,20 % | tabla de la sec. 6 |
| Lineal 20 / 40 / 60 / 80 % | 999,97 µs | 1000,03 Hz | 200 / 400 / 600 / 800 µs | 20 / 40 / 60 / 80 % | tabla de la sec. 6 |

Tabla completa por caso: [`sim/resultados/mediciones.md`](sim/resultados/mediciones.md).

### Diferencias del emulador (no son del firmware)

| Observación | Causa |
|---|---|
| Periodo 999,97 µs en vez de 1000,00 µs (31 ns menos) | Un ciclo de 32 MHz: el modelo de Renode usa ARR como periodo en lugar de ARR + 1. Los registros sí tienen ARR = 31999 → (31999 + 1) / 32 MHz = 1 ms en la placa |
| `CCR preload: off` | Renode ignora el bit OC2PE (lo avisa en `renode.log`); el firmware lo escribe (CCMR1 = 0x6800) |
| `radio` responde 0x00 | No hay un SX1276 modelado en el SPI1 (`spi1: SPI transmission while no SPI peripheral is connected`) |
| `adc` da error | El ADC de Renode no modela VREFINT ni el sensor de temperatura; el firmware lo detecta y lo informa |
| MCO sin señal | Renode no genera la salida de reloj; el registro RCC_CFGR.MCOSEL sí queda configurado |
| Rebotes del botón | Son sintéticos (3 al pulsar, 2 al soltar, de 1–3 ms), inyectados con `gpioPortB OnGPIO 2` |
| Bytes recibidos cada 179,8 µs | Ritmo con el que el LPUART1 de Renode entregó la ráfaga del caso 14 (marcas de tiempo del eco); en la línea real son 86,8 µs por byte |
| Bytes transmitidos sin tiempo de línea | El modelo entrega cada byte al escribir TDR (≈ 0,7 µs entre bytes de una respuesta): en Renode no aparece la espera por el buffer de transmisión lleno |
| Un periodo con el ARR anterior tras `refresh()` | Después del evento de actualización forzado, el TIM3 del modelo completa un periodo más con el ARR viejo y sin pulso (casos 5 y 14); en la placa, UG carga el ARR nuevo de inmediato |

## 13. Pruebas en el PC (módulos en C)

> Estas pruebas ejecutan la lógica del firmware en el PC, sin placa ni emulador. Comprueban
> los cálculos y las máquinas de estados; los registros, los pines y la UART se verifican en
> Renode (sección 12) y con Logic 2 (sección 10).

### Cómo se ejecutan

```bash
cd redsiliente-lora/firmware/gateway_cli_pwm
make -C test/host
```

El [`Makefile`](test/host/Makefile) compila con `gcc -std=c11 -Wall -Wextra -Werror -pedantic`
solo los siete módulos `.c` de `src/` y sus pruebas, ejecuta el programa y muestra una línea
`PASS` o `FAIL` por prueba (`módulo/prueba`) y el total. Una advertencia de compilación o una
comprobación fallida hace que `make` termine con error. El ejecutable se crea en un
directorio temporal que se borra al terminar. No hacen falta bibliotecas externas: las
afirmaciones son propias ([`test/host/check.h`](test/host/check.h)). No son pruebas de
`pio test` (Unity en la placa): se ejecutan en el PC con `make`.

Resultado actual:

```text
54 tests, 439 checks, 0 failures
```

### Qué se comprueba

| Archivo | Módulo | Qué se comprueba | Referencia |
|---|---|---|---|
| `test_pwm_timing.c` | `pwm_timing.c` | Las 6 filas de la tabla (PSC/ARR/CCR y la frecuencia leída de vuelta: 1 Hz → `1.000`); PSC mínimo (489 Hz → PSC 0, 488 Hz → PSC 1); duty 0 y 100 % (CCR = ARR + 1); rechazo de 0 Hz, duty > 100 %, reloj 0 y frecuencias sin 2 cuentas por periodo, sin tocar la salida; rango 1–100 000 Hz de la CLI; redondeo de CCR | sec. 5 |
| `test_brightness.c` | `brightness.c` | Tabla gamma y lineal (duty y CCR a 1 kHz: 928 / 4256 / 10400 / 19584 y 6400 / 12800 / 19200 / 25600); límites exactos en 0 y 100 %, recorte por encima de 100; gamma creciente y por debajo de la lineal; niveles del botón | sec. 6 |
| `test_button_fsm.c` | `button_fsm.c` | Cada fila de la tabla de transiciones; rebote de menos de 20 ms contado y vuelta al estado previo; un solo evento a los 20 ms y ninguno más con el botón mantenido 1 min; vuelta de `millis()`; la secuencia de la simulación (3 rebotes al pulsar, 2 al soltar) da `Raw edges: 8, valid presses: 1, bounces rejected: 3`, igual que `sim/resultados/uart.txt` | sec. 7 y 12 |
| `test_line_buffer.c` | `line_buffer.c` | `\r`, `\n` y `\r\n` dan una sola línea; `\r\r` y `\n\r` dan dos; retroceso y DEL con su eco; solo ASCII imprimible (0x20–0x7E); 64 caracteres entran, 65 se descartan sin eco del sobrante y la línea siguiente funciona | sec. 8 |
| `test_cli_parse.c` | `cli_parse.c` | `150` y 9 cifras se aceptan; `abc`, vacío, `-1`, `+1`, `1a`, espacios, `1.5`, `0x10` y 10 caracteres se rechazan sin tocar el valor; `linear` / `gamma`; `on` / `off` con exactamente un argumento; palabras separadas por espacios y tabuladores, máximo 4 (con 5: `too many arguments`) | sec. 8 |
| `test_clock_decode.c` | `clock_decode.c` | Extracción de campos de `RCC_CFGR`; el valor que deja `SystemClock_Config()` (PLL ×4 /2, AHB y APB /1, TIM3 a 32 MHz); los 16 valores de HPRE y los 8 de PPRE; reloj de timers ×2 cuando el APB divide; `BRR = 71111` → 115 200 baudios | sec. 4 |
| `test_application.c` | `application.c` | Arranque en LEVEL con gamma; ciclo 0 → 20 → … → 100 → 0 % con sus duties; MANUAL con `set duty` y rechazo de más de 100 % sin tocar el PWM; `set brightness` solo con niveles; la pulsación desde MANUAL o FADE vuelve a 0 %; cambio de curva; fade de 20 ms por paso, 0 → 100 → 0 % en 4 s | sec. 6 y 7 |

`application.c` llama a `pwm_set_duty_permille()`; en el PC lo reemplaza un doble de prueba
([`test/host/stub_pwm.c`](test/host/stub_pwm.c)) que guarda el último duty y cuenta las
llamadas, con el mismo límite de 1000 por mil que `pwm.cpp`.
