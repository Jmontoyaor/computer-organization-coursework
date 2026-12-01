"""Cuenta las lineas de codigo de los firmwares de Redsiliente.

Uso:
    python tools/metricas_firmware.py <carpeta_firmware> [<carpeta_firmware> ...]

Ejemplo (desde redsiliente-lora/):
    python tools/metricas_firmware.py firmware/gateway_cli_pwm protocolo \
        <ruta>/Redsiliente/firmware/node_reporter <ruta>/Redsiliente/firmware/gateway_receiver

Para cada carpeta recorre src/, include/ y tools/ (si existen) y cuenta, por archivo
.c/.cpp/.h, las lineas totales, en blanco, de comentario y de codigo. Una linea con
codigo y un comentario al final cuenta como codigo. No necesita dependencias.
"""
import sys
from pathlib import Path

EXTENSIONES = {".c", ".cpp", ".h", ".hpp"}
SUBCARPETAS = ("src", "include", "tools")


def contar(texto: str):
    total = blancas = comentario = 0
    en_bloque = False
    for linea in texto.splitlines():
        total += 1
        s = linea.strip()
        if not s:
            blancas += 1
            continue
        hay_codigo = False
        i = 0
        while i < len(s):
            if en_bloque:
                fin = s.find("*/", i)
                if fin < 0:
                    i = len(s)
                else:
                    en_bloque = False
                    i = fin + 2
            elif s.startswith("//", i):
                break
            elif s.startswith("/*", i):
                en_bloque = True
                i += 2
            else:
                if not s[i].isspace():
                    hay_codigo = True
                i += 1
        if not hay_codigo:
            comentario += 1
    return total, blancas, comentario, total - blancas - comentario


def medir(carpeta: Path):
    archivos = []
    for sub in SUBCARPETAS:
        base = carpeta / sub
        if base.is_dir():
            archivos += [p for p in sorted(base.rglob("*")) if p.suffix in EXTENSIONES]
    suma = [0, 0, 0, 0]
    lenguajes = {}
    for p in archivos:
        valores = contar(p.read_text(encoding="utf-8", errors="replace"))
        suma = [a + b for a, b in zip(suma, valores)]
        lenguajes[p.suffix] = lenguajes.get(p.suffix, 0) + valores[3]
    return len(archivos), suma, lenguajes


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    print("| Firmware | Archivos | Lineas totales | En blanco | Comentario | Codigo | Codigo por extension |")
    print("|---|---|---|---|---|---|---|")
    for arg in sys.argv[1:]:
        carpeta = Path(arg)
        n, (total, blancas, comentario, codigo), lenguajes = medir(carpeta)
        detalle = ", ".join(f"{ext} {v}" for ext, v in sorted(lenguajes.items()))
        print(f"| {carpeta.name} | {n} | {total} | {blancas} | {comentario} | {codigo} | {detalle} |")


if __name__ == "__main__":
    main()
