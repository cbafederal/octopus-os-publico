#!/usr/bin/env python3
"""Instalador con ventanas en QEMU, manejado con el mouse como una persona: elige el disco, confirma, OCTO se come el sistema mientras se copia
de verdad (el avance sale del disco) y después el disco arranca solo. Los botones se buscan leyendo la pantalla (tesseract).
Requiere build-alpine.sh hecho. Uso: ventanas.py [CARPETA_CAPTURAS]"""
import json, os, socket, subprocess, sys, time
from PIL import Image, ImageOps
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../.."))
C = sys.argv[1] if len(sys.argv) > 1 else "/tmp/octo-ventanas"; os.makedirs(C, exist_ok=True); ISO = "out-alpine/octopus-alpine-x86_64.iso"; D = C + "/disco.img"; mal = 0
open(D, "wb").truncate(0); open(D, "r+b").truncate(24 << 30)
def ok(t, c):
    global mal; mal += not c; print(("  OK    " if c else "  FALLA ") + t, flush=True)
def abrir(extra):
    m = C + "/mon"; [os.unlink(x) for x in (m, m + "q") if os.path.exists(x)]
    p = subprocess.Popen(["qemu-system-x86_64", "-m", "2048", "-smp", "2", "-display", "none", "-vga", "std", "-device", "qemu-xhci", "-device", "usb-tablet", "-monitor", f"unix:{m},server=on,wait=off", "-qmp", f"unix:{m}q,server=on,wait=off",
                          "-drive", f"if=none,id=h,format=raw,file={D}", "-device", "ahci,id=ah", "-device", "ide-hd,drive=h,bus=ah.0", *extra], stderr=subprocess.DEVNULL)
    while not (os.path.exists(m) and os.path.exists(m + "q")): time.sleep(0.1)
    s = socket.socket(socket.AF_UNIX); s.connect(m); j = socket.socket(socket.AF_UNIX); j.connect(m + "q"); j.sendall(b'{"execute":"qmp_capabilities"}\n'); return p, s, j
def hmp(q, t): q[1].sendall((t + "\n").encode()); time.sleep(0.25)
def foto(q, n):
    f = f"{C}/{n}.ppm"; hmp(q, f"screendump {f}"); time.sleep(0.8); im = Image.open(f).convert("RGB"); im.save(f"{C}/{n}.png"); os.unlink(f); return im
def palabras(im):
    r = []
    for g in (ImageOps.grayscale(im), ImageOps.invert(ImageOps.grayscale(im))):
        g.resize((im.width * 2, im.height * 2)).save(C + "/ocr.png"); t = subprocess.run(["tesseract", C + "/ocr.png", "-", "--psm", "11", "tsv"], capture_output=True, text=True).stdout
        r += [(c[11], (int(c[6]) + int(c[8]) // 2) // 2, (int(c[7]) + int(c[9]) // 2) // 2) for c in (l.split("\t") for l in t.splitlines()[1:]) if len(c) == 12 and c[11].strip()]
    return r
def esperar(q, clave, seg, n):
    fin = time.time() + seg
    while time.time() < fin:
        im = foto(q, n); p = [w for w in palabras(im) if clave.lower() in w[0].lower()]
        if p: return im, p
        time.sleep(2)
    return foto(q, n), []
def clic(q, im, x, y):                                      # posición absoluta, como una pantalla táctil
    def ev(*e): q[2].sendall((json.dumps({"execute": "input-send-event", "arguments": {"events": list(e)}}) + "\n").encode()); time.sleep(0.3)
    ev({"type": "abs", "data": {"axis": "x", "value": x * 32767 // im.width}}, {"type": "abs", "data": {"axis": "y", "value": y * 32767 // im.height}})
    for d in (True, False): ev({"type": "btn", "data": {"down": d, "button": "left"}})
    time.sleep(1)
q = abrir(["-kernel", "out-alpine/base/vmlinuz", "-initrd", "out-alpine/base/initrd.xz", "-append", "loglevel=3 octopus.instalar", "-no-reboot", "-drive", f"if=none,id=u,format=raw,file={ISO},snapshot=on", "-device", "usb-storage,drive=u"])
im, p = esperar(q, "Siguiente", 150, "1-disco"); ok("abre con ventanas y muestra los discos", bool(p))
if not p: q[0].kill(); sys.exit(1)
b = p[-1]; clic(q, im, b[1], b[2])                       # con un solo disco ya viene marcado
im, p = esperar(q, "Resumen", 40, "3-resumen"); t = " ".join(w[0] for w in palabras(im)); ok("resumen: avisa que borra todo", "TODO" in t and "deshacer" in t)
b = [w for w in palabras(im) if w[0].lower().startswith("instalar") and w[2] > im.height // 2]; ok("botón Borrar e instalar", bool(b))
if b: clic(q, im, b[-1][1], b[-1][2])
im, p = esperar(q, "Comiéndome", 200, "4-comiendo"); ok("OCTO se come el sistema mientras copia", bool(p)); vistos = []
for i in range(400):
    im = foto(q, "avance"); w = palabras(im); t = " ".join(x[0] for x in w); pc = [x[0] for x in w if x[0].endswith("%") and x[0][:-1].isdigit()]
    if pc and (not vistos or vistos[-1] != pc[0]): vistos.append(pc[0]); im.save(f"{C}/5-avance-{len(vistos):02d}.png")
    if "Apagar" in t or "Reiniciar" in t: break
    time.sleep(1)
im.save(C + "/6-final.png"); ok("termina bien", "Apagar" in t and "pendrive" in t and "FALL" not in t); ok(f"el avance fue subiendo ({len(vistos)} valores: {' '.join(vistos[:12])}…)", len(vistos) >= 4)
b = [w for w in palabras(im) if "Apagar" in w[0]]
if b: clic(q, im, b[-1][1], b[-1][2])
try: q[0].wait(90); ok("se apaga", True)
except subprocess.TimeoutExpired: q[0].kill(); ok("se apaga", False)
q = abrir(["-boot", "c"]); im, p = esperar(q, "Inicio", 240, "7-desde-el-disco"); ok("el disco arranca solo, por BIOS y sin pendrive, hasta el escritorio", bool(p)); time.sleep(8); foto(q, "7-desde-el-disco"); q[0].kill()
os.unlink(D); print("TODO BIEN" if not mal else f"{mal} FALLAS"); sys.exit(1 if mal else 0)
