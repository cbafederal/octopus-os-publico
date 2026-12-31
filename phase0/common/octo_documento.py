"""Lee el documento que eligió el dueño y devuelve el texto que sirve para su pregunta. Corre adentro de la jaula (octo-py): sin red y sin ver nada más.
Entrada: primer renglón, cuántas letras entran; el resto, la pregunta. Salida: primer renglón, qué es; el resto, el texto. Código 2: no se pudo leer, y por qué. Autor: Nicolás Bergese."""
import csv, io, os, re, sys, unicodedata
RUTA = os.environ.get("OCTO_ARCHIVO", ""); TOPE = 400000
class Mal(Exception): pass
def pdf():
    import pypdf
    try:
        r = pypdf.PdfReader(RUTA)
        if r.is_encrypted and not r.decrypt(""): raise Mal("El PDF tiene contraseña. Abrilo, guardá una copia sin contraseña y pasame esa.")
        n = len(r.pages); t, l = [], 0
        for i, p in enumerate(r.pages, 1):
            x = p.extract_text() or ""; t.append(f"[página {i}]\n{x}"); l += len(x.strip())
            if l > TOPE: break
    except Mal: raise
    except Exception:
        from pdfminer.high_level import extract_text
        x = extract_text(RUTA); t, l, n = [x], len(x.strip()), x.count("\f") or 1
    if l < 20: raise Mal(f"Es un PDF de {n} página{'s' * (n > 1)} hecho con fotos o escaneado: no tiene texto adentro, y todavía no sé leer letras de una imagen.")
    return f"PDF de {n} página{'s' * (n != 1)}", "\n".join(t)
def docx():
    import docx as D
    from docx.table import Table
    d = D.Document(RUTA); t = []
    for b in d.iter_inner_content():
        if isinstance(b, Table): t += [" | ".join(dict.fromkeys(c.text.strip() for c in f.cells)) for f in b.rows]
        elif b.text.strip(): t.append(b.text)
    return "documento de Word", "\n".join(t)
def num(v):
    if v is None: return ""
    if isinstance(v, float) and v.is_integer(): return str(int(v))
    return v.strftime("%d/%m/%Y") if hasattr(v, "strftime") and hasattr(v, "year") else str(v)
def xlsx():
    import openpyxl
    w = openpyxl.load_workbook(RUTA, read_only=True, data_only=True); t, l = [], 0
    for h in w.worksheets:
        t.append(f"[hoja {h.title}]"); cab = None
        for f in h.iter_rows(values_only=True):
            v = [num(x) for x in f]
            if not any(v): continue
            if cab is None and sum(bool(re.search(r"[^\W\d]", x)) for x in v) >= max(1, sum(map(bool, v)) - 1): cab = v; x = " | ".join(v)
            else: x = " | ".join(f"{c}: {y}" if cab and i < len(cab) and (c := cab[i]) else y for i, y in enumerate(v) if y)
            t.append(x); l += len(x)
            if l > TOPE: break
    return f"planilla de Excel con {len(w.sheetnames)} hoja{'s' * (len(w.sheetnames) != 1)}: " + ", ".join(w.sheetnames[:8]), "\n".join(t)
def dxf():
    import ezdxf
    from collections import Counter
    d = ezdxf.readfile(RUTA); m = d.modelspace(); c = Counter(e.dxftype() for e in m); capas = Counter(e.dxf.layer for e in m)
    U = {1: "pulgadas", 2: "pies", 4: "milímetros", 5: "centímetros", 6: "metros"}; t = [f"Unidades: {U.get(d.header.get('$INSUNITS', 0), 'no lo dice')}", "Qué tiene: " + ", ".join(f"{k} {n}" for k, n in c.most_common(20)), "Capas: " + ", ".join(f"{k} ({n} elementos)" for k, n in capas.most_common(60))]
    for e in m:
        if e.dxftype() in ("TEXT", "MTEXT"): x = (e.dxf.text if e.dxftype() == "TEXT" else e.plain_text()).strip(); x and t.append(f"Texto en la capa {e.dxf.layer}: {x}")
    return "plano DXF", "\n".join(t)
def imagen():
    from PIL import Image
    with Image.open(RUTA) as i: raise Mal(f"Es una imagen {i.format} de {i.width}×{i.height}. Todavía no sé leer lo que hay en una foto.")
def texto():
    b = open(RUTA, "rb").read(2 * TOPE)
    if b.count(0) > len(b) // 50 and b[:2] not in (b"\xff\xfe", b"\xfe\xff"): raise Mal("No es un documento de texto: no lo sé leer.")
    for c in ("utf-16" if b[:2] in (b"\xff\xfe", b"\xfe\xff") else "utf-8-sig", "cp1252", "latin1"):
        try: x = b.decode(c); break
        except UnicodeDecodeError: pass
    if RUTA.lower().endswith((".html", ".htm")):
        from bs4 import BeautifulSoup
        x = BeautifulSoup(x, "html.parser").get_text("\n")
    if RUTA.lower().endswith(".csv"):
        try: d = csv.Sniffer().sniff(x[:4000], ";,\t|")
        except csv.Error: d = csv.excel
        f = [r for r in csv.reader(io.StringIO(x), d) if any(r)]
        if len(f) > 1: x = "\n".join([" | ".join(f[0])] + [" | ".join(f"{f[0][i]}: {v}" if i < len(f[0]) else v for i, v in enumerate(r) if v) for r in f[1:]])
        return f"planilla CSV de {max(0, len(f) - 1)} renglones", x
    return "archivo de texto", x
def plano(t): return "".join(c for c in unicodedata.normalize("NFD", t.lower()) if not unicodedata.combining(c))
VACIAS = set("que cual cuales como cuando donde quien cuanto cuanta cuantos para por con sin los las del una uno unos este esta esto ese esa eso hay dice decime documento archivo pdf planilla sobre me mi el la de en es un y o a se lo su al son tiene resumen resumi resumime contame explica explicame".split())
def elegir(t, q, tope):
    """Si no entra entero: el comienzo, más los pedazos que hablan de lo que se pregunta, en su orden. Así también le sirve a un cerebro chico."""
    if len(t) <= tope: return t, False
    ped, a = [], ""
    for r in t.split("\n"):
        while len(r) > 700: ped.append(r[:700]); r = r[700:]
        if len(a) + len(r) > 700: ped.append(a); a = ""
        a += r + "\n"
    ped.append(a); pal = [p[:6] for p in re.findall(r"\w{3,}", plano(q)) if p not in VACIAS] + re.findall(r"\d+", q)
    planos = [plano(p) for p in ped]; peso = {p: 1 / (1 + sum(p in x for x in planos)) for p in pal}
    nota = [sum(min(3, x.count(p)) * peso[p] for p in peso) for x in planos]; si = {0}; l = len(ped[0])
    orden = sorted(range(1, len(ped)), key=lambda i: (-nota[i], i)) if any(nota) else [int(i * len(ped) / 40) for i in range(40)]      # sin palabras para buscar (un resumen): pedazos parejos de todo el documento
    for i in orden:
        if i not in si and l + len(ped[i]) + 6 <= tope: si.add(i); l += len(ped[i]) + 6
        if any(nota) and not nota[i] and l > min(1200, tope // 2): break      # lo demás no habla del tema: solo haría esperar
    return "\n[…]\n".join(ped[i].strip("\n") for i in sorted(si)), True
if __name__ == "__main__":
    ent = sys.stdin.read().split("\n", 1); tope = max(500, int(ent[0] or 3000)); q = ent[1] if len(ent) > 1 else ""; e = RUTA.lower().rsplit(".", 1)[-1]
    try:
        f = {"pdf": pdf, "docx": docx, "xlsx": xlsx, "xlsm": xlsx, "dxf": dxf, **dict.fromkeys(("png", "jpg", "jpeg", "webp", "gif", "bmp"), imagen)}.get(e, texto)
        if e in ("doc", "xls", "ppt"): raise Mal(f"Es un formato viejo de Office (.{e}). Abrilo y guardalo como .{e}x, y pasame ese.")
        if e in ("dwg", "rvt"): raise Mal("Es un formato cerrado. Exportalo desde el programa: DWG a DXF, Revit a IFC.")
        que, t = f(); t = re.sub(r"[ \t]+", " ", re.sub(r"\n{3,}", "\n\n", t)).strip()
        if not t: raise Mal("No le encontré texto adentro.")
        r, corto = elegir(t, q, tope); print(que + (f" · leí las partes que tienen que ver ({len(r)} de {len(t)} letras)" if corto else "")); print(r)
    except Mal as x: print(x); sys.exit(2)
    except Exception as x: print("No lo pude leer: puede estar dañado" + (f" ({type(x).__name__})" if x else "") + "."); sys.exit(2)
