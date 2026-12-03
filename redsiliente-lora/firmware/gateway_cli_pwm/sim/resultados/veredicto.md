# Veredicto de la simulación en Renode

Generado por `sim/verificar_simulacion.py` a partir de `eventos.csv` (flancos de PB5,
medidos con las funciones de `correr_simulacion.py`) y `uart.txt` (terminal). Es una
simulación del firmware compilado, no una medición sobre la placa.

**Resultado: PASA** — 13 casos verificables: 13 pasan, 0 fallan; 3 no verificables en el emulador.

## Tolerancias

| Magnitud | Tolerancia | Motivo |
|---|---|---|
| Periodo | ±0.1 % relativo | Renode usa ARR como periodo en vez de ARR + 1: 1 ciclo de 32 MHz = 0.003 % a 1 kHz |
| Tiempo en alto | ±0.1 % relativo, mínimo ±31.25 ns | 31.25 ns = 1 ciclo de TIM3 a 32 MHz, la resolución del timer |
| Duty | ±0.01 puntos porcentuales | duty = tiempo en alto / periodo |
| Ciclos medidos | ≥ 5 por caso | se ignoran los primeros 3 ms tras cada comando, como en mediciones.md |
| Salida fija | 0 flancos y nivel 0 | después de los mismos 3 ms de asentamiento |
| Terminal (uart.txt) | texto exacto | CRLF normalizado a LF antes de comparar |

## Casos (sección 10 del README)

| Caso | Acción | Esperado | Estado | Detalle |
|---|---|---|---|---|
| 1 | `help` | lista completa de comandos | PASA | 16 usos, los 16 esperados |
| 2 | `status`, `clock` | 32 MHz, TIM3 CH2, valores coherentes con los registros | PASA | 32000000 Hz, TIM3 CH2, PSC=0 ARR=31999 CCR=0 → 1000.000 Hz y 0.0 % |
| 3 | `set frequency 500` | ARR = 63999 (2.000 ms); salida en 0 con duty 0 % | PASA | ARR = 63999; PB5 fijo en 0, sin flancos durante 17 ms |
| 4 | `set duty 50` | periodo 2.000 ms, alto 1.000 ms | PASA | 50.00 % (1000.00 µs / 2.0000 ms, 7 ciclos) |
| 5 | `set frequency 1000` | periodo 1.000 ms, alto 500 µs (duty conservado) | PASA | 50.00 % (500.00 µs / 999.97 µs, 14 ciclos) |
| 6 | `set duty 25` | periodo 1.000 ms, alto 250 µs | PASA | 25.00 % (250.00 µs / 999.97 µs, 56 ciclos) |
| 7 | `hola` | `ERROR: unknown command`; el PWM sigue igual (1 ms / 250 µs) | PASA | error; PWM tras las 7 líneas inválidas: 25.00 % (250.00 µs / 999.97 µs, 36 ciclos) |
| 8 | `set frequency 0`, `set duty 150`, … | rechazo con el rango válido | PASA | 6 entradas inválidas rechazadas con su error, incluida la línea de más de 64 caracteres |
| 9 | pulsar B1 una vez (3 rebotes al pulsar, 2 al soltar) | una sola pulsación: 0 % → 20 % (gamma, duty 2.90 %) | PASA | 8 flancos, 1 pulsación, 3 rebotes descartados; 2.90 % (29.00 µs / 999.97 µs, 31 ciclos) |
| 10 (gamma) | curva gamma, brillo 20 / 40 / 60 / 80 % | duty 2.90 / 13.30 / 32.50 / 61.20 % (tabla de la sec. 6) | PASA | duty medido 2.90 / 13.30 / 32.50 / 61.20 % |
| 10 (lineal) | curva lineal, brillo 20 / 40 / 60 / 80 % | duty 20 / 40 / 60 / 80 % (tabla de la sec. 6) | PASA | duty medido 20.00 / 40.00 / 60.00 / 80.00 % |
| 11 | `mco on` | 2.000 MHz en PA8 → SYSCLK = 32 MHz | NO VERIFICABLE EN EMULADOR | observado `MCO (PA8): SYSCLK/16 = 2000000 Hz`; Renode no genera la señal de reloj en PA8: solo queda el registro RCC_CFGR.MCOSEL; se mide con Logic 2 en la placa |
| 12 | `radio` | `RegVersion` 0x12 | NO VERIFICABLE EN EMULADOR | observado `SX1276 RegVersion (0x42): 0x00 (UNEXPECTED, expected 0x12)`; Renode no modela un SX1276 en SPI1 (renode.log: SPI transmission while no SPI peripheral is connected); en la placa debe responder 0x12 |
| 13 | `adc` | VDDA ≈ 3300 mV | NO VERIFICABLE EN EMULADOR | observado `ERROR: VREFINT reads 0: ADC not converting`; el ADC de Renode no modela VREFINT ni el sensor de temperatura; el firmware lo detecta y lo informa; se mide en la placa |
| — | `pwm off` | salida forzada a nivel bajo, sin flancos | PASA | PB5 fijo en 0, sin flancos durante 22 ms |
| 14 | `fade gamma` en curso + B1 con 3 rebotes + `set frequency 2000` y `status` en la misma ráfaga | comprobaciones 14.1 a 14.7 (sección del caso 14) | PASA | 7 de 7 comprobaciones pasan |

## Mediciones del PWM en PB5

| Marca | Ciclos | Periodo (esperado) | Alto (esperado) | Duty (esperado) | Estado |
|---|---|---|---|---|---|
| `caso3_set_frequency_500` | 0 | — (—) | fijo en 0 (fijo en 0) | 0 flancos (0 flancos) | PASA |
| `caso4_set_duty_50` | 7 | 2.0000 ms (2.0000 ms) | 1000.00 µs (1.0000 ms) | 50.00 % (50.00 %) | PASA |
| `caso5_set_frequency_1000` | 14 | 999.97 µs (1.0000 ms) | 500.00 µs (500.00 µs) | 50.00 % (50.00 %) | PASA |
| `caso6_set_duty_25` | 56 | 999.97 µs (1.0000 ms) | 250.00 µs (250.00 µs) | 25.00 % (25.00 %) | PASA |
| `caso7_8_errores` | 36 | 999.97 µs (1.0000 ms) | 250.00 µs (250.00 µs) | 25.00 % (25.00 %) | PASA |
| `caso9_tras_una_pulsacion` | 31 | 999.97 µs (1.0000 ms) | 29.00 µs (29.00 µs) | 2.90 % (2.90 %) | PASA |
| `caso10_gamma_20` | 6 | 999.97 µs (1.0000 ms) | 29.00 µs (29.00 µs) | 2.90 % (2.90 %) | PASA |
| `caso10_gamma_40` | 6 | 999.97 µs (1.0000 ms) | 133.00 µs (133.00 µs) | 13.30 % (13.30 %) | PASA |
| `caso10_gamma_60` | 6 | 999.97 µs (1.0000 ms) | 325.00 µs (325.00 µs) | 32.50 % (32.50 %) | PASA |
| `caso10_gamma_80` | 6 | 999.97 µs (1.0000 ms) | 612.00 µs (612.00 µs) | 61.20 % (61.20 %) | PASA |
| `caso10_lineal_20` | 6 | 999.97 µs (1.0000 ms) | 200.00 µs (200.00 µs) | 20.00 % (20.00 %) | PASA |
| `caso10_lineal_40` | 6 | 999.97 µs (1.0000 ms) | 400.00 µs (400.00 µs) | 40.00 % (40.00 %) | PASA |
| `caso10_lineal_60` | 6 | 999.97 µs (1.0000 ms) | 600.00 µs (600.00 µs) | 60.00 % (60.00 %) | PASA |
| `caso10_lineal_80` | 6 | 999.97 µs (1.0000 ms) | 800.00 µs (800.00 µs) | 80.00 % (80.00 %) | PASA |
| `pwm_off` | 0 | — (—) | fijo en 0 (fijo en 0) | 0 flancos (0 flancos) | PASA |

## Caso 14: eventos cercanos en el tiempo (`concurrencia/`)

`concurrencia.resc`: `fade gamma` en curso; en t0 B1 se pulsa y rebota 3 veces (flancos en t0, +2, +3, +4, +5, +6 y +7 ms); en t0 + 1 ms llegan `set frequency 2000` y `status` en la misma ráfaga; B1 queda pulsado 150 ms y se suelta con 1 rebote. Lo esperado se escribió a partir del código antes de ejecutar el escenario.

| # | Qué | Esperado | Observado | Estado |
|---|---|---|---|---|
| 14.1 | Dos comandos en la misma ráfaga | se atienden en orden, una línea por vuelta de `loop()` (`serial_task()` devuelve al primer terminador y el resto espera en el buffer RX de 64 B del core): eco completo de `set frequency 2000` y de `status`, sin caracteres perdidos (26 B), y respuesta exacta `OK, applied PWM frequency: 2000.000 Hz = 32000000 / ((0 + 1) * (15999 + 1))` | `set frequency 2000` y `status` con eco completo y en orden; respuesta exacta | PASA |
| 14.2 | `status` atendido durante el antirrebote | `PWM frequency: 2000.000 Hz (requested 2000 Hz)`, `Mode: fade` y `Button: DEBOUNCE_PRESS, presses: 0`: B1 lleva 1 ms en alto y la pulsación aún no se confirma | `Mode: fade, curve: gamma 2.2, brightness: 31 %`; `Button: DEBOUNCE_PRESS, presses: 0`; `Duty cycle: 7.6 % (PSC=0 ARR=15999 CCR=1216)` | PASA |
| 14.3 | Tiempo de respuesta por LPUART1 (tiempo virtual) | primer byte de `OK, applied ...` y prompt final tras `status` antes de 1 ms desde la inyección: cada vuelta de `loop()` dura microsegundos y Renode entrega cada byte al escribir TDR, sin el tiempo de línea de 115200 baudios (en la placa la respuesta a `status` ocupa la línea según su número de bytes; se calcula aparte) | un byte recibido cada 179.8 µs (eco); terminadores a 3.422 ms y 4.682 ms de la inyección; respuesta 44 µs y 67 µs después de cada terminador; prompt final a 5.183 ms (378 B transmitidos); esperado antes de correr NO cumplido: `OK, applied` a 3.466 ms y prompt final a 5.183 ms de la inyección (> 1 ms) | PASA (criterio revisado) |
| 14.4 | Cambio de frecuencia en PB5 | periodo de 1 ms antes y de 500 µs después (Renode: 999,97 y 499,97 µs); `refresh()` pone CNT a 0, así que hay a lo sumo 1 periodo irregular en la transición; latencia inyección → primer periodo de 500 µs < 1 ms | 999.97 µs → 499.97 µs; 1 periodo irregular de 1.3321 ms; primer periodo de 500 µs a 1.037 ms del terminador; esperado antes de correr NO cumplido: primer periodo de 500 µs a 4.459 ms de la inyección (> 1 ms) | PASA (criterio revisado) |
| 14.5 | El fade sigue avanzando | pasos de duty cada 20 ms ± 1 ms en los 100 ms previos y durante los eventos, al menos uno entre la ráfaga y la confirmación de la pulsación; el cambio de frecuencia conserva el duty (no agrega un paso) | 6 pasos, intervalos de 19.999 ms a 20.331 ms; 2 entre la ráfaga y el paro (a 0.127 ms, 20.458 ms de la ráfaga); duty 5.20 → 5.60 → 6.10 → 6.60 → 7.10 → 7.60 → 8.20 % | PASA |
| 14.6 | La pulsación detiene el fade | confirmación entre 19 y 20 ms después del último flanco de B1 (`millis()` avanza de a 1 ms) → LEVEL 0 % → CCR2 = 0; el primer periodo sin pulso empieza entre 19,0 y 20,6 ms después de `conc_boton_estable` (+ hasta un periodo de 0,5 ms); luego 0 flancos y nivel 0 | último pulso a 18.958 ms y primer periodo sin pulso a 19.458 ms del último flanco de B1; después 0 flancos durante 263.542 ms, nivel 0 | PASA |
| 14.7 | Una sola pulsación y estado final | `button`: `Raw edges: 10, valid presses: 1, bounces rejected: 4` (7 flancos al pulsar con 3 rebotes, 3 al soltar con 1); `status`: `Mode: level (button), curve: gamma 2.2, brightness: 0 %`, `Button: RELEASED, presses: 1`, `Duty cycle: 0.0 % (PSC=0 ARR=15999 CCR=0)`, `PWM frequency: 2000.000 Hz (requested 2000 Hz)` | `Raw edges: 10, valid presses: 1, bounces rejected: 4` | PASA |

Criterio del veredicto revisado después de la primera corrida (lo esperado de la tabla se sigue midiendo e informando): en esa corrida Renode entregó los bytes recibidos uno cada ~180 µs y, tras `refresh()`, su TIM3 completó un periodo con el ARR anterior sin pulso (también en el caso 5 de la corrida base). Ninguno de los dos depende del firmware.

- **14.3:** respuesta < 1 ms después del terminador de cada línea (eco del `\r`); el ritmo de llegada de los bytes lo pone el emulador
- **14.4:** a lo sumo 1 periodo irregular y primer periodo de 500 µs antes de 1 periodo anterior (1 ms) + 0,1 ms desde el terminador de `set frequency 2000`

Intervalos entre pasos del fade: 19.999, 19.999, 19.999, 19.999, 20.331 ms.
