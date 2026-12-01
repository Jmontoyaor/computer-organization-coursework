"""Veredicto automatico de la simulacion en Renode (casos de la seccion 10 del README).

Uso:
    python3 verificar_simulacion.py                    # revisa resultados/
    python3 verificar_simulacion.py --resultados DIR   # otra carpeta con eventos.csv y uart.txt

correr_simulacion.py solo registra; este script decide. Mide los flancos de PB5 de
eventos.csv con las mismas funciones de correr_simulacion.py (leer_eventos y medir),
lee la terminal de uart.txt (CRLF normalizado a LF) y compara cada caso con lo
esperado usando las tolerancias de abajo. Imprime la tabla, escribe veredicto.md en
la carpeta de resultados y termina con codigo 0 solo si pasan todos los casos
verificables (1 si alguno falla). Los casos 11 (MCO), 12 (radio) y 13 (adc) dependen
de hardware que Renode no modela y se informan como NO VERIFICABLE EN EMULADOR.

Solo usa la biblioteca estandar de Python 3.
"""
import argparse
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


# ---------------------------------------------------------------- salida

def celda(texto):
    return str(texto).replace("|", "\\|")


def escribir_veredicto(carpeta, casos, medidas, global_):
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
    (carpeta / "veredicto.md").write_text("\n".join(lineas) + "\n", encoding="utf-8")


def imprimir_tabla(casos):
    ancho_caso = max(len("Caso"), *(len(c.caso) for c in casos))
    ancho_estado = max(len("Estado"), *(len(c.estado) for c in casos))
    print(f"{'Caso':<{ancho_caso}}  {'Estado':<{ancho_estado}}  Detalle")
    print(f"{'-' * ancho_caso}  {'-' * ancho_estado}  {'-' * 7}")
    for c in casos:
        print(f"{c.caso:<{ancho_caso}}  {c.estado:<{ancho_estado}}  {c.detalle}")


def verificar(carpeta=cs.RES):
    """Evalua los casos, imprime la tabla, escribe veredicto.md y devuelve el codigo de salida."""
    carpeta = Path(carpeta)
    faltan = [n for n in ("eventos.csv", "uart.txt") if not (carpeta / n).exists()]
    if faltan:
        print(f"FALLA: faltan {', '.join(faltan)} en {carpeta}", file=sys.stderr)
        return 1
    casos, medidas = evaluar(carpeta)
    fallan = [c for c in casos if c.estado == FALLA]
    global_ = FALLA if fallan else PASA
    escribir_veredicto(carpeta, casos, medidas, global_)
    imprimir_tabla(casos)
    verificables = [c for c in casos if c.estado != NO_VERIFICABLE]
    print(f"\nVeredicto: {global_} ({len(verificables) - len(fallan)}/{len(verificables)} casos "
          f"verificables pasan; {len(casos) - len(verificables)} no verificables en el emulador) "
          f"-> {carpeta / 'veredicto.md'}")
    return 1 if fallan else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--resultados", type=Path, default=cs.RES,
                        help="carpeta con eventos.csv y uart.txt (por defecto sim/resultados)")
    args = parser.parse_args()
    sys.exit(verificar(args.resultados))


if __name__ == "__main__":
    main()
