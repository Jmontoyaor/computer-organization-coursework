"""Veredicto automatico de la simulacion en Renode (casos de la seccion 10 del README).

Uso:
    python3 verificar_simulacion.py                    # revisa resultados/ y resultados/concurrencia/
    python3 verificar_simulacion.py --resultados DIR   # otra carpeta con eventos.csv y uart.txt
    python3 verificar_simulacion.py --escenario base   # solo los casos 1 a 13 y `pwm off`
    python3 verificar_simulacion.py --escenario concurrencia   # solo el caso 14

correr_simulacion.py solo registra; este script decide. Mide los flancos de PB5 de
eventos.csv con las mismas funciones de correr_simulacion.py (leer_eventos y medir),
lee la terminal de uart.txt (CRLF normalizado a LF) y compara cada caso con lo
esperado usando las tolerancias de abajo. Imprime la tabla, escribe veredicto.md en
la carpeta de resultados y termina con codigo 0 solo si pasan todos los casos
verificables (1 si alguno falla). Los casos 11 (MCO), 12 (radio) y 13 (adc) dependen
de hardware que Renode no modela y se informan como NO VERIFICABLE EN EMULADOR.

El caso 14 (eventos cercanos en el tiempo) se evalua sobre DIR/concurrencia/, que genera
concurrencia.resc: fade en curso, pulsacion de B1 con rebotes y dos comandos en la misma
rafaga. Lo esperado (ESPERADO_CONC) se escribio a partir del codigo antes de ejecutarlo.

Solo usa la biblioteca estandar de Python 3.
"""
import argparse
import csv
import re
import sys
from pathlib import Path

sys.dont_write_bytecode = True  # sin __pycache__ dentro de sim/
import correr_simulacion as cs  # noqa: E402

F_TIM = 32_000_000     # reloj de TIM3 que deja el firmware (HSI16 x4 /2, APB1 /1)
CICLO_TIM = 1 / F_TIM  # 31,25 ns: resolucion del timer
TOL_PERIODO = 0.001    # +-0,1 % relativo
TOL_ALTO = 0.001       # +-0,1 % relativo, nunca menos de 1 ciclo del timer
TOL_DUTY_PP = 0.01     # +-0,01 puntos porcentuales
MIN_CICLOS = 5         # ciclos completos medidos por caso, como minimo

PASA, FALLA, NO_VERIFICABLE = "PASA", "FALLA", "NO VERIFICABLE EN EMULADOR"

TOLERANCIAS = [
    ("Periodo", "±0.1 % relativo",
     "Renode usa ARR como periodo en vez de ARR + 1: 1 ciclo de 32 MHz = 0.003 % a 1 kHz"),
    ("Tiempo en alto", "±0.1 % relativo, mínimo ±31.25 ns",
     "31.25 ns = 1 ciclo de TIM3 a 32 MHz, la resolución del timer"),
    ("Duty", "±0.01 puntos porcentuales", "duty = tiempo en alto / periodo"),
    ("Ciclos medidos", f"≥ {MIN_CICLOS} por caso",
     f"se ignoran los primeros {cs.SETTLE_S * 1e3:.0f} ms tras cada comando, como en mediciones.md"),
    ("Salida fija", "0 flancos y nivel 0", "después de los mismos 3 ms de asentamiento"),
    ("Terminal (uart.txt)", "texto exacto", "CRLF normalizado a LF antes de comparar"),
]

# Lo esperado en PB5 por marca de simulacion.resc: (periodo s, tiempo en alto s, duty %).
# Periodo = (ARR + 1) / 32 MHz y alto = CCR / 32 MHz (tablas de las secciones 5 y 6).
PWM_ESPERADO = {
    "caso4_set_duty_50": (2.000e-3, 1000e-6, 50.00),
    "caso5_set_frequency_1000": (1.000e-3, 500e-6, 50.00),
    "caso6_set_duty_25": (1.000e-3, 250e-6, 25.00),
    "caso7_8_errores": (1.000e-3, 250e-6, 25.00),
    "caso9_tras_una_pulsacion": (1.000e-3, 29e-6, 2.90),
    "caso10_gamma_20": (1.000e-3, 29e-6, 2.90),
    "caso10_gamma_40": (1.000e-3, 133e-6, 13.30),
    "caso10_gamma_60": (1.000e-3, 325e-6, 32.50),
    "caso10_gamma_80": (1.000e-3, 612e-6, 61.20),
    "caso10_lineal_20": (1.000e-3, 200e-6, 20.00),
    "caso10_lineal_40": (1.000e-3, 400e-6, 40.00),
    "caso10_lineal_60": (1.000e-3, 600e-6, 60.00),
    "caso10_lineal_80": (1.000e-3, 800e-6, 80.00),
}

USOS_HELP = [
    "help", "status", "frequency", "duty", "set frequency <1-100000>", "set duty <0-100>",
    "set brightness <0|20|..|100>", "set curve <linear|gamma>", "fade <linear|gamma|off>",
    "pwm <on|off>", "clock", "mco <on|off>", "timer", "button", "adc", "radio",
]

LINEA_LARGA = ("esta linea es mucho mas larga que los sesenta y cuatro caracteres "
               "que admite el buffer")
ERROR_FRECUENCIA = "ERROR: frequency must be an integer between 1 and 100000 Hz"
ERROR_DUTY = "ERROR: duty must be an integer between 0 and 100 %"
ENTRADAS_INVALIDAS = [
    ("set frequency 0", ERROR_FRECUENCIA),
    ("set frequency 200000", ERROR_FRECUENCIA),
    ("set duty 150", ERROR_DUTY),
    ("set duty abc", ERROR_DUTY),
    ("set brightness 33", "ERROR: brightness must be one of 0, 20, 40, 60, 80, 100"),
    (LINEA_LARGA[:64], "ERROR: line longer than 64 characters, discarded"),  # eco cortado en 64
]

CURVAS = {
    "gamma": ("gamma 2.2", [(20, "2.9", 928), (40, "13.3", 4256), (60, "32.5", 10400),
                            (80, "61.2", 19584)]),
    "lineal": ("linear", [(20, "20.0", 6400), (40, "40.0", 12800), (60, "60.0", 19200),
                          (80, "80.0", 25600)]),
}


class Caso:
    def __init__(self, caso, accion, esperado):
        self.caso, self.accion, self.esperado = caso, accion, esperado
        self.fallas, self.observado = [], []
        self.motivo_no_verificable = None
        self.revisado = None           # criterio del veredicto si cambio tras la 1.a corrida
        self.original_cumplido = None  # si se cumplio lo esperado antes de correr

    def exigir(self, condicion, falla):
        if not condicion:
            self.fallas.append(falla)
        return condicion

    @property
    def estado(self):
        if self.motivo_no_verificable:
            return NO_VERIFICABLE
        return FALLA if self.fallas else PASA

    @property
    def detalle(self):
        if self.motivo_no_verificable:
            return "; ".join(self.observado + [self.motivo_no_verificable])
        return "; ".join(self.fallas or self.observado)


# ---------------------------------------------------------------- terminal (uart.txt)

def leer_uart(carpeta):
    """Lista de (comando, lineas de respuesta) en el orden de la terminal."""
    texto = (carpeta / "uart.txt").read_text(encoding="utf-8", errors="replace")
    bloques = []
    for linea in texto.replace("\r\n", "\n").split("\n"):
        linea = linea.rstrip("\r")
        if linea.startswith("> "):
            bloques.append((linea[2:], []))
        elif bloques and linea:
            bloques[-1][1].append(linea)
    return bloques


def respuesta(bloques, comando, vez=1):
    vistas = 0
    for cmd, lineas in bloques:
        if cmd == comando:
            vistas += 1
            if vistas == vez:
                return lineas
    return None


def exigir_respuesta(caso, bloques, comando, linea, vez=1, exacta=False):
    """La respuesta a la vez-esima aparicion de comando contiene linea (o es solo linea)."""
    lineas = respuesta(bloques, comando, vez)
    nombre = f"`{comando}`" + (f" (vez {vez})" if vez > 1 else "")
    if not caso.exigir(lineas is not None, f"no aparece `> {comando}` en uart.txt"):
        return None
    if exacta:
        caso.exigir(lineas == [linea], f"{nombre} respondió {lineas!r}, se esperaba {[linea]!r}")
    else:
        caso.exigir(linea in lineas, f"{nombre} no contiene `{linea}`")
    return lineas


def primera_linea(bloques, comando):
    lineas = respuesta(bloques, comando)
    return f"`{lineas[0]}`" if lineas else "sin respuesta en uart.txt"


# ---------------------------------------------------------------- PB5 (eventos.csv)

def ventana(marcas, nombre):
    """(t0, t1) de una marca, con la misma regla que correr_simulacion.analizar()."""
    for i, (t0, marca) in enumerate(marcas):
        if marca == nombre:
            t1 = marcas[i + 1][0] if i + 1 < len(marcas) else t0 + 0.02
            return t0, t1
    return None


def dentro(medido, esperado, tolerancia):
    return abs(medido - esperado) <= tolerancia


def exigir_pwm(caso, marcas, flancos, marca, medidas):
    periodo_e, alto_e, duty_e = PWM_ESPERADO[marca]
    fila = {"marca": marca, "periodo_e": cs.fmt_t(periodo_e), "alto_e": cs.fmt_t(alto_e),
            "duty_e": f"{duty_e:.2f} %", "ciclos": 0, "periodo": "—", "alto": "—", "duty": "—"}
    medidas.append(fila)
    v = ventana(marcas, marca)
    if not caso.exigir(v is not None, f"falta la marca `{marca}` en eventos.csv"):
        fila["estado"] = FALLA
        return None
    fallas_antes = len(caso.fallas)
    m = cs.medir(flancos, *v)
    fila["ciclos"] = m["ciclos"]
    if caso.exigir(m["ciclos"] >= MIN_CICLOS,
                   f"`{marca}`: {m['ciclos']} ciclos medidos (mínimo {MIN_CICLOS})"):
        periodo, alto = m["periodo_s"], m["alto_s"]
        duty = 100 * alto / periodo
        fila.update(periodo=cs.fmt_t(periodo), alto=cs.fmt_t(alto), duty=f"{duty:.2f} %")
        caso.exigir(dentro(periodo, periodo_e, TOL_PERIODO * periodo_e),
                    f"`{marca}`: periodo {cs.fmt_t(periodo)}, esperado {cs.fmt_t(periodo_e)} ±0.1 %")
        caso.exigir(dentro(alto, alto_e, max(TOL_ALTO * alto_e, CICLO_TIM)),
                    f"`{marca}`: alto {cs.fmt_t(alto)}, esperado {cs.fmt_t(alto_e)} ±0.1 %")
        caso.exigir(dentro(duty, duty_e, TOL_DUTY_PP),
                    f"`{marca}`: duty {duty:.3f} %, esperado {duty_e:.2f} ±0.01 %")
    fila["estado"] = PASA if len(caso.fallas) == fallas_antes else FALLA
    return fila


def exigir_fijo_en_0(caso, marcas, flancos, marca, medidas):
    fila = {"marca": marca, "periodo_e": "—", "alto_e": "fijo en 0", "duty_e": "0 flancos",
            "ciclos": 0, "periodo": "—", "alto": "—", "duty": "—"}
    medidas.append(fila)
    v = ventana(marcas, marca)
    if not caso.exigir(v is not None, f"falta la marca `{marca}` en eventos.csv"):
        fila["estado"] = FALLA
        return
    t0, t1 = v
    n_flancos = sum(1 for t, _ in flancos if t0 + cs.SETTLE_S <= t < t1)
    nivel = cs.medir(flancos, t0, t1).get("nivel_fijo")
    fila.update(alto=f"fijo en {nivel}" if nivel is not None else "con PWM",
                duty=f"{n_flancos} flancos")
    ok = caso.exigir(n_flancos == 0 and nivel == 0,
                     f"`{marca}`: {n_flancos} flancos y nivel {nivel} en "
                     f"{(t1 - t0 - cs.SETTLE_S) * 1e3:.0f} ms, se esperaba 0 flancos en nivel 0")
    fila["estado"] = PASA if ok else FALLA
    if ok:
        caso.observado.append(f"PB5 fijo en 0, sin flancos durante {(t1 - t0 - cs.SETTLE_S) * 1e3:.0f} ms")


def resumen_pwm(fila):
    return f"{fila['duty']} ({fila['alto']} / {fila['periodo']}, {fila['ciclos']} ciclos)"


# ---------------------------------------------------------------- casos

def evaluar(carpeta):
    marcas, flancos = cs.leer_eventos(carpeta)
    bloques = leer_uart(carpeta)
    casos, medidas = [], []

    def nuevo(*args):
        casos.append(Caso(*args))
        return casos[-1]

    c = nuevo("1", "`help`", "lista completa de comandos")
    lineas = respuesta(bloques, "help")
    if c.exigir(lineas is not None, "no aparece `> help` en uart.txt"):
        usos = [re.split(r"\s{2,}", l.strip(), maxsplit=1)[0] for l in lineas]
        faltan = [u for u in USOS_HELP if u not in usos]
        sobran = [u for u in usos if u not in USOS_HELP]
        c.exigir(not faltan and not sobran, f"faltan {faltan}, sobran {sobran}")
        c.observado.append(f"{len(usos)} usos, los {len(USOS_HELP)} esperados")

    c = nuevo("2", "`status`, `clock`", "32 MHz, TIM3 CH2, valores coherentes con los registros")
    st = exigir_respuesta(c, bloques, "status", "System clock: 32000000 Hz (PLL)")
    exigir_respuesta(c, bloques, "status", "Timer clock: 32000000 Hz (TIM3 CH2)")
    exigir_respuesta(c, bloques, "clock", "SYSCLK: 32000000 Hz (from RCC registers), HAL: 32000000 Hz")
    if st is not None:
        texto = "\n".join(st)
        reg = re.search(r"Duty cycle: ([\d.]+) % \(PSC=(\d+) ARR=(\d+) CCR=(\d+)\)", texto)
        frec = re.search(r"PWM frequency: ([\d.]+) Hz", texto)
        if c.exigir(reg and frec, "`status` sin las líneas de frecuencia y PSC/ARR/CCR"):
            psc, arr, ccr = (int(g) for g in reg.groups()[1:])
            f_reg = f"{F_TIM / ((psc + 1) * (arr + 1)):.3f}"
            d_reg = f"{100 * ccr / (arr + 1):.1f}"
            c.exigir(frec.group(1) == f_reg, f"frecuencia {frec.group(1)} Hz ≠ {f_reg} Hz de PSC/ARR")
            c.exigir(reg.group(1) == d_reg, f"duty {reg.group(1)} % ≠ {d_reg} % de CCR/ARR")
            c.observado.append(f"32000000 Hz, TIM3 CH2, PSC={psc} ARR={arr} CCR={ccr} → "
                               f"{f_reg} Hz y {d_reg} %")

    c = nuevo("3", "`set frequency 500`", "ARR = 63999 (2.000 ms); salida en 0 con duty 0 %")
    exigir_respuesta(c, bloques, "set frequency 500",
                     "OK, applied PWM frequency: 500.000 Hz = 32000000 / ((0 + 1) * (63999 + 1))",
                     exacta=True)
    c.observado.append("ARR = 63999")
    exigir_fijo_en_0(c, marcas, flancos, "caso3_set_frequency_500", medidas)

    for numero, comando, aplicado, marca, esperado in [
            ("4", "set duty 50", "OK, applied Duty cycle: 50.0 % = 32000 / (63999 + 1)",
             "caso4_set_duty_50", "periodo 2.000 ms, alto 1.000 ms"),
            ("5", "set frequency 1000",
             "OK, applied PWM frequency: 1000.000 Hz = 32000000 / ((0 + 1) * (31999 + 1))",
             "caso5_set_frequency_1000", "periodo 1.000 ms, alto 500 µs (duty conservado)"),
            ("6", "set duty 25", "OK, applied Duty cycle: 25.0 % = 8000 / (31999 + 1)",
             "caso6_set_duty_25", "periodo 1.000 ms, alto 250 µs")]:
        c = nuevo(numero, f"`{comando}`", esperado)
        exigir_respuesta(c, bloques, comando, aplicado, exacta=True)
        fila = exigir_pwm(c, marcas, flancos, marca, medidas)
        if fila:
            c.observado.append(resumen_pwm(fila))

    c = nuevo("7", "`hola`", "`ERROR: unknown command`; el PWM sigue igual (1 ms / 250 µs)")
    exigir_respuesta(c, bloques, "hola", "ERROR: unknown command 'hola'. Type 'help'.", exacta=True)
    fila = exigir_pwm(c, marcas, flancos, "caso7_8_errores", medidas)
    if fila:
        c.observado.append("error; PWM tras las 7 líneas inválidas: " + resumen_pwm(fila))

    c = nuevo("8", "`set frequency 0`, `set duty 150`, …", "rechazo con el rango válido")
    for comando, error in ENTRADAS_INVALIDAS:
        exigir_respuesta(c, bloques, comando, error, exacta=True)
    c.observado.append(f"{len(ENTRADAS_INVALIDAS)} entradas inválidas rechazadas con su error, "
                       "incluida la línea de más de 64 caracteres")

    c = nuevo("9", "pulsar B1 una vez (3 rebotes al pulsar, 2 al soltar)",
              "una sola pulsación: 0 % → 20 % (gamma, duty 2.90 %)")
    exigir_respuesta(c, bloques, "set brightness 0",
                     "OK, applied Duty cycle: 0.0 % = 0 / (31999 + 1)", exacta=True)
    exigir_respuesta(c, bloques, "button", "Raw edges: 8, valid presses: 1, bounces rejected: 3")
    exigir_respuesta(c, bloques, "status", "Mode: level (button), curve: gamma 2.2, brightness: 20 %",
                     vez=3)
    exigir_respuesta(c, bloques, "status", "Button: RELEASED, presses: 1", vez=3)
    fila = exigir_pwm(c, marcas, flancos, "caso9_tras_una_pulsacion", medidas)
    c.observado.append("8 flancos, 1 pulsación, 3 rebotes descartados")
    if fila:
        c.observado.append(resumen_pwm(fila))

    for vez, (clave, (curva, niveles)) in enumerate(CURVAS.items(), start=1):
        duties = ["2.90", "13.30", "32.50", "61.20"] if clave == "gamma" else ["20", "40", "60", "80"]
        c = nuevo(f"10 ({clave})", f"curva {clave}, brillo 20 / 40 / 60 / 80 %",
                  f"duty {' / '.join(duties)} % (tabla de la sec. 6)")
        comando_curva = f"set curve {'gamma' if clave == 'gamma' else 'linear'}"
        exigir_respuesta(c, bloques, comando_curva, f"OK, curve: {curva}", exacta=True)
        medidos = []
        for brillo, duty, ccr in niveles:
            exigir_respuesta(c, bloques, f"set brightness {brillo}",
                             f"OK, applied Duty cycle: {duty} % = {ccr} / (31999 + 1)",
                             vez=vez, exacta=True)
            fila = exigir_pwm(c, marcas, flancos, f"caso10_{clave}_{brillo}", medidas)
            medidos.append(fila["duty"].replace(" %", "") if fila else "—")  # None: sin marca
        c.observado.append(f"duty medido {' / '.join(medidos)} %")

    for numero, comando, esperado, motivo in [
            ("11", "mco on", "2.000 MHz en PA8 → SYSCLK = 32 MHz",
             "Renode no genera la señal de reloj en PA8: solo queda el registro RCC_CFGR.MCOSEL; "
             "se mide con Logic 2 en la placa"),
            ("12", "radio", "`RegVersion` 0x12",
             "Renode no modela un SX1276 en SPI1 (renode.log: SPI transmission while no SPI "
             "peripheral is connected); en la placa debe responder 0x12"),
            ("13", "adc", "VDDA ≈ 3300 mV",
             "el ADC de Renode no modela VREFINT ni el sensor de temperatura; el firmware lo "
             "detecta y lo informa; se mide en la placa")]:
        c = nuevo(numero, f"`{comando}`", esperado)
        lineas = respuesta(bloques, comando) or []
        observado = next((l for l in lineas if "MCO" in l), None) if comando == "mco on" else None
        c.observado.append("observado " + (f"`{observado}`" if observado
                                           else primera_linea(bloques, comando)))
        c.motivo_no_verificable = motivo

    c = nuevo("—", "`pwm off`", "salida forzada a nivel bajo, sin flancos")
    exigir_respuesta(c, bloques, "pwm off", "OK, PWM output: disabled", exacta=True)
    exigir_respuesta(c, bloques, "status", "PWM output: disabled", vez=4)
    exigir_fijo_en_0(c, marcas, flancos, "pwm_off", medidas)

    return casos, medidas


# ---------------------------------------------------------------- caso 14: eventos cercanos

CONC_DIR = "concurrencia"  # subcarpeta de resultados/ que escribe concurrencia.resc
CONC_COMANDOS = ["fade gamma", "set frequency 2000", "status", "button", "status"]
CONC_RESP_FADE = "OK, fading with gamma 2.2 curve (4 s per cycle)"
CONC_RESP_FRECUENCIA = ("OK, applied PWM frequency: 2000.000 Hz = 32000000 / "
                        "((0 + 1) * (15999 + 1))")
PERIODOS = {"1 kHz": 1.0e-3, "2 kHz": 0.5e-3}  # (ARR + 1) / 32 MHz con ARR 31999 y 15999
FADE_PASO_S = 0.020         # FADE_STEP_MS de application.c
TOL_PASO_S = 0.001          # resolucion: el paso se ve al empezar un periodo (1 ms a 1 kHz)
DUTY_IGUAL_PP = 0.02        # dos periodos con el mismo nivel del fade
LATENCIA_MAX_S = 0.001
PARO_MIN_S, PARO_MAX_S = 0.0190, 0.0206
VENTANA_FADE_S = 0.100      # pasos del fade medidos antes de la rafaga

# Lo esperado, escrito a partir del codigo ANTES de ejecutar concurrencia.resc.
# t0 = marca conc_eventos (primer contacto de B1); la rafaga llega en t0 + 1 ms y B1 queda
# estable en t0 + 7 ms (marca conc_boton_estable).
# 14.3 y 14.4 no se cumplieron en la primera corrida por dos comportamientos del emulador
# (ver CRITERIO_REVISADO); se siguen midiendo y se informan como "no cumplido".
ESPERADO_CONC = [
    ("14.1", "Dos comandos en la misma ráfaga",
     "se atienden en orden, una línea por vuelta de `loop()` (`serial_task()` devuelve al "
     "primer terminador y el resto espera en el buffer RX de 64 B del core): eco completo de "
     "`set frequency 2000` y de `status`, sin caracteres perdidos (26 B), y respuesta exacta "
     f"`{CONC_RESP_FRECUENCIA}`"),
    ("14.2", "`status` atendido durante el antirrebote",
     "`PWM frequency: 2000.000 Hz (requested 2000 Hz)`, `Mode: fade` y "
     "`Button: DEBOUNCE_PRESS, presses: 0`: B1 lleva 1 ms en alto y la pulsación aún no se "
     "confirma"),
    ("14.3", "Tiempo de respuesta por LPUART1 (tiempo virtual)",
     "primer byte de `OK, applied ...` y prompt final tras `status` antes de 1 ms desde la "
     "inyección: cada vuelta de `loop()` dura microsegundos y Renode entrega cada byte al "
     "escribir TDR, sin el tiempo de línea de 115200 baudios (en la placa la respuesta a "
     "`status` ocupa la línea según su número de bytes; se calcula aparte)"),
    ("14.4", "Cambio de frecuencia en PB5",
     "periodo de 1 ms antes y de 500 µs después (Renode: 999,97 y 499,97 µs); `refresh()` "
     "pone CNT a 0, así que hay a lo sumo 1 periodo irregular en la transición; latencia "
     "inyección → primer periodo de 500 µs < 1 ms"),
    ("14.5", "El fade sigue avanzando",
     "pasos de duty cada 20 ms ± 1 ms en los 100 ms previos y durante los eventos, al menos "
     "uno entre la ráfaga y la confirmación de la pulsación; el cambio de frecuencia conserva "
     "el duty (no agrega un paso)"),
    ("14.6", "La pulsación detiene el fade",
     "confirmación entre 19 y 20 ms después del último flanco de B1 (`millis()` avanza de a "
     "1 ms) → LEVEL 0 % → CCR2 = 0; el primer periodo sin pulso empieza entre 19,0 y 20,6 ms "
     "después de `conc_boton_estable` (+ hasta un periodo de 0,5 ms); luego 0 flancos y "
     "nivel 0"),
    ("14.7", "Una sola pulsación y estado final",
     "`button`: `Raw edges: 10, valid presses: 1, bounces rejected: 4` (7 flancos al pulsar "
     "con 3 rebotes, 3 al soltar con 1); `status`: `Mode: level (button), curve: gamma 2.2, "
     "brightness: 0 %`, `Button: RELEASED, presses: 1`, `Duty cycle: 0.0 % (PSC=0 ARR=15999 "
     "CCR=0)`, `PWM frequency: 2000.000 Hz (requested 2000 Hz)`"),
]


# Criterio del veredicto para 14.3 y 14.4 despues de la primera corrida. Motivo, observado
# en esa corrida: Renode entrega los bytes recibidos uno cada ~180 us (marcas de tiempo del
# eco), asi que la rafaga de 26 B tarda ~4,7 ms en llegar; y tras refresh() el modelo de TIM3
# completa un periodo con el ARR anterior sin pulso (igual que en el caso 5 de la corrida
# base: 2 ms). Ninguno de los dos depende del firmware; se mide desde el terminador.
CRITERIO_REVISADO = {
    "14.3": "respuesta < 1 ms después del terminador de cada línea (eco del `\\r`); el ritmo "
            "de llegada de los bytes lo pone el emulador",
    "14.4": "a lo sumo 1 periodo irregular y primer periodo de 500 µs antes de 1 periodo "
            "anterior (1 ms) + 0,1 ms desde el terminador de `set frequency 2000`",
}


def leer_uart_tx(carpeta):
    """[(t, byte)] que el firmware transmitio por LPUART1 (filas uart_tx de eventos.csv)."""
    tx = []
    with open(carpeta / "eventos.csv", encoding="utf-8") as f:
        for fila in csv.DictReader(f):
            if fila["tipo"] == "uart_tx":
                tx.append((float(fila["t_s"]), int(fila["valor"])))
    return tx


def periodos(flancos, t0, t1):
    """[(inicio, duracion, alto)] entre subidas consecutivas de PB5 dentro de [t0, t1)."""
    out, subida, bajada = [], None, None
    for t, v in flancos:
        if not t0 <= t < t1:
            continue
        if v == 1:
            if subida is not None:
                out.append((subida, t - subida, None if bajada is None else bajada - subida))
            subida, bajada = t, None
        elif subida is not None:
            bajada = t
    return out


def clase(duracion):
    """"1 kHz" / "2 kHz" si el periodo coincide (±0,1 %); None si es irregular."""
    for nombre, nominal in PERIODOS.items():
        if dentro(duracion, nominal, TOL_PERIODO * nominal):
            return nombre
    return None


def niveles_del_fade(per):
    """[[inicio, duty %, periodos]] de cada nivel del fade (periodos regulares seguidos con
    el mismo duty; se descartan los de menos de 3 periodos: transiciones)."""
    grupos = []
    for inicio, duracion, alto in per:
        if clase(duracion) is None or alto is None:
            continue
        duty = 100 * alto / duracion
        if grupos and abs(duty - grupos[-1][1]) <= DUTY_IGUAL_PP:
            grupos[-1][2] += 1
        else:
            grupos.append([inicio, duty, 1])
    niveles = []
    for g in (g for g in grupos if g[2] >= 3):
        if niveles and abs(g[1] - niveles[-1][1]) <= DUTY_IGUAL_PP:
            niveles[-1][2] += g[2]
        else:
            niveles.append(list(g))
    return niveles


def ms(segundos):
    return f"{segundos * 1e3:.3f} ms"


def evaluar_concurrencia(carpeta):
    """Caso 14 y sus comprobaciones 14.1 a 14.7 (una por fila de ESPERADO_CONC)."""
    marcas, flancos = cs.leer_eventos(carpeta)
    tx = leer_uart_tx(carpeta)
    bloques = leer_uart(carpeta)
    t_marca = {nombre: t for t, nombre in marcas}
    sub = {i: Caso(i, que, esperado) for i, que, esperado in ESPERADO_CONC}
    for i, criterio in CRITERIO_REVISADO.items():
        sub[i].revisado = criterio
    medidas = {}

    faltan = [m for m in ("conc_fade", "conc_eventos", "conc_comandos", "conc_boton_estable",
                          "conc_fin") if m not in t_marca]
    if faltan:
        for c in sub.values():
            c.fallas.append(f"faltan las marcas {faltan} en eventos.csv")
        return sub, medidas
    t0, t_cmd = t_marca["conc_eventos"], t_marca["conc_comandos"]
    t_estable, t_fin = t_marca["conc_boton_estable"], t_marca["conc_fin"]

    # 14.1 orden y caracteres
    c = sub["14.1"]
    comandos = [cmd for cmd, _ in bloques if cmd]
    c.exigir(comandos == CONC_COMANDOS, f"comandos en uart.txt {comandos!r}, se esperaba "
             f"{CONC_COMANDOS!r}")
    exigir_respuesta(c, bloques, "fade gamma", CONC_RESP_FADE, exacta=True)
    exigir_respuesta(c, bloques, "set frequency 2000", CONC_RESP_FRECUENCIA, exacta=True)
    if not c.fallas:
        c.observado.append("`set frequency 2000` y `status` con eco completo y en orden; "
                           "respuesta exacta")

    # 14.2 status durante el antirrebote
    c = sub["14.2"]
    st = exigir_respuesta(c, bloques, "status", "PWM frequency: 2000.000 Hz (requested 2000 Hz)")
    exigir_respuesta(c, bloques, "status", "Button: DEBOUNCE_PRESS, presses: 0")
    if st is not None:
        modo = next((l for l in st if l.startswith("Mode: ")), "")
        c.exigir(modo.startswith("Mode: fade, curve: gamma 2.2, brightness: "),
                 f"`status` (vez 1): `{modo}`, se esperaba `Mode: fade, ...`")
        boton = next((l for l in st if l.startswith("Button: ")), "")
        duty = next((l for l in st if l.startswith("Duty cycle: ")), "")
        c.observado.append(f"`{modo}`; `{boton}`; `{duty}`")

    # 14.3 tiempos de la respuesta por la UART
    c = sub["14.3"]
    tras = [(t, b) for t, b in tx if t >= t_cmd]
    texto = "".join(chr(b) for _, b in tras)
    i_eco1 = texto.find("set frequency 2000\r")
    i_cr1 = i_eco1 + len("set frequency 2000") if i_eco1 >= 0 else -1
    i_ok = texto.find("OK, applied PWM frequency: 2000", max(i_cr1, 0))
    i_eco2 = texto.find("status\r", max(i_ok, 0))
    i_cr2 = i_eco2 + len("status") if i_eco2 >= 0 else -1
    i_sys = texto.find("System clock: ", max(i_cr2, 0))
    i_boton = texto.find("Button: ", max(i_sys, 0))
    i_prompt = texto.find("> ", max(i_boton, 0))
    if c.exigir(min(i_eco1, i_ok, i_eco2, i_sys, i_boton, i_prompt) >= 0,
                "no se encontraron en los bytes uart_tx el eco de los dos comandos, sus "
                "respuestas y el prompt final (¿se conectó sonda_uart?)"):
        def desde(i):
            return tras[i][0] - t_cmd
        medidas["byte_rx"] = (tras[i_cr1][0] - tras[i_eco1][0]) / (i_cr1 - i_eco1)
        medidas["terminador1"], medidas["terminador2"] = desde(i_cr1), desde(i_cr2)
        medidas["respuesta"], medidas["respuesta2"] = desde(i_ok), desde(i_sys)
        medidas["fin_status"] = desde(i_prompt)
        medidas["bytes_tx"] = i_prompt + 2
        c.original_cumplido = (medidas["respuesta"] < LATENCIA_MAX_S
                               and medidas["fin_status"] < LATENCIA_MAX_S)
        r1 = medidas["respuesta"] - medidas["terminador1"]
        r2 = medidas["respuesta2"] - medidas["terminador2"]
        c.exigir(r1 < LATENCIA_MAX_S, f"`OK, applied` a {ms(r1)} del terminador, se esperaba < 1 ms")
        c.exigir(r2 < LATENCIA_MAX_S, f"`status` responde a {ms(r2)} del terminador, "
                 "se esperaba < 1 ms")
        c.observado.append(
            f"un byte recibido cada {medidas['byte_rx'] * 1e6:.1f} µs (eco); terminadores a "
            f"{ms(medidas['terminador1'])} y {ms(medidas['terminador2'])} de la inyección; "
            f"respuesta {r1 * 1e6:.0f} µs y {r2 * 1e6:.0f} µs después de cada terminador; "
            f"prompt final a {ms(medidas['fin_status'])} ({medidas['bytes_tx']} B transmitidos)")
        if not c.original_cumplido:
            c.observado.append(f"esperado antes de correr NO cumplido: `OK, applied` a "
                               f"{ms(medidas['respuesta'])} y prompt final a "
                               f"{ms(medidas['fin_status'])} de la inyección (> 1 ms)")

    # 14.4 cambio de frecuencia en PB5
    c = sub["14.4"]
    per = periodos(flancos, t_cmd - 0.010, t_fin)
    j = next((i for i in range(len(per) - MIN_CICLOS + 1)
              if per[i][0] >= t_cmd
              and all(clase(per[k][1]) == "2 kHz" for k in range(i, i + MIN_CICLOS))), None)
    if c.exigir(j is not None, f"no hay {MIN_CICLOS} periodos seguidos de 500 µs tras la ráfaga"):
        k = max((i for i in range(j) if clase(per[i][1]) == "1 kHz"), default=None)
        if c.exigir(k is not None, "no hay periodos de 1 ms antes de la ráfaga"):
            irregulares = per[k + 1:j]
            antes = [p[1] for p in per[max(0, k - MIN_CICLOS + 1):k + 1]]
            despues = [p[1] for p in per[j:j + MIN_CICLOS]]
            medidas["periodo_antes"] = sum(antes) / len(antes)
            medidas["periodo_despues"] = sum(despues) / len(despues)
            medidas["latencia_pwm"] = per[j][0] - t_cmd
            medidas["irregulares"] = [p[1] for p in irregulares]
            c.original_cumplido = medidas["latencia_pwm"] < LATENCIA_MAX_S
            c.exigir(len(irregulares) <= 1 and all(clase(d) is None for d in medidas["irregulares"]),
                     f"{len(irregulares)} periodos entre el último de 1 ms y el primero de 500 µs, "
                     "se esperaba a lo sumo 1 irregular")
            if c.exigir("terminador1" in medidas, "sin el terminador de 14.3 no se puede medir"):
                medidas["latencia_pwm_terminador"] = medidas["latencia_pwm"] - medidas["terminador1"]
                c.exigir(medidas["latencia_pwm_terminador"] <= PERIODOS["1 kHz"] + 0.0001,
                         f"primer periodo de 500 µs a {ms(medidas['latencia_pwm_terminador'])} del "
                         "terminador, se esperaba ≤ 1,1 ms")
                c.observado.append(
                    f"{cs.fmt_t(medidas['periodo_antes'])} → {cs.fmt_t(medidas['periodo_despues'])}; "
                    f"{len(irregulares)} periodo irregular"
                    + (f" de {cs.fmt_t(irregulares[0][1])}" if irregulares else "")
                    + f"; primer periodo de 500 µs a {ms(medidas['latencia_pwm_terminador'])} "
                    "del terminador")
            if not c.original_cumplido:
                c.observado.append(f"esperado antes de correr NO cumplido: primer periodo de "
                                   f"500 µs a {ms(medidas['latencia_pwm'])} de la inyección (> 1 ms)")

    # 14.6 paro del fade (antes que 14.5: fija el final de la ventana del fade)
    c = sub["14.6"]
    subidas = [t for t, v in flancos if v == 1 and t >= t_cmd]
    t_paro = None
    if c.exigir(subidas, "no hay flancos de subida en PB5 tras la ráfaga"):
        t_ult = subidas[-1]
        periodo = medidas.get("periodo_despues", PERIODOS["2 kHz"])
        t_paro = t_ult + periodo
        medidas["paro"] = t_paro - t_estable
        tras_paro = [(t, v) for t, v in flancos if t > t_ult]
        nivel_final = ([v for t, v in flancos if t <= t_fin] or [0])[-1]
        c.exigir(PARO_MIN_S <= medidas["paro"] <= PARO_MAX_S,
                 f"primer periodo sin pulso a {ms(medidas['paro'])} del último flanco de B1, "
                 f"se esperaba entre {ms(PARO_MIN_S)} y {ms(PARO_MAX_S)}")
        c.exigir(len(tras_paro) <= 1 and nivel_final == 0,
                 f"{len(tras_paro)} flancos después del último pulso y nivel final {nivel_final}, "
                 "se esperaba solo la bajada de ese pulso y nivel 0")
        c.observado.append(f"último pulso a {ms(t_ult - t_estable)} y primer periodo sin pulso a "
                           f"{ms(medidas['paro'])} del último flanco de B1; después "
                           f"{max(0, len(tras_paro) - 1)} flancos durante "
                           f"{ms(t_fin - t_paro)}, nivel {nivel_final}")

    # 14.5 el fade avanza durante los eventos
    c = sub["14.5"]
    fin_ventana = t_paro if t_paro is not None else t_fin
    niveles = niveles_del_fade(periodos(flancos, t_cmd - VENTANA_FADE_S, fin_ventana))
    pasos = [n[0] for n in niveles[1:]]
    intervalos = [b - a for a, b in zip(pasos, pasos[1:])]
    medidas["pasos"], medidas["intervalos"] = pasos, intervalos
    medidas["niveles"] = [round(n[1], 2) for n in niveles]
    fuera = [i for i in intervalos if not dentro(i, FADE_PASO_S, TOL_PASO_S)]
    durante = [p for p in pasos if t_cmd <= p < fin_ventana]
    if c.exigir(len(intervalos) >= 4, f"{len(pasos)} pasos del fade medidos, se esperaban ≥ 5"):
        c.exigir(not fuera, f"intervalos fuera de 20 ± 1 ms: {[ms(i) for i in fuera]}")
        c.exigir(durante, "ningún paso del fade entre la ráfaga y la confirmación")
        c.observado.append(
            f"{len(pasos)} pasos, intervalos de {ms(min(intervalos))} a {ms(max(intervalos))}; "
            f"{len(durante)} entre la ráfaga y el paro (a "
            + ", ".join(ms(p - t_cmd) for p in durante) + " de la ráfaga); duty "
            + " → ".join(f"{d:.2f}" for d in medidas["niveles"]) + " %")

    # 14.7 contadores y estado final
    c = sub["14.7"]
    exigir_respuesta(c, bloques, "button", "Raw edges: 10, valid presses: 1, bounces rejected: 4")
    for linea in ("Mode: level (button), curve: gamma 2.2, brightness: 0 %",
                  "Button: RELEASED, presses: 1", "Duty cycle: 0.0 % (PSC=0 ARR=15999 CCR=0)",
                  "PWM frequency: 2000.000 Hz (requested 2000 Hz)"):
        exigir_respuesta(c, bloques, "status", linea, vez=2)
    cont = respuesta(bloques, "button") or []
    c.observado.append("; ".join(f"`{l}`" for l in cont if l.startswith("Raw edges"))
                       or "sin respuesta a `button`")
    return sub, medidas


def caso_concurrencia(sub):
    c = Caso("14", "`fade gamma` en curso + B1 con 3 rebotes + `set frequency 2000` y `status` "
             "en la misma ráfaga", "comprobaciones 14.1 a 14.7 (sección del caso 14)")
    for s in sub.values():
        c.fallas += [f"{s.caso}: {f}" for f in s.fallas]
    pasan = sum(1 for s in sub.values() if s.estado == PASA)
    c.observado.append(f"{pasan} de {len(sub)} comprobaciones pasan")
    return c


# ---------------------------------------------------------------- salida

def celda(texto):
    return str(texto).replace("|", "\\|")


def lineas_concurrencia(sub, medidas):
    lineas = [
        "",
        "## Caso 14: eventos cercanos en el tiempo (`concurrencia/`)",
        "",
        "`concurrencia.resc`: `fade gamma` en curso; en t0 B1 se pulsa y rebota 3 veces "
        "(flancos en t0, +2, +3, +4, +5, +6 y +7 ms); en t0 + 1 ms llegan `set frequency 2000` "
        "y `status` en la misma ráfaga; B1 queda pulsado 150 ms y se suelta con 1 rebote. Lo "
        "esperado se escribió a partir del código antes de ejecutar el escenario.",
        "",
        "| # | Qué | Esperado | Observado | Estado |",
        "|---|---|---|---|---|",
    ]
    for s in sub.values():
        estado = s.estado
        if s.original_cumplido is False and estado == PASA:
            estado = "PASA (criterio revisado)"
        lineas.append(f"| {s.caso} | {celda(s.accion)} | {celda(s.esperado)} | "
                      f"{celda(s.detalle)} | {estado} |")
    revisados = [s for s in sub.values() if s.revisado]
    if revisados:
        lineas += ["", "Criterio del veredicto revisado después de la primera corrida (lo "
                   "esperado de la tabla se sigue midiendo e informando): en esa corrida Renode "
                   "entregó los bytes recibidos uno cada ~180 µs y, tras `refresh()`, su TIM3 "
                   "completó un periodo con el ARR anterior sin pulso (también en el caso 5 de la "
                   "corrida base). Ninguno de los dos depende del firmware.", ""]
        lineas += [f"- **{s.caso}:** {celda(s.revisado)}" for s in revisados]
    if medidas.get("intervalos"):
        lineas += ["", "Intervalos entre pasos del fade: "
                   + ", ".join(f"{i * 1e3:.3f}" for i in medidas["intervalos"]) + " ms."]
    return lineas


def escribir_veredicto(carpeta, casos, medidas, global_, conc=None):
    n = {e: sum(1 for c in casos if c.estado == e) for e in (PASA, FALLA, NO_VERIFICABLE)}
    lineas = [
        "# Veredicto de la simulación en Renode",
        "",
        "Generado por `sim/verificar_simulacion.py` a partir de `eventos.csv` (flancos de PB5,",
        "medidos con las funciones de `correr_simulacion.py`) y `uart.txt` (terminal). Es una",
        "simulación del firmware compilado, no una medición sobre la placa.",
        "",
        f"**Resultado: {global_}** — {n[PASA] + n[FALLA]} casos verificables: {n[PASA]} pasan, "
        f"{n[FALLA]} fallan; {n[NO_VERIFICABLE]} no verificables en el emulador.",
        "",
        "## Tolerancias",
        "",
        "| Magnitud | Tolerancia | Motivo |",
        "|---|---|---|",
    ]
    lineas += [f"| {a} | {b} | {celda(m)} |" for a, b, m in TOLERANCIAS]
    lineas += [
        "",
        "## Casos (sección 10 del README)",
        "",
        "| Caso | Acción | Esperado | Estado | Detalle |",
        "|---|---|---|---|---|",
    ]
    lineas += [f"| {c.caso} | {celda(c.accion)} | {celda(c.esperado)} | {c.estado} | "
               f"{celda(c.detalle)} |" for c in casos]
    lineas += [
        "",
        "## Mediciones del PWM en PB5",
        "",
        "| Marca | Ciclos | Periodo (esperado) | Alto (esperado) | Duty (esperado) | Estado |",
        "|---|---|---|---|---|---|",
    ]
    lineas += [f"| `{f['marca']}` | {f['ciclos']} | {f['periodo']} ({f['periodo_e']}) | "
               f"{f['alto']} ({f['alto_e']}) | {f['duty']} ({f['duty_e']}) | {f['estado']} |"
               for f in medidas]
    if conc is not None:
        lineas += lineas_concurrencia(*conc)
    (carpeta / "veredicto.md").write_text("\n".join(lineas) + "\n", encoding="utf-8")


def imprimir_tabla(casos):
    ancho_caso = max(len("Caso"), *(len(c.caso) for c in casos))
    ancho_estado = max(len("Estado"), *(len(c.estado) for c in casos))
    print(f"{'Caso':<{ancho_caso}}  {'Estado':<{ancho_estado}}  Detalle")
    print(f"{'-' * ancho_caso}  {'-' * ancho_estado}  {'-' * 7}")
    for c in casos:
        print(f"{c.caso:<{ancho_caso}}  {c.estado:<{ancho_estado}}  {c.detalle}")


def verificar(carpeta=cs.RES, escenario="todos"):
    """Evalua los casos, imprime la tabla, escribe veredicto.md y devuelve el codigo de salida."""
    carpeta = Path(carpeta)
    base = escenario in ("todos", "base")
    concurrencia = escenario in ("todos", "concurrencia")
    requeridas = ([carpeta] if base else []) + ([carpeta / CONC_DIR] if concurrencia else [])
    for dir_ in requeridas:
        faltan = [n for n in ("eventos.csv", "uart.txt") if not (dir_ / n).exists()]
        if faltan:
            print(f"FALLA: faltan {', '.join(faltan)} en {dir_}", file=sys.stderr)
            return 1
    casos, medidas = evaluar(carpeta) if base else ([], [])
    conc = None
    if concurrencia:
        conc = evaluar_concurrencia(carpeta / CONC_DIR)
        casos.append(caso_concurrencia(conc[0]))
    fallan = [c for c in casos if c.estado == FALLA]
    global_ = FALLA if fallan else PASA
    escribir_veredicto(carpeta, casos, medidas, global_, conc)
    imprimir_tabla(casos)
    if conc is not None:
        print()
        imprimir_tabla(list(conc[0].values()))
    verificables = [c for c in casos if c.estado != NO_VERIFICABLE]
    print(f"\nVeredicto: {global_} ({len(verificables) - len(fallan)}/{len(verificables)} casos "
          f"verificables pasan; {len(casos) - len(verificables)} no verificables en el emulador) "
          f"-> {carpeta / 'veredicto.md'}")
    return 1 if fallan else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--resultados", type=Path, default=cs.RES,
                        help="carpeta con eventos.csv y uart.txt (por defecto sim/resultados)")
    parser.add_argument("--escenario", choices=["todos", "base", "concurrencia"],
                        default="todos", help="casos a verificar (por defecto todos)")
    args = parser.parse_args()
    sys.exit(verificar(args.resultados, args.escenario))


if __name__ == "__main__":
    main()
