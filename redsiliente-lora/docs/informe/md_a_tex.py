"""Convierte docs/informe_verificacion.md en el cuerpo LaTeX del informe PDF.

Uso (desde redsiliente-lora/docs/informe/):
    python3 md_a_tex.py && tectonic informe_verificacion.tex

Solo entiende el subconjunto de Markdown que usa el informe: titulos #/##/###, parrafos,
listas con "-" y "1.", tablas, bloques ``` y en linea `codigo`, **negrita**, *cursiva*,
enlaces [texto](url) y citas ">". Todo lo anterior al primer "## " se omite: la portada y la
introduccion las escribe informe_verificacion.tex. "Tabla: ..." antes de una tabla es su
titulo. Genera cuerpo.tex.
"""
import re
from pathlib import Path

AQUI = Path(__file__).resolve().parent
MD = AQUI.parent / "informe_verificacion.md"
SALIDA = AQUI / "cuerpo.tex"
# Figuras TikZ que se insertan al comienzo de una seccion (titulo sin numero -> archivo)
FIGURAS = {"Conexiones y tipo de conexiones": "figura_conexiones",
           "Concurrencia: superloop cooperativo": "figura_superloop",
           "Tipos de test de firmware": "figura_tests"}

ESPECIALES = {"\\": r"\textbackslash{}", "&": r"\&", "%": r"\%", "$": r"\$", "#": r"\#",
              "_": r"\_", "{": r"\{", "}": r"\}", "~": r"\textasciitilde{}",
              "^": r"\textasciicircum{}", "|": r"\textbar{}", "<": r"\textless{}",
              ">": r"\textgreater{}", "≈": r"$\approx$", "→": r"$\rightarrow$",
              "↔": r"$\leftrightarrow$", "←": r"$\leftarrow$", "±": r"$\pm$", "×": r"$\times$",
              "≥": r"$\geq$", "≤": r"$\leq$", "µ": r"\textmu{}", "²": r"\textsuperscript{2}",
              "³": r"\textsuperscript{3}", "¹": r"\textsuperscript{1}", "−": r"$-$",
              "…": r"\dots{}", "·": r"$\cdot$", "—": "---", "–": "--", "✅": "", "⚠️": ""}


def esc(texto: str) -> str:
    return "".join(ESPECIALES.get(c, c) for c in texto)


def codigo(texto: str) -> str:
    # \texttt con cortes permitidos despues de | y /
    t = esc(texto).replace(r"\textbar{}", r"\textbar\allowbreak{}").replace("/", "/\\allowbreak{}").replace("\\_", "\\_\\allowbreak{}").replace(".", ".\\allowbreak{}")
    return r"\texttt{" + t + "}"


def enlinea(texto: str) -> str:
    partes = re.split(r"(`[^`]+`)", texto)
    salida = []
    for p in partes:
        if p.startswith("`") and p.endswith("`") and len(p) > 1:
            salida.append(codigo(p[1:-1]))
            continue
        p = re.sub(r"\[([^\]]+)\]\(([^)]+)\)", lambda m: "\x00L" + m.group(1) + "\x00M" + m.group(2) + "\x00N", p)
        p = esc(p)
        p = re.sub(r"\x00L(.*?)\x00M(.*?)\x00N",
                   lambda m: m.group(1) + (r"\footnote{\url{" + m.group(2).replace("\\_", "_") + "}}"
                                           if m.group(2).startswith("http") else ""), p)
        p = re.sub(r"\*\*(.+?)\*\*", r"\\textbf{\1}", p)
        p = re.sub(r"(?<![\w*])\*(?!\s)(.+?)(?<!\s)\*(?![\w*])", r"\\emph{\1}", p)
        salida.append(p)
    return "".join(salida)


def celdas(linea: str):
    linea = linea.strip().strip("|")
    # separa por | que no este dentro de `...`
    partes, actual, en_codigo = [], "", False
    for c in linea:
        if c == "`":
            en_codigo = not en_codigo
        if c == "|" and not en_codigo:
            partes.append(actual.strip())
            actual = ""
        else:
            actual += c
    partes.append(actual.strip())
    return partes


def tabla(filas, titulo=None):
    cab, cuerpo = celdas(filas[0]), [celdas(f) for f in filas[2:]]
    n = len(cab)
    fuente = r"\scriptsize" if n >= 6 else r"\footnotesize"
    if n >= 8:
        especif = "@{}" + "P{0.9cm}" + "L" * (n - 1) + "@{}"
    else:
        especif = "@{}" + "L" * n + "@{}"
    out = [r"{" + fuente + (r"\setlength{\tabcolsep}{2.2pt}" if n >= 8 else r"\setlength{\tabcolsep}{3.5pt}"),
           r"\begin{xltabular}{\textwidth}{" + especif + "}", r"\toprule",
           " & ".join(r"\textbf{" + enlinea(c) + "}" for c in cab) + r" \\", r"\midrule\endhead"]
    if titulo:
        encabezado = out[2:5]  # toprule, fila de titulos, midrule\endhead
        out[4] = r"\midrule\endfirsthead"
        out[2:2] = [r"\caption{" + enlinea(titulo) + r"}\\"]
        out += [r"\caption[]{" + enlinea(titulo.rstrip(".")) + r" (continuación).}\\"] + encabezado
    for fila in cuerpo:
        fila = (fila + [""] * n)[:n]
        txt = " & ".join(enlinea(c) for c in fila)
        txt = txt.replace(r"\textbf{PASA}", r"\pasa{}").replace(r"PASA (histórico)", r"\pasa{} (histórico)")
        txt = txt.replace("NO VERIFICABLE EN EMULADOR", r"\nov{}").replace("PENDIENTE (hardware)", r"\pend{} (hardware)")
        txt = re.sub(r"(^| & )PASA( & |$)", r"\1\\pasa{}\2", txt)
        out.append(txt + r" \\")
    out += [r"\bottomrule", r"\end{xltabular}}", ""]
    return "\n".join(out)


def convertir(md: str) -> str:
    lineas = md.splitlines()
    i, out, titulo_tabla = 0, [], None
    # la portada y la introduccion las escribe informe_verificacion.tex
    while i < len(lineas) and not lineas[i].startswith("## "):
        i += 1
    while i < len(lineas):
        l = lineas[i]
        if l.startswith("```"):
            bloque = []
            i += 1
            while not lineas[i].startswith("```"):
                bloque.append(lineas[i])
                i += 1
            out += [r"\begin{lstlisting}"] + [b.replace("≈", "~") for b in bloque] + [r"\end{lstlisting}"]
            i += 1
            continue
        if l.startswith("|"):
            filas = []
            while i < len(lineas) and lineas[i].startswith("|"):
                filas.append(lineas[i])
                i += 1
            out.append(tabla(filas, titulo_tabla))
            titulo_tabla = None
            continue
        if l.startswith("Tabla: "):
            titulo_tabla = l[len("Tabla: "):].strip()
            i += 1
            continue
        if l.startswith("## ") and not re.match(r"^## \d", l):
            out.append(r"\unsec{" + enlinea(l[3:]) + "}")
            i += 1
            continue
        m = re.match(r"^(#{2,3}) (.*)", l)
        if m:
            titulo = re.sub(r"^[\d.]+\s+", "", m.group(2))
            out.append((r"\section{" if m.group(1) == "##" else r"\subsection{") + enlinea(titulo) + "}")
            if titulo in FIGURAS:
                out.append(r"\input{" + FIGURAS[titulo] + "}")
            i += 1
            continue
        if l.startswith("> "):
            texto = []
            while i < len(lineas) and lineas[i].startswith(">"):
                texto.append(lineas[i].lstrip("> "))
                i += 1
            out.append(r"\begin{center}\fcolorbox{borde}{azulclaro}{\parbox{0.92\textwidth}{\small "
                       + enlinea(" ".join(texto)) + "}}\\end{center}")
            continue
        m = re.match(r"^(\s*)(-|\d+\.) (.*)", l)
        if m:
            entorno = "itemize" if m.group(2) == "-" else "enumerate"
            out.append(r"\begin{" + entorno + "}")
            while i < len(lineas) and re.match(r"^(\s*)(-|\d+\.) ", lineas[i]):
                item = re.sub(r"^(\s*)(-|\d+\.) ", "", lineas[i])
                i += 1
                while i < len(lineas) and lineas[i].startswith("  ") and not lineas[i].strip().startswith("```"):
                    item += " " + lineas[i].strip()
                    i += 1
                bloque = []
                if i < len(lineas) and lineas[i].strip().startswith("```"):
                    i += 1
                    while not lineas[i].strip().startswith("```"):
                        bloque.append(lineas[i].strip())
                        i += 1
                    i += 1
                despues = ""
                while i < len(lineas) and lineas[i].startswith("  "):
                    despues += " " + lineas[i].strip()
                    i += 1
                out.append(r"\item " + enlinea(item))
                if bloque:
                    out += [r"\begin{lstlisting}"] + [b.replace("≈", "~") for b in bloque] + [r"\end{lstlisting}"]
                if despues:
                    out.append(enlinea(despues.strip()))
            out.append(r"\end{" + entorno + "}")
            continue
        if not l.strip():
            out.append("")
            i += 1
            continue
        parrafo = []
        while i < len(lineas) and lineas[i].strip() and not re.match(r"^(#|\||```|> |\s*- |\s*\d+\. )", lineas[i]):
            parrafo.append(lineas[i].strip())
            i += 1
        out.append(enlinea(" ".join(parrafo)))
    return "\n".join(out) + "\n"


if __name__ == "__main__":
    SALIDA.write_text(convertir(MD.read_text(encoding="utf-8")), encoding="utf-8")
    print(f"escrito {SALIDA}")
