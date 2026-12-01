# Veredicto de la simulación en Renode

Generado por `sim/verificar_simulacion.py` a partir de `eventos.csv` (flancos de PB5,
medidos con las funciones de `correr_simulacion.py`) y `uart.txt` (terminal). Es una
simulación del firmware compilado, no una medición sobre la placa.

**Resultado: PASA** — 12 casos verificables: 12 pasan, 0 fallan; 3 no verificables en el emulador.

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
