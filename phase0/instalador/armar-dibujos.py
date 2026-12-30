#!/usr/bin/env python3
"""Dibujos del instalador (octo-come) a partir de las láminas de OCTO (arte/armar-octo.py): puntas en movimiento, ojo, paquetes, textos y números.
Se arman una vez al compilar la ISO, así la PC vieja solo tiene que pegar imágenes. Uso: armar-dibujos.py armar-octo.py SALIDA.dat
Formato: "OCTOCOME" + cantidad (u32) + por dibujo: nombre (24 bytes), ancho, alto (u32), posición (u32) + píxeles BGRA premultiplicados."""
import base64, importlib.util, io, struct, sys
import cairosvg
from PIL import Image, ImageDraw, ImageFilter
K = 1.25; dib = {}
FUENTE = 'font-family="DejaVu Sans, Inter, sans-serif"'


def poner(nombre, s, w, h, esc=1.0):
    im = Image.open(io.BytesIO(cairosvg.svg2png(bytestring=f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}">{s}</svg>'.encode(), output_width=round(w * esc), output_height=round(h * esc)))).convert("RGBA")
    dib[nombre] = im


# OCTO: las láminas de Nicolás. "archivos" mientras come (8 cuadros con las puntas en movimiento) y "aprende" (la del tilde) al terminar. La cara va aparte: mira el paquete o parpadea
spec = importlib.util.spec_from_file_location("octo", sys.argv[1]); octo = importlib.util.module_from_spec(spec); spec.loader.exec_module(octo)
foto = lambda d: Image.open(io.BytesIO(base64.b64decode(d.split(",")[1]))).convert("RGB")
v = octo.vivo("archivos"); base = foto(v["f"]); tiras = [(x, y, w, h, foto(t)) for x, y, w, h, t in v["p"]]; TAM = (round(440 * K), round(390 * K))
def esfumar(im, m=26):
    a = Image.new("L", im.size, 0); ImageDraw.Draw(a).rounded_rectangle((m * .8, m * .8, im.width - m * .8, im.height - m * .8), m * 1.6, 255); im = im.copy(); im.putalpha(a.filter(ImageFilter.GaussianBlur(m * .42))); return im.resize(TAM, Image.LANCZOS)
for f in range(8):
    im = base.copy()
    for x, y, w, h, t in tiras: im.paste(t.crop((w * f, 0, w * f + w, h)), (x, y))
    dib[f"tent{f}"] = esfumar(im)
dib["listo"] = esfumar(octo.lamina("aprende"))
o = v["o"]; px, py, rx, ry = o["pu"]; x, y, w, h = o["caja"]
for n, dx in (("cerrada", 0), ("media", -3), ("abierta", -5), ("mastica", None)):
    d = f'<polygon points="{o["pts"]}" fill="{o["piel"]}"/>' if dx is None else f'<ellipse cx="{px + dx}" cy="{py + (1 if dx else 0)}" rx="{rx}" ry="{ry}" fill="#0d0810"/><circle cx="{px + dx - rx - 1}" cy="{py - ry * .45}" r="1.7" fill="#fff8dc"/>'
    poner(f"cuerpo_{n}", d, 384, 341, TAM[0] / 384)
poner("punto", '<circle cx="12" cy="12" r="11" fill="#fff"/>', 24, 24)
CAJAS = [("Linux", "#e8b45a"), ("Wi-Fi", "#45d8e8"), ("Firefox", "#f08a4b"), ("Drivers", "#8aa4b8"), ("Python", "#5b9bd5"), ("OCTOPUS IA", "#a893ff"), ("Escritorio", "#42d6a0"), ("PDF · Word", "#f06d78"),
         ("Permisos", "#e8b45a"), ("Red", "#45d8e8"), ("Archivos", "#f6c456"), ("Terminal", "#8aa4b8")]
for i, (t, c) in enumerate(CAJAS):
    poner(f"caja{i}", f'<rect x="3" y="3" width="98" height="78" rx="9" fill="{c}"/><path d="M3 26h98" stroke="#0b1520" stroke-opacity=".28" stroke-width="3"/><rect x="43" y="3" width="18" height="23" fill="#0b1520" fill-opacity=".22"/>'
          f'<text x="52" y="59" text-anchor="middle" {FUENTE} font-weight="bold" font-size="{14 if len(t) < 10 else 12.5}" fill="#0b1520">{t}</text>', 104, 84)
poner("cinta", "".join(f'<path d="M{x} 6l14 16" stroke="#35506a" stroke-width="5"/>' for x in range(-20, 640, 40)) + '<path d="M0 3h600M0 25h600" stroke="#4d6a84" stroke-width="5"/>', 600, 28)
poner("tapa", '<rect width="560" height="40" fill="#0b1520"/>', 560, 40)


def texto(n, t, tam, color="#e8f0f5", peso="normal"):
    im = Image.open(io.BytesIO(cairosvg.svg2png(bytestring=f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1100 {tam * 1.5}"><text x="2" y="{tam * 1.08}" {FUENTE} font-size="{tam}" font-weight="{peso}" fill="{color}">{t}</text></svg>'.encode(), output_width=1100, output_height=round(tam * 1.5)))).convert("RGBA")
    dib[n] = im.crop((0, 0, im.getbbox()[2] + 2, im.height))


for i, (a, b) in enumerate((("Mirando el menú", "Leo el pendrive y saco la huella de lo que hay que copiar."), ("Comiéndome el sistema", "Copio OCTOPUS al disco."),
                            ("Masticando bien", "Compruebo que lo copiado sea idéntico al pendrive."), ("Haciendo lugar para tus cosas", "Preparo el espacio para tus archivos y programas."),
                            ("¡Listo! Quedé lleno.", "OCTOPUS ya vive en tu disco.")), 1):
    texto(f"titulo{i}", a, 38, peso="bold"); texto(f"detalle{i}", b, 18, "#a9bac6")
for i, t in enumerate(("Mirar", "Copiar", "Comprobar", "Preparar"), 1):
    texto(f"paso{i}", t, 16, "#7f93a2"); texto(f"paso{i}_si", t, 16, "#e8f0f5", "bold")
texto("aviso", "No apagues la computadora.", 17, "#e8b45a")
for c in "0123456789":
    texto("g" + c, c, 64, "#45d8e8", "bold"); texto("c" + c, c, 18, "#a9bac6")
texto("gpor", "%", 64, "#45d8e8", "bold"); texto("cde", "MB de", 18, "#a9bac6"); texto("cmb", "MB", 18, "#a9bac6")
cab, pix, pos = b"", b"", 0; base = 12 + len(dib) * 36
for n, im in dib.items():
    r, g, b, a = im.split(); from PIL import ImageChops as C
    d = Image.merge("RGBA", (C.multiply(b, a), C.multiply(g, a), C.multiply(r, a), a)).tobytes()
    cab += struct.pack("<24sIII", n.encode(), im.width, im.height, base + pos); pix += d; pos += len(d)
open(sys.argv[2], "wb").write(b"OCTOCOME" + struct.pack("<I", len(dib)) + cab + pix); print(f"dibujos del instalador: {len(dib)}, {(base + pos) / 1e6:.1f} MB")
