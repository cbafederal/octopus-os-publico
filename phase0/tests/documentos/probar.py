"""Leer documentos: PDF, Word, Excel, CSV, DXF y los que no se pueden. Corre con el Python de la imagen (tiene las bibliotecas). Uso, con RAIZ = octopus.sfs desarmado: probar.sh RAIZ"""
import os, subprocess, sys, tempfile
T = tempfile.mkdtemp(); mal = 0; L = sys.argv[1]
def ok(q, si, d=""):
    global mal; print(("ok   " if si else "MAL  ") + q + ("" if si else "\n" + d[:1500])); mal += not si
def leer(f, q, n=2600):
    r = subprocess.run([*PY, L], input=f"{n}\n{q}", capture_output=True, text=True, env=dict(os.environ, OCTO_ARCHIVO=f)); return r.returncode, r.stdout + r.stderr[-600:]
PY = ["/octopus/python/lib64/ld-linux-x86-64.so.2", "--library-path", "/octopus/python/lib/x86_64-linux-gnu", "/octopus/python/usr/bin/python3"]
import docx, openpyxl, ezdxf, datetime
relleno = "Las partes acuerdan cumplir de buena fe todas las obligaciones de este convenio y sus anexos. " * 6
d = docx.Document(); d.add_heading("Contrato de alquiler")
for i in range(60): d.add_paragraph(f"Cláusula {i}. " + (relleno if i != 41 else "El depósito en garantía es de $ 850.000 y se devuelve a los 30 días de entregar la cochera."))
t = d.add_table(2, 2); t.cell(0, 0).text = "Mes"; t.cell(0, 1).text = "Importe"; t.cell(1, 0).text = "Enero"; t.cell(1, 1).text = "$ 120.000"; d.save(T + "/c.docx")
r = leer(T + "/c.docx", "¿de cuánto es el depósito en garantía?"); ok(f"Word largo con poco lugar: encuentra la cláusula ({len(r[1])} letras)", r[0] == 0 and "850.000" in r[1] and len(r[1]) < 2900, r[1])
r = leer(T + "/c.docx", "¿cuánto se paga en enero?"); ok("Word: también mira las tablas", "Enero | $ 120.000" in r[1], r[1])
r = leer(T + "/c.docx", "resumilo"); ok("un resumen lleva pedazos de todo el documento", "Cláusula 0." in r[1] and r[1].count("[…]") >= 2, r[1])
w = openpyxl.Workbook(); h = w.active; h.title = "Stock"; h.append(["Producto", "Cantidad", "Precio", "Fecha"])
for i in range(900): h.append([f"Celular modelo {i}", i, 1000.0 + i, datetime.date(2026, 12, 31)])
w.save(T + "/s.xlsx"); r = leer(T + "/s.xlsx", "precio del celular modelo 731"); ok("Excel de 900 renglones: encuentra uno, con sus títulos", "Producto: Celular modelo 731 | Cantidad: 731 | Precio: 1731 | Fecha: 31/12/2026" in r[1], r[1])
open(T + "/v.csv", "w", encoding="cp1252").write("cliente;monto\nPeña;1500\nGómez;2700\n"); r = leer(T + "/v.csv", "monto de Peña"); ok("CSV con punto y coma y acentos de Windows", "cliente: Peña | monto: 1500" in r[1], r[1])
z = ezdxf.new(units=6); z.layers.add("PAREDES"); m = z.modelspace(); m.add_line((0, 0), (5, 0), dxfattribs=dict(layer="PAREDES")); m.add_text("COCHERA 3", dxfattribs=dict(layer="TEXTOS")); z.saveas(T + "/p.dxf"); r = leer(T + "/p.dxf", "qué dice"); ok("plano DXF: unidades, capas y textos", all(x in r[1] for x in ("metros", "PAREDES (1", "COCHERA 3")), r[1])
def pdf(txt):
    c = f"BT /F1 12 Tf 72 700 Td ({txt}) Tj ET".encode(); o = [b"<</Type/Catalog/Pages 2 0 R>>", b"<</Type/Pages/Kids[3 0 R]/Count 1>>", b"<</Type/Page/Parent 2 0 R/MediaBox[0 0 612 792]/Contents 4 0 R/Resources<</Font<</F1 5 0 R>>>>>>", b"<</Length %d>>stream\n%s\nendstream" % (len(c), c), b"<</Type/Font/Subtype/Type1/BaseFont/Helvetica>>"]; b = b"%PDF-1.4\n"; p = []
    for i, x in enumerate(o, 1): p.append(len(b)); b += b"%d 0 obj" % i + x + b"endobj\n"
    k = len(b); return b + b"xref\n0 6\n0000000000 65535 f \n" + b"".join(b"%010d 00000 n \n" % x for x in p) + b"trailer<</Size 6/Root 1 0 R>>\nstartxref\n%d\n%%%%EOF" % k
open(T + "/f.pdf", "wb").write(pdf("Factura 0001-00004521 total a pagar 98.500 pesos")); r = leer(T + "/f.pdf", "total"); ok("PDF con texto", r[0] == 0 and "98.500" in r[1], r[1])
open(T + "/e.pdf", "wb").write(pdf("")); r = leer(T + "/e.pdf", "total"); ok("PDF escaneado: lo dice, no inventa", r[0] == 2 and "escaneado" in r[1], r[1])
from PIL import Image; Image.new("RGB", (80, 40)).save(T + "/i.png"); r = leer(T + "/i.png", ""); ok("una foto: dice que todavía no", r[0] == 2 and "no sé leer" in r[1], r[1])
open(T + "/x.docx", "wb").write(os.urandom(5000)); r = leer(T + "/x.docx", ""); ok("un Word dañado: " + r[1].strip()[:60], r[0] == 2, r[1])
open(T + "/x.txt", "wb").write(bytes(5000)); r = leer(T + "/x.txt", ""); ok("un binario disfrazado: no lo lee", r[0] == 2, r[1])
print("TODO OK" if not mal else f"{mal} FALLAS"); sys.exit(bool(mal))
