#!/usr/bin/env python3
"""El pulpo de la pantalla Brazos sale de octo-laminas.png (el último dibujo de Nicolás, el único con los ocho brazos a la vista). No se dibuja nada nuevo: se marca cuál es cada brazo.
Deja en panel/www: brazos-pulpo.webp (la lámina al doble, sin el tilde) y brazos-mapa.png (rojo = número de brazo x 25, verde = a qué altura del brazo, azul = cuánto le toca). Uso: armar-brazos.py [MUESTRA.png]"""
import os, sys, cv2, numpy as np
A = os.path.dirname(os.path.abspath(__file__)); W = os.path.join(A, "../../../panel/www"); K = 2
s = cv2.imread(A + "/octo-laminas.png")[683:1024, 1152:1536]
# por el medio de cada brazo, del cuerpo a la punta, en puntos de la lámina; y el medio ancho en la base y en la punta
B = {1: ([(166,158),(150,168),(134,173),(118,174),(103,167),(94,152),(90,133),(91,112),(89,96),(81,84),(67,79),(52,81),(40,90),(36,104),(40,117),(50,124),(59,120),(62,113)], 13, 3),
     5: ([(150,188),(133,195),(112,201),(95,193),(78,187),(60,190),(45,201),(36,218),(36,236),(44,253),(58,265),(74,271),(88,267)], 13, 8),
     7: ([(168,176),(152,198),(132,217),(110,238),(99,258),(98,280),(107,297),(125,308),(145,312),(163,306),(175,295),(180,283),(178,275)], 15, 3),
     3: ([(190,172),(186,198),(179,222),(166,246),(150,262),(140,275)], 15, 12),
     2: ([(224,162),(232,180),(244,195),(260,203),(277,202),(289,190),(293,172),(288,154),(283,138),(288,122),(300,111),(315,107),(330,111),(341,124),(343,137),(337,147),(328,150)], 13, 3),
     6: ([(268,229),(281,223),(295,214),(312,210),(330,215),(345,230),(355,248),(357,265),(352,281)], 10, 3),
     8: ([(217,172),(226,192),(238,214),(252,232),(266,243),(281,243),(297,237),(312,238),(326,247),(337,262),(340,278),(334,294),(321,303),(307,302),(299,293),(298,285)], 13, 3),
     4: ([(203,176),(208,204),(215,230),(230,255),(248,270),(266,274),(281,264)], 15, 11)}
h, w = s.shape[:2]; ch = np.zeros((h, w), np.uint8); cv2.circle(ch, (312, 52), 72, 255, -1); b_, g_, r_ = [s[..., k].astype(int) for k in range(3)]; ch[cv2.dilate(((r_ > g_ + 8) | (s.max(2) < 38)).astype(np.uint8), np.ones((5, 5))) > 0] = 0; cv2.circle(ch, (312, 52), 48, 255, -1)      # el tilde y su brillo, sin tocar el brazo
f = cv2.resize(cv2.inpaint(cv2.resize(s, (w // 4, h // 4), interpolation=cv2.INTER_AREA), cv2.dilate(cv2.resize(ch, (w // 4, h // 4), interpolation=cv2.INTER_NEAREST), np.ones((3, 3))), 6, cv2.INPAINT_TELEA), (w, h), interpolation=cv2.INTER_CUBIC)
k = cv2.GaussianBlur(ch, (0, 0), 2).astype(np.float32)[..., None] / 255; f = f.astype(np.float32); s = (s * (1 - k) + f * k).astype(np.uint8)
yy, xx = np.mgrid[0:h, 0:w].astype(np.float32); mejor = np.full((h, w), 9.0, np.float32); quien = np.zeros((h, w), np.uint8); alto = np.zeros((h, w), np.float32)
for n, (p, a0, a1) in B.items():
    p = np.array(p, np.float32); t = [0]
    for i in range(1, len(p)): t.append(t[-1] + float(np.hypot(*(p[i] - p[i - 1]))))
    q = np.linspace(0, t[-1], int(t[-1] * 2)); X, Y = np.interp(q, t, p[:, 0]), np.interp(q, t, p[:, 1]); X = cv2.GaussianBlur(X.astype(np.float32).reshape(-1, 1), (1, 0), 5, sigmaY=5).ravel(); Y = cv2.GaussianBlur(Y.astype(np.float32).reshape(-1, 1), (1, 0), 5, sigmaY=5).ravel()
    for i in range(0, len(q)):
        u = q[i] / t[-1]; r = a0 + (a1 - a0) * u ** 1.3; x0, x1, y0, y1 = int(max(0, X[i] - r - 3)), int(min(w, X[i] + r + 4)), int(max(0, Y[i] - r - 3)), int(min(h, Y[i] + r + 4))
        d = np.hypot(xx[y0:y1, x0:x1] - X[i], yy[y0:y1, x0:x1] - Y[i]) / r; z = mejor[y0:y1, x0:x1]; m = d < z; z[m] = d[m]; quien[y0:y1, x0:x1][m] = n; alto[y0:y1, x0:x1][m] = u
c = s.astype(np.float32); az, ve, ro = c[..., 0], c[..., 1], c[..., 2]; carne = np.clip((ro - ve * .92 + 2) / 8, 0, 1) * np.clip((c.max(2) - 26) / 34, 0, 1); carne = np.maximum(carne, ((mejor < .97) & (c.min(2) > 95)))            # morado del pulpo, o una ventosa; el contorno negro queda negro
fuerza = np.clip((1.3 - mejor) / .25, 0, 1) * cv2.GaussianBlur(carne.astype(np.float32), (0, 0), .7); fuerza *= np.clip((alto - .02) / .12, 0, 1)      # nace de a poco del cuerpo
G = lambda v, i=cv2.INTER_LANCZOS4: cv2.resize(v, None, fx=K, fy=K, interpolation=i)
g = G(s); g = np.clip(cv2.addWeighted(g, 1.35, cv2.GaussianBlur(g, (0, 0), 1.6), -.35, 0), 0, 255).astype(np.uint8); cv2.imwrite(W + "/brazos-pulpo.webp", g, [cv2.IMWRITE_WEBP_QUALITY, 88])
m = np.dstack([G((fuerza * 255).astype(np.uint8), cv2.INTER_LINEAR), G((alto * 255).astype(np.uint8), cv2.INTER_NEAREST), G((quien * 25).astype(np.uint8), cv2.INTER_NEAREST)]); m[m[..., 0] < 8] = 0; cv2.imwrite(W + "/brazos-mapa.png", m, [cv2.IMWRITE_PNG_COMPRESSION, 9])
if len(sys.argv) > 1:
    C = np.array([[0, 0, 0], [80, 80, 255], [80, 255, 80], [255, 120, 60], [60, 220, 255], [255, 80, 220], [255, 255, 80], [120, 180, 255], [200, 120, 255]], np.float32); a = (m[..., 0:1] / 255.0); cv2.imwrite(sys.argv[1], (g * (1 - a * .6) + C[m[..., 2] // 25] * a * .6).astype(np.uint8))
