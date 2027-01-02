#!/usr/bin/env python3
"""La pantalla de carga: el pulpo dormido de la lámina de Nicolás (el mismo de Brazos) con su luz azul, sobre fondo oscuro, y el nombre. Cuando OCTOPUS está listo abre los ojos.
Deja alpine/logo/logo.dat, que dibuja logo/octo-logo.c: cabecera «OLOG», medidas, el dibujo, los dos ojos y las letras para los avisos. Uso: armar-logo.py LETRA.ttf [MUESTRA.png]"""
import os, struct, sys, zlib
import cv2, numpy as np
from PIL import Image, ImageDraw, ImageFont
A = os.path.dirname(os.path.abspath(__file__)); W = A + "/../../../panel/www/"; FONDO = np.array([5, 7, 15], np.float32)
L = 960; p = Image.open(W + "brazos-pulpo.webp").convert("RGB"); esc = L / 768; H0 = round(682 * esc); ALTO = H0 + 150
def ojos(im):
    for n, (x, y, w, h), (px, py, pw, ph) in ((1, (332, 144, 120, 112), (.465, .56, .13, .205)), (2, (466, 172, 54, 72), (.495, .49, .13, .17))):
        o = Image.open(W + f"brazos-ojo{n}.webp").resize((w, h), 3); G = Image.new("RGBA", (w * 8, h * 8)); X, Y = px * w * 8, py * h * 8; ImageDraw.Draw(G).ellipse((X, Y, X + pw * w * 8, Y + ph * h * 8), fill=(14, 8, 12, 255)); o.alpha_composite(G.resize((w, h), 1)); im.paste(o, (x, y), o)
    return im
def armar(im):
    a = cv2.resize(np.array(im), (L, H0), interpolation=cv2.INTER_LANCZOS4); a = np.clip(cv2.addWeighted(a, 1.18, cv2.GaussianBlur(a, (0, 0), 1.5), -.18, 0), 0, 255).astype(np.float32)
    yy, xx = np.mgrid[0:H0, 0:L].astype(np.float32)
    # la luz de la lámina queda atrás del pulpo y se pierde en lo oscuro; la mancha del tilde borrado (arriba a la derecha) se apaga del todo
    d = np.hypot((xx - L * .5) / (L * .50), (yy - H0 * .50) / (H0 * .52)); luz = np.clip((1 - d) / .42, 0, 1); luz = luz * luz * (3 - 2 * luz)
    g = cv2.cvtColor(cv2.resize(np.array(im), (L, H0)), cv2.COLOR_RGB2HSV); tinta = CUERPO[..., None]; fondo = cv2.GaussianBlur(a, (0, 0), 26); halo = np.exp(-(np.hypot((xx - L * .48) / (L * .36), (yy - H0 * .42) / (H0 * .42)) ** 2) * 1.5)[..., None] * np.array([34, 74, 150], np.float32)
    atras = FONDO + halo * .95; r = atras * (1 - tinta) + a * tinta; r = FONDO + (r - FONDO) * np.maximum(luz[..., None], tinta * np.clip((1.12 - d) / .1, 0, 1)[..., None]); return r
# el cuerpo: del contorno negro para adentro
b = np.array(p); m = np.full(b.shape[:2], cv2.GC_PR_BGD, np.uint8); mapa = cv2.imread(W + "brazos-mapa.png"); R, V, Z = [b[..., k].astype(int) for k in range(3)]
m[(R > V + 14) & (R > Z - 26) & (b.max(2) > 40)] = cv2.GC_PR_FGD; m[mapa[..., 0] > 140] = cv2.GC_FGD; cv2.ellipse(m, (370, 170), (120, 92), 0, 0, 360, cv2.GC_FGD, -1); m[:50] = m[-20:] = cv2.GC_BGD; m[:, :40] = m[:, -24:] = cv2.GC_BGD; m[0:200, 540:] = cv2.GC_BGD
cv2.grabCut(b[..., ::-1].copy(), m, None, np.zeros((1, 65)), np.zeros((1, 65)), 6, cv2.GC_INIT_WITH_MASK); c = ((m == 1) | (m == 3)).astype(np.uint8)
n, et, st, _ = cv2.connectedComponentsWithStats(c); c = np.isin(et, [i for i in range(1, n) if st[i, 4] > 900]).astype(np.uint8); c = cv2.dilate(c, np.ones((3, 3), np.uint8)); hueco = np.zeros_like(c); cv2.fillPoly(hueco, [np.int32([(388, 452), (352, 512), (420, 512)])], 1); c[(hueco > 0) & (cv2.dilate((R > V + 12).astype(np.uint8), np.ones((7, 7), np.uint8)) == 0)] = 0; CUERPO = cv2.resize(cv2.GaussianBlur(c.astype(np.float32), (0, 0), .9), (L, H0), interpolation=cv2.INTER_CUBIC).clip(0, 1)
letra = lambda px, peso: (lambda f: (f.set_variation_by_axes([14 if px < 40 else 32, peso]), f)[1])(ImageFont.truetype(sys.argv[1], px))
def lienzo(im):
    t = np.zeros((ALTO, L, 3), np.float32) + FONDO; t[:H0] = armar(im); i = Image.new("L", (L * 2, 300)); d = ImageDraw.Draw(i); f = letra(116, 620); sep = 44; an = sum(f.getlength(x) for x in "OCTOPUS") + sep * 6; x = L - an / 2
    for q in "OCTOPUS": d.text((x, 60), q, 255, f); x += f.getlength(q) + sep
    k = np.array(i.resize((L, 150), 1)).astype(np.float32)[..., None] / 255; t[H0:] = t[H0:] * (1 - k) + np.array([236, 238, 248], np.float32) * k; return np.clip(t + np.random.default_rng(7).uniform(-.5, .5, t.shape[:2])[..., None], 0, 255).round().astype(np.uint8)
dormido, despierto = lienzo(p), lienzo(ojos(p.copy())); x, y, w, h = int(326 * esc), int(138 * esc), int(200 * esc) // 2 * 2, int(124 * esc) // 2 * 2
# letras para los avisos («la última vez se apagó de golpe…»)
f = letra(22, 450); up, baja = f.getmetrics(); AL = up + baja; letras = b""; nl = 0
for cod in [*range(32, 127), *map(ord, "áéíóúüñÁÉÍÓÚÜÑ¿¡«»…·—")]:
    ad = round(f.getlength(chr(cod))); i = Image.new("L", (ad + 6, AL)); ImageDraw.Draw(i).text((3, 0), chr(cod), 255, f); letras += struct.pack("<HBB", cod, ad, ad + 6) + i.tobytes(); nl += 1
S = A + "/../../logo"; os.makedirs(S, exist_ok=True)
open(S + "/logo.dat", "wb").write(b"OLOG" + struct.pack("<8H", L, ALTO, x, y, w, h, nl, AL) + dormido.tobytes() + despierto[y:y + h, x:x + w].tobytes() + letras); print(os.path.getsize(S + "/logo.dat"))
if len(sys.argv) > 2: Image.fromarray(np.hstack([dormido, despierto])).save(sys.argv[2])
