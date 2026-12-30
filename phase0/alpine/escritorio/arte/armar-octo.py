#!/usr/bin/env python3
"""OCTO sale todo de octo-laminas.png (12 dibujos de Nicolás, 4x3). Este programa recorta y deja:
  banco/octo-fotos.js  las poses para las pantallas (PC, Windows y celular), con la pupila suelta y las puntas que se mueven
  poses/octo-*.svg     las del panel lateral       iconos: logo, mascota, barra       Uso: armar-octo.py [--comprobar]"""
import base64, io, json, math, os, sys
import cv2, numpy as np
from PIL import Image, ImageDraw
A = os.path.dirname(os.path.abspath(__file__)); R = os.path.join(A, "../../.."); S = Image.open(A + "/octo-laminas.png").convert("RGB"); viejo = 0
# pose: columna, renglón, corrimiento (el cohete y las ventanitas se salen un poco de su casilla)
POSES = {"quieto": (0, 0, 0), "trabaja": (1, 0, 0), "tinta": (2, 0, 0), "duerme": (3, 0, 0), "juega": (0, 1, 0), "alerta": (1, 1, 6), "archivos": (2, 1, 0), "grande": (3, 1, -14), "rendija": (0, 2, 0), "busca": (1, 2, 0), "piensa": (2, 2, 0), "aprende": (3, 2, 0)}
W, H = 384, 341
# lo que se mueve, en puntos de la lámina: ojo (centro) y puntas de tentáculo (centro, radio)
OJO = {"quieto": (218, 120), "trabaja": (549, 111), "tinta": (975, 126), "duerme": (1377, 138), "juega": (197, 464), "alerta": (577, 455), "archivos": (972, 464), "grande": (1349, 431), "rendija": (236, 797), "busca": (564, 793), "piensa": (957, 805)}
PUNTAS = {"quieto": ((60, 215, 46), (62, 150, 34)), "trabaja": ((427, 140, 46), (440, 290, 44)), "tinta": ((1115, 225, 42), (850, 290, 42)), "duerme": ((1488, 165, 44), (1195, 180, 46)), "juega": ((322, 500, 46), (42, 480, 36)), "alerta": ((445, 440, 48), (708, 470, 48)),
          "archivos": ((1083, 415, 36), (825, 635, 40)), "grande": ((1478, 385, 42), (1218, 440, 42)), "rendija": ((318, 835, 46), (48, 845, 44)), "busca": ((703, 790, 46), (430, 810, 46)), "piensa": ((1035, 935, 38), (858, 872, 40)), "aprende": ((1210, 780, 48), (1478, 810, 48))}
CUADROS = 8
def vivo(n):
    """La lámina sin pupila, la pupila aparte, el párpado y los cuadros de cada punta que se balancea."""
    c, r, d = POSES[n]; ox, oy = min(max(c * W + d, 0), S.width - W), round(r * S.height / 3); im = np.array(lamina(n))[..., ::-1].copy(); o = None
    if n in OJO:
        ex, ey = OJO[n][0] - ox, OJO[n][1] - oy; q = 22; z = im[ey - q:ey + q, ex - q:ex + q].astype(int); am = ((z[..., 2] > 105) & (z[..., 1] > 70) & (z[..., 2] - z[..., 0] > 28) & (z[..., 1] - z[..., 0] > 4)).astype(np.uint8)
        k, l, st, _ = cv2.connectedComponentsWithStats(am); am = np.isin(l, [i for i in range(1, k) if st[i, 4] >= 4]).astype(np.uint8); hull = cv2.convexHull(cv2.findNonZero(am)); lleno = np.zeros_like(am); cv2.fillConvexPoly(lleno, hull, 1)
        osc = ((z.sum(2) < 270) & (cv2.erode(lleno, np.ones((3, 3))) > 0)).astype(np.uint8); k, l, st, _ = cv2.connectedComponentsWithStats(cv2.morphologyEx(osc, cv2.MORPH_OPEN, np.ones((3, 3)))); pu = (l == 1 + int(np.argmax(st[1:, 4]))).astype(np.uint8)
        x, y, w, h = cv2.boundingRect(pu); hx, hy, hw, hh = cv2.boundingRect(hull); sano = ((am > 0) & (cv2.dilate(osc, np.ones((3, 3))) == 0)).astype(np.float32); G = lambda v: cv2.GaussianBlur(v, (0, 0), 3.2); tapa = cv2.GaussianBlur((cv2.dilate(osc, np.ones((5, 5))) & cv2.erode(lleno, np.ones((2, 2)))).astype(np.float32), (3, 3), 0)[..., None]
        parche = z * (1 - tapa) + G(z.astype(np.float32) * sano[..., None]) / np.maximum(G(sano), 1e-4)[..., None] * tapa; im[ey - q:ey + q, ex - q:ex + q] = parche          # donde estaba la pupila, el amarillo de alrededor
        hull = cv2.convexHull(cv2.findNonZero(cv2.dilate(lleno, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (5, 5))))); piel = np.median(im[max(0, ey - 46):ey - 28, ex - 10:ex + 10].reshape(-1, 3), 0); f = lambda v: int(round(v))
        o = {"pts": " ".join(f"{a + ex - q},{b + ey - q}" for a, b in hull[:, 0]), "pu": [f(x + w / 2 + ex - q), f(y + h / 2 + ey - q), round(max(w / 2, 2.4), 1), round(h / 2 + .6, 1)], "caja": [hx + ex - q, hy + ey - q, hw, hh], "piel": "#%02x%02x%02x" % tuple(f(v) for v in piel[::-1])}
    P = []
    for j, (px, py, ra) in enumerate(PUNTAS[n]):
        px, py = px - ox, py - oy; x0, y0, x1, y1 = max(0, px - ra), max(0, py - ra), min(W, px + ra), min(H, py + ra); gx, gy = np.meshgrid(np.arange(x0, x1), np.arange(y0, y1)); pe = np.clip(1 - ((gx - px) ** 2 + (gy - py) ** 2) / ra ** 2, 0, 1) ** 2; T = []
        for k in range(CUADROS):
            t = 2 * math.pi * k / CUADROS + j * 1.7; T.append(cv2.remap(im, (gx - ra * .17 * math.sin(t) * pe).astype(np.float32), (gy - ra * .11 * math.cos(t) * pe).astype(np.float32), cv2.INTER_CUBIC, borderMode=cv2.BORDER_REPLICATE))
        P.append([x0, y0, x1 - x0, y1 - y0, "data:image/webp;base64," + b64(Image.fromarray(np.hstack(T)[..., ::-1]), format="WEBP", quality=80, method=6)])
    return {"f": "data:image/webp;base64," + b64(Image.fromarray(im[..., ::-1]), format="WEBP", quality=86, method=6), "o": o, "p": P}
def lamina(n):
    c, r, d = POSES[n]; x = min(max(c * W + d, 0), S.width - W); y = round(r * S.height / 3); return S.crop((x, y, x + W, y + H))
def redondo(im, r):
    g = Image.new("L", (im.width * 3, im.height * 3), 0); ImageDraw.Draw(g).rounded_rectangle((0, 0, g.width - 1, g.height - 1), r * 3, 255); im = im.copy(); im.putalpha(g.resize(im.size, Image.LANCZOS)); return im
def b64(im, **k): b = io.BytesIO(); im.save(b, **k); return base64.b64encode(b.getvalue()).decode()
def svg(im): return f'<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" width="{im.width}" height="{im.height}" viewBox="0 0 {im.width} {im.height}"><image width="{im.width}" height="{im.height}" xlink:href="data:image/png;base64,{b64(im, format="PNG")}"/></svg>\n'
def dejar(p, t):
    global viejo; p = os.path.join(R, p)
    if "--comprobar" in sys.argv:
        if not os.path.exists(p) or open(p, encoding="utf-8").read() != t: print("viejo:", p); viejo = 1
    else: open(p, "w", encoding="utf-8", newline="\n").write(t)
if __name__ == "__main__":
    dejar("banco/octo-fotos.js", "/* Las poses de OCTO. Lo arma alpine/escritorio/arte/armar-octo.py: no se toca a mano. */\n(function(r){const F={" + ",\n".join(f"{n}:{json.dumps(vivo(n), separators=(',', ':'))}" for n in POSES) + '};if(typeof module!=="undefined")module.exports=F;else r.OctoFotos=F})(typeof window!=="undefined"?window:globalThis);\n')
    for n in POSES: dejar(f"alpine/escritorio/arte/poses/octo-{n}.svg", svg(redondo(lamina(n).crop((22, 0, 363, 341)).resize((186, 186), Image.LANCZOS), 34)))
    for n in ("quieto-chico", "quieto-grande"): dejar(f"alpine/escritorio/arte/poses/octo-{n}.svg", svg(redondo(lamina("quieto").crop((22, 0, 363, 341)).resize((186, 186), Image.LANCZOS), 34)))
    cara = S.crop((502, 352, 645, 495)).resize((192, 192), Image.LANCZOS); mas = redondo(lamina("aprende").crop((10, 10, 330, 330)), 60); lo = svg(redondo(cara, 42))
    for p in ("banco/logo.svg", "alpine/escritorio/iconos/octopus.svg", "alpine/escritorio/iconos/octopus-barra.svg"): dejar(p, lo)
    for p in ("banco/mascota.svg", "alpine/escritorio/iconos/octo-mascota.svg"): dejar(p, svg(mas))
    sys.exit(viejo)
