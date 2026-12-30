#!/usr/bin/env python3
"""Fondos propios de OCTOPUS (1920x1080): bahía al atardecer y la misma bahía de noche. Dibujo original, sin fotos.
Uso: armar-fondos.py CARPETA   -> fondo-atardecer.png y fondo-noche.png"""
import math, random, sys
import cairocffi as cairo
from PIL import Image, ImageFilter
W, H, HZ = 1920, 1080, 690
DIA = dict(cielo=[(0, "2b2350"), (.38, "6d4a86"), (.70, "c97a94"), (.90, "f3a886"), (1, "ffd0a0")], mar=[(0, "d98b84"), (.12, "8a5a80"), (.5, "3d3260"), (1, "1a1838")],
           cerros=["8d5f8c", "644a7a", "40355f"], astro=(1330, 560, 74, "fff0d2", .95), halo="ffd9a8", luces=["ffe6c4", "ffc9a0", "ffd7e4"], brillo="ffe2b8", n=46)
NOCHE = dict(cielo=[(0, "070a1c"), (.45, "121a3c"), (.8, "24305e"), (1, "3a4478")], mar=[(0, "2a3566"), (.2, "141d42"), (1, "060918")],
             cerros=["1c2650", "141c40", "0c1230"], astro=(1390, 250, 58, "eef2ff", .95), halo="9fb4ff", luces=["7fe6f2", "a48cff", "cfe0ff"], brillo="c4d2ff", n=46)
rgb = lambda h: tuple(int(h[i:i + 2], 16) / 255 for i in (0, 2, 4))


def capa(): s = cairo.ImageSurface(cairo.FORMAT_ARGB32, W, H); return s, cairo.Context(s)
def imagen(s): s.flush(); return Image.frombuffer("RGBA", (W, H), bytes(s.get_data()), "raw", "BGRa", s.get_stride(), 1)


def fondo(p, salida):
    az = random.Random(8); s, c = capa()
    for (y0, y1, k) in ((0, HZ, "cielo"), (HZ, H, "mar")):
        g = cairo.LinearGradient(0, y0, 0, y1); [g.add_color_stop_rgb(t, *rgb(q)) for t, q in p[k]]; c.set_source(g); c.rectangle(0, y0, W, y1 - y0); c.fill()
    ax, ay, ar, col, al = p["astro"]; g = cairo.RadialGradient(ax, ay, ar * .6, ax, ay, ar * 7); g.add_color_stop_rgba(0, *rgb(p["halo"]), .55); g.add_color_stop_rgba(1, *rgb(p["halo"]), 0); c.set_source(g); c.rectangle(0, 0, W, HZ); c.fill()
    c.set_source_rgba(*rgb(col), al); c.arc(ax, ay, ar, 0, 2 * math.pi); c.fill()
    base = imagen(s).filter(ImageFilter.GaussianBlur(3))
    s, c = capa()
    for k, col in enumerate(p["cerros"]):                       # tres cordones de cerros
        c.move_to(0, HZ + 2); f = [az.uniform(0, 6.28) for _ in range(3)]
        for x in range(0, W + 1, 8):
            u = x / W; h = (150 - 42 * k) * (.55 + .45 * math.cos(3.2 * u * (1 + .4 * k) + f[0])) + 26 * math.sin(9 * u + f[1]) + 8 * math.sin(23 * u + f[2]); c.line_to(x, HZ - max(4, h))
        c.line_to(W, HZ + 2); c.close_path(); c.set_source_rgb(*rgb(col)); c.fill()
    base.alpha_composite(imagen(s).filter(ImageFilter.GaussianBlur(4)))
    s, c = capa()
    for i in range(170):                                         # reflejo en el agua
        t = az.random() ** 1.6; y = HZ + 6 + t * (H - HZ); an = (20 + 190 * t) * az.uniform(.4, 1); x = ax + az.gauss(0, 30 + 170 * t); c.set_source_rgba(*rgb(p["brillo"]), .34 * (1 - t) + .05)
        c.rectangle(x - an / 2, y, an, 1.5 + 5 * t); c.fill()
    base.alpha_composite(imagen(s).filter(ImageFilter.GaussianBlur(3)))
    for vuelta, radio in ((0, 7), (1, 1.6)):                      # luces fuera de foco
        s, c = capa()
        for i in range(p["n"]):
            x, y = az.uniform(0, W), (az.uniform(30, 330) if i % 3 else az.uniform(HZ - 30, HZ + 60)); r = az.uniform(16, 44) if not vuelta else az.uniform(6, 15)
            c.set_source_rgba(*rgb(az.choice(p["luces"])), az.uniform(.10, .26) if not vuelta else az.uniform(.35, .75)); c.arc(x, y, r, 0, 2 * math.pi); c.fill()
        base.alpha_composite(imagen(s).filter(ImageFilter.GaussianBlur(radio)))
    base.convert("RGB").save(salida)


if __name__ == "__main__":
    fondo(DIA, sys.argv[1] + "/fondo-atardecer.png"); fondo(NOCHE, sys.argv[1] + "/fondo-noche.png")
