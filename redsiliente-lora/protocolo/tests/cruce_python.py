#!/usr/bin/env python3
"""Cruce de la libreria C contra Python (solo biblioteca estandar).

Genera miles de casos al azar (semilla fija), los manda a protocolo_cli y compara
con lo que calcula Python:
  - SHA-256 y HMAC-SHA256 contra hashlib / hmac;
  - la trama del nodo contra el formato de Python ("%.4f", "%.2f" de un float32...);
  - el ACK del gateway;
  - la clasificacion de lineas del puerto contra una referencia escrita aqui con
    los mismos pasos que backend/app/lora/revision.py (re, int(), float(), strip()).

Uso: python3 tests/cruce_python.py build/protocolo_cli
"""
import hashlib
import hmac
import random
import re
import struct
import subprocess
import sys

LLAVE = b"REDSILIENTE_KEY_2026"
SEMILLA = 2026


def hx(b: bytes) -> str:
    return b.hex() if b else "-"


def hmac8(llave: bytes, texto: bytes) -> str:
    return hmac.new(llave, texto, hashlib.sha256).hexdigest()[:8]


def a_float32(x: float) -> float:
    return struct.unpack("<f", struct.pack("<f", x))[0]


# ---- referencia del PC (mismos pasos que revision.revisar_linea) --------------------
TRAMA = re.compile(r"NODE-\d+(?:\|[^|\s]*){10}")
ROLES = {"NODE-01": "LIDER", "NODE-02": "BRIGADISTA"}


def clase_python(crudo: bytes, llave: bytes) -> str:
    s = crudo.decode("ascii", errors="ignore").strip()
    if not s:
        return "VACIA"
    if s.startswith("#"):
        return "DIAGNOSTICO"
    m = TRAMA.search(s)
    if not m or m.end() != len(s):
        return "NO_TRAMA"
    p = m.group(0).split("|")
    if p[0] not in ROLES:
        return "NODO_NO_REGISTRADO"
    try:
        seq = int(p[1])
        lat, lon = float(p[3]), float(p[4])
        int(p[6])
        qty = int(p[8])
        int(p[10])
        float(p[7])
        if p[2] == "H":
            codigo = "H"
        else:
            codigo = int(p[2])
            if not 0 <= codigo <= 9:
                raise ValueError
        if not 0 <= qty <= 99 or seq < 0:
            raise ValueError
    except ValueError:
        return "CAMPOS_ILEGIBLES"
    calc = hmac8(llave, "|".join(p[:9]).encode())
    if not hmac.compare_digest(calc, p[9].lower()):
        return "FIRMA_INVALIDA"
    if codigo == "H":
        return "LATIDO"
    if codigo == 0:
        return "TODO_BIEN"
    if ROLES[p[0]] == "LIDER" and codigo == 6:
        return "LIDER_DESAPARECIDOS"
    if not -90 <= lat <= 90 or not -180 <= lon <= 180:
        return "COORDENADA_INVALIDA"
    return "REPORTE"


# ---- generadores ------------------------------------------------------------------
FICHAS = ["", "abc", "+5", "-1", "-0", "0", "1_0", "1__0", "_1", "1_", "inf", "-inf",
          "Infinity", "+nan", "NaN", "1e3", "1E-2", "1e", "e5", "0x10", "H", "h", "10",
          "9", "99", "100", "07", "099", "5.07_14", ".", "-.5", "5.", "1._5", "+", "--1",
          "1.2.3", "\x00", "\x7f", "?", "12345678901234567890123", "-75.5246", "5.0714",
          "4_100", "\u0663", "1e999", "-91", "180.0", "180.0001", "3 ", "A"]
PREFIJOS = ["", "", "", "\x00\xff?", "basura ", "#", "  ", "\r", "NODE-9 ", "x|y|",
            "NODE-12|a|b ", "\x1c", "\u00e9"]
SUFIJOS = ["", "", "", "\r", "\r\n", " ", "|sobra", "\t", "|", "x"]


def cuerpo_al_azar(rng):
    dev = rng.choice(["NODE-01", "NODE-02", "NODE-01", "NODE-02", "NODE-03"])
    campos = [dev, str(rng.randint(0, 2**32 - 1)), rng.choice("0123456789HHH"),
              f"{rng.uniform(-10, 10):.4f}", f"{rng.uniform(-80, -70):.4f}",
              rng.choice("01"), str(rng.randint(3000, 4400)), f"{a_float32(rng.uniform(0, 1)):.2f}",
              str(rng.randint(0, 99))]
    return campos


def linea_al_azar(rng, llave):
    r = rng.random()
    if r < 0.05:
        return rng.choice([b"", b"   ", b"# [STATS] rx_ok=3", b"# [ACK] ACK|NODE-01|14|b8905636 enviado",
                           bytes(rng.randrange(256) for _ in range(rng.randint(1, 40)))])
    campos = cuerpo_al_azar(rng)
    firma = hmac8(llave, "|".join(campos).encode())
    rssi = str(rng.randint(-120, -20))
    todos = campos + [firma, rssi]
    if rng.random() < 0.6:  # cambiar un campo y, casi siempre, volver a firmar
        i = rng.randrange(11)
        todos[i] = rng.choice(FICHAS)
        if i < 9 and rng.random() < 0.8:
            todos[9] = hmac8(llave, "|".join(todos[:9]).encode("utf-8"))
    if rng.random() < 0.1:
        todos[9] = todos[9].upper()
    if rng.random() < 0.05:
        del todos[rng.randrange(11)]
    if rng.random() < 0.05:
        todos.insert(rng.randrange(11), rng.choice(FICHAS))
    texto = rng.choice(PREFIJOS) + "|".join(todos) + rng.choice(SUFIJOS)
    return texto.encode("utf-8")


def main():
    if len(sys.argv) != 2:
        sys.exit("uso: cruce_python.py <ruta de protocolo_cli>")
    rng = random.Random(SEMILLA)
    ordenes, esperados, categorias = [], [], []

    # 1) SHA-256: largos en la frontera del relleno y al azar
    largos = [0, 1, 55, 56, 63, 64, 65, 119, 120, 127, 128, 300]
    for i in range(600):
        n = largos[i] if i < len(largos) else rng.randint(0, 400)
        m = bytes(rng.randrange(256) for _ in range(n))
        ordenes.append(f"S {hx(m)}")
        esperados.append(hashlib.sha256(m).hexdigest())
        categorias.append("sha256")

    # 2) HMAC-SHA256 y HMAC8: llaves de 0 a 200 bytes (64 = bloque) y mensajes de 0 a 400
    largos_llave = [0, 1, 20, 63, 64, 65, 131, 200]
    for i in range(1500):
        lk = largos_llave[i % len(largos_llave)] if i < 96 else rng.randint(0, 200)
        lm = largos[i % len(largos)] if i < 96 else rng.randint(0, 400)
        k = bytes(rng.randrange(256) for _ in range(lk))
        m = bytes(rng.randrange(256) for _ in range(lm))
        mac = hmac.new(k, m, hashlib.sha256).hexdigest()
        ordenes.append(f"H {hx(k)} {hx(m)}")
        esperados.append(f"{mac} {mac[:8]}")
        categorias.append("hmac")

    # 3) trama del nodo
    especiales = [0.0, -0.0, 0.125, 0.375, -0.625, 1.00005, -0.00004, 12345.6789, 5.0714, -75.5246]
    for i in range(1200):
        nodo = rng.choice([1, 2, rng.randint(1, 99)])
        seq = rng.choice([0, 1, 2**32 - 1, rng.randint(0, 2**32 - 1)])
        ev = rng.choice("0123456789H")
        lat = especiales[i % len(especiales)] if i < 50 else rng.uniform(-90, 90)
        lon = rng.uniform(-180, 180)
        gps = rng.choice([0, 1])
        batt = rng.randint(-100, 5000)
        acc = a_float32(especiales[i % len(especiales)] if i < 50 else rng.uniform(-2, 2))
        qty = rng.randint(-20, 150)
        llave = rng.choice([LLAVE, b"otra-llave", b"k" * 70])
        cuerpo = (f"NODE-{nodo:02d}|{seq}|{ev}|{lat:.4f}|{lon:.4f}|{gps}|{batt}|{acc:.2f}|"
                  f"{min(max(qty, 0), 99)}")
        ordenes.append(f"T {hx(llave)} {nodo} {seq} {ev} {lat!r} {lon!r} {gps} {batt} {acc!r} {qty}")
        esperados.append(f"{cuerpo}|{hmac8(llave, cuerpo.encode())}")
        categorias.append("trama")

    # 4) ACK del gateway (el SEQ va tal como llego, con o sin ceros a la izquierda)
    for _ in range(300):
        dev = f"NODE-{rng.randint(1, 99):02d}"
        seq = rng.choice([str(rng.randint(0, 2**32 - 1)), "0" + str(rng.randint(0, 999))])
        cuerpo = f"ACK|{dev}|{seq}"
        ordenes.append(f"A {hx(LLAVE)} {dev} {seq}")
        esperados.append(f"{cuerpo}|{hmac8(LLAVE, cuerpo.encode())}")
        categorias.append("ack")

    # 5) clasificacion de lineas del puerto en el PC
    for _ in range(2500):
        crudo = linea_al_azar(rng, LLAVE)
        ordenes.append(f"C {hx(LLAVE)} {hx(crudo)}")
        esperados.append(clase_python(crudo, LLAVE))
        categorias.append("clasificacion")

    salida = subprocess.run([sys.argv[1]], input="\n".join(ordenes) + "\n",
                            capture_output=True, text=True, check=True).stdout.splitlines()
    if len(salida) != len(ordenes):
        print(f"cruce_python: se esperaban {len(ordenes)} respuestas y llegaron {len(salida)}")
        print(f"RESUMEN cruce_python 0 {len(ordenes)}")
        return 1

    resumen, malos = {}, []
    for orden, esperado, obtenido, cat in zip(ordenes, esperados, salida, categorias):
        ok_cat, total_cat = resumen.get(cat, (0, 0))
        bien = esperado == obtenido
        resumen[cat] = (ok_cat + bien, total_cat + 1)
        if not bien and len(malos) < 10:
            malos.append((cat, orden, esperado, obtenido))

    for cat, (ok_cat, total_cat) in resumen.items():
        print(f"  cruce {cat:<14} {ok_cat}/{total_cat} iguales a Python")
    clases = {}
    for e, cat in zip(esperados, categorias):
        if cat == "clasificacion":
            clases[e] = clases.get(e, 0) + 1
    print("  clases generadas: " + ", ".join(f"{k}={v}" for k, v in sorted(clases.items())))
    for cat, orden, esperado, obtenido in malos:
        print(f"DIFERENCIA [{cat}] {orden[:120]}\n    python: {esperado}\n    C:      {obtenido}")
    ok = sum(v[0] for v in resumen.values())
    mal = len(ordenes) - ok
    print(f"{'cruce_python':<14} {ok:4d} pasaron, {mal} fallaron")
    print(f"RESUMEN cruce_python {ok} {mal}")
    return 0 if mal == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
