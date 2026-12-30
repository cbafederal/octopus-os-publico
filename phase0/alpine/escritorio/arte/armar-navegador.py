"""Ícono de «OCTOPUS for Firefox»: la cara de OCTO sobre un globo celeste, con el borde naranja. Distinto del de OCTOPUS IA, que es la lámina cuadrada. Uso: armar-navegador.py SALIDA.png"""
import os, sys
from PIL import Image, ImageDraw
N = 384; L = Image.open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "octo-laminas.png")).convert("RGB").crop((508, 388, 648, 528))
s = Image.new("RGBA", (N, N), (0, 0, 0, 0)); d = ImageDraw.Draw(s)
d.ellipse((2, 2, N - 3, N - 3), fill=(255, 138, 61, 255)); m = Image.new("L", (N, N), 0); ImageDraw.Draw(m).ellipse((26, 26, N - 27, N - 27), fill=255)
s.paste(L.resize((N, N), Image.LANCZOS), (0, 0), m)
g = Image.new("RGBA", (N, N), (0, 0, 0, 0)); d = ImageDraw.Draw(g); b = (206, 206, 380, 380)      # globo del navegador, abajo a la derecha
d.ellipse(b, fill=(18, 134, 196, 255), outline=(255, 255, 255, 255), width=12); d.ellipse((264, 206, 322, 380), outline=(255, 255, 255, 255), width=10); d.line((212, 293, 374, 293), fill=(255, 255, 255, 255), width=10)
s.alpha_composite(g); s.resize((96, 96), Image.LANCZOS).save(sys.argv[1])
