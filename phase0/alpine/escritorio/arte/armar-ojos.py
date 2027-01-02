#!/usr/bin/env python3
"""Los ojos abiertos del pulpo de Brazos: el ojo de la lámina «archivos» de Nicolás (el que parpadea en el instalador), puesto en la cuenca del pulpo que duerme.
Deja phase0/panel/www/brazos-ojo1.webp y brazos-ojo2.webp, sin pupila (se mueve aparte). El dibujo del pulpo no se toca: cerrados, se ve tal cual. Uso: armar-ojos.py"""
import importlib.util, io, base64, os
import cv2, numpy as np
from PIL import Image
A = os.path.dirname(os.path.abspath(__file__)); W = A + "/../../../panel/www/"
s = importlib.util.spec_from_file_location("octo", A + "/armar-octo.py"); octo = importlib.util.module_from_spec(s); s.loader.exec_module(octo)
lam = np.array(Image.open(io.BytesIO(base64.b64decode(octo.vivo("archivos")["f"].split(",")[1]))).convert("RGB")); pul = np.array(Image.open(W + "brazos-pulpo.webp").convert("RGB"))
K = 2                                                     # al doble, para pantallas grandes
def ojo(n, caja, src, dst, tapar, esfuma):
    """caja: recorte del pulpo. src: elipse de la lámina (centro y radios). dst: dónde va, dentro del recorte. tapar: renglones del ojo cerrado que se salen de la cuenca."""
    x, y, w, h = caja; f = pul[y:y + h, x:x + w].copy(); m = np.zeros((h, w), np.uint8)
    for a, b, g in tapar: cv2.line(m, a, b, 255, g)
    f = cv2.inpaint(f, m, 4, cv2.INPAINT_TELEA); f = cv2.resize(f, (w * K, h * K), interpolation=cv2.INTER_CUBIC).astype(np.float32)
    (cx, cy, rx, ry), (dx, dy, qx, qy) = src, dst; fx, fy = qx * K / rx, qy * K / ry
    o = cv2.warpAffine(lam, np.float32([[fx, 0, dx * K - cx * fx], [0, fy, dy * K - cy * fy]]), (w * K, h * K), flags=cv2.INTER_CUBIC).astype(np.float32)
    e = np.zeros((h * K, w * K), np.float32); cv2.ellipse(e, (round(dx * K), round(dy * K)), (round(qx * K), round(qy * K)), 0, 0, 360, 1, -1); e = cv2.GaussianBlur(e, (0, 0), esfuma * K)[..., None]
    f = f * (1 - e) + o * e; al = np.zeros((h * K, w * K), np.float32); cv2.rectangle(al, (5 * K, 5 * K), (w * K - 5 * K, h * K - 5 * K), 1, -1); al = cv2.GaussianBlur(al, (0, 0), 1.6 * K)
    Image.fromarray(np.dstack([np.clip(f, 0, 255), al * 255]).astype(np.uint8), "RGBA").save(W + f"brazos-ojo{n}.webp", quality=92, method=6)
v = octo.vivo("archivos")["o"]; cx0, cy0 = v["caja"][0] - 30, v["caja"][1] - 30
ojo(1, (332, 144, 120, 112), (cx0 + 41, cy0 + 38.5, 24.5, 25), (53, 57, 44, 48), [((44, 54), (106, 82), 9), ((94, 64), (108, 84), 9)], 1.6)
ojo(2, (466, 172, 54, 72), (cx0 + 42.5, cy0 + 42, 16, 17), (27, 37, 12.5, 19), [((6, 36), (40, 32), 9)], 1.2)
b = Image.fromarray(pul).convert("RGBA")
for n, c in ((1, (332, 144, 120, 112)), (2, (466, 172, 54, 72))): i = Image.open(W + f"brazos-ojo{n}.webp").resize(c[2:], 3); b.alpha_composite(i, c[:2])
if os.environ.get("VER"): b.convert("RGB").crop((230, 60, 540, 320)).resize((1240, 1040), 3).save(os.environ["VER"])
