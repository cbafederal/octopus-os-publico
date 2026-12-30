#!/usr/bin/env python3
"""Panel lateral dentro de la ISO de verdad, en QEMU: mouse y teclado reales, iwd real, permisos reales de "persona" y un punto de acceso
Wi-Fi simulado por el kernel (mac80211_hwsim). También mide la potencia, busca la clave en un pendrive de verdad y prueba que quede guardada.
Requiere build-alpine.sh hecho. Uso: tests/qemu-alpine/panel.py [CARPETA_CAPTURAS]"""
import json, os, socket, subprocess, sys, time
from PIL import Image, ImageOps
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../.."))
C = sys.argv[1] if len(sys.argv) > 1 else "/tmp/octo-panel-qemu"; os.makedirs(C + "/x", exist_ok=True); ISO = "out-alpine/octopus-alpine-x86_64.iso"; mal = 0; LOG = C + "/serie.log"
K = "gsk_" + "Ab3" * 17
open(C + "/x/prueba.sh", "w").write(f"""#!/bin/sh
export PATH=/octopus/bin:/usr/sbin:/usr/bin:/sbin:/bin
sleep 3; echo P_INICIO; modprobe mac80211_hwsim radios=2; sleep 3
set -- $(for d in /sys/class/net/*; do [ -d "$d/wireless" ] && echo "${{d##*/}}"; done)
iwctl device "$2" set-property Mode ap; iwctl ap "$2" start OctoPrueba clave12345; sleep 2; echo P_AP
echo "P_PERSONA $(id persona)"; echo "P_PERSIST $(octo-persist clave | sed 's/{K}/LA-CLAVE/')"
i=0; while [ $i -lt 200 ]; do i=$((i+1)); sleep 2; [ -f /run/octopus/potencia ] && [ -z "$po" ] && po=1 && echo "P_POTENCIA $(cat /run/octopus/potencia) $(readlink /run/persona/fondo.png)"
  n=$(iwctl station "$1" show 2>/dev/null | grep -c 'Connected network.*OctoPrueba'); ip=$(ip -4 addr show "$1" | awk '/inet /{{print $2}}'); [ "$n" = 1 ] && [ -n "$ip" ] && [ -z "$co" ] && co=1 && echo "P_CONECTADO $ip archivo=$(ls /var/lib/iwd | tr '\\n' ' ') registro=$(grep -rc clave12345 /run/octopus/registro.log)"
  [ -f /run/octopus/sesion/pedido ] && echo "P_PEDIDO $(cat /run/octopus/sesion/pedido)"; done
""")
os.chmod(C + "/x/prueba.sh", 0o755)
subprocess.run(f"cd {C}/x && echo prueba.sh | cpio -o -H newc --quiet | gzip > ../x.gz; cat out-alpine/base/initrd.xz ../x.gz 2>/dev/null >/dev/null; cat {os.getcwd()}/out-alpine/base/initrd.xz {C}/x.gz > {C}/initrd", shell=True)
PEN = C + "/pen.img"; open(PEN, "wb").truncate(64 << 20); subprocess.run(["mkfs.vfat", "-F", "32", PEN], capture_output=True, check=True); open(C + "/octopus.txt", "w").write("ia_clave=" + K + "\n"); subprocess.run(["mcopy", "-i", PEN, C + "/octopus.txt", "::octopus.txt"], check=True)


def ok(t, c, d=""):
    global mal; mal += not c; print(("  OK    " if c else "  FALLA ") + t + ("" if c else f"  [{str(d)[-400:]}]"), flush=True)


M = C + "/mon"; [os.unlink(x) for x in (M, M + "q", LOG) if os.path.exists(x)]
p = subprocess.Popen(["qemu-system-x86_64", "-m", "2300", "-smp", "2", "-display", "none", "-vga", "std", "-serial", f"file:{LOG}", "-device", "qemu-xhci", "-device", "usb-tablet", "-device", "usb-kbd", "-monitor", f"unix:{M},server=on,wait=off", "-qmp", f"unix:{M}q,server=on,wait=off",
    "-device", "intel-hda", "-device", "hda-duplex", "-kernel", "out-alpine/base/vmlinuz", "-initrd", C + "/initrd", "-append", "console=ttyS0 loglevel=3", "-drive", f"if=none,id=u,format=raw,file={ISO},snapshot=on", "-device", "usb-storage,drive=u",
    "-drive", f"if=none,id=k,format=raw,file={PEN}", "-device", "usb-storage,drive=k"], stderr=subprocess.DEVNULL)
while not (os.path.exists(M) and os.path.exists(M + "q")): time.sleep(.1)
s = socket.socket(socket.AF_UNIX); s.connect(M); j = socket.socket(socket.AF_UNIX); j.connect(M + "q"); j.sendall(b'{"execute":"qmp_capabilities"}\n')
serie = lambda: open(LOG, errors="replace").read() if os.path.exists(LOG) else ""
def linea(k): return next((l.strip() for l in serie().split("\n") if l.startswith(k)), "")
def hmp(t): s.sendall((t + "\n").encode()); time.sleep(.25)
def teclas(t):
    for c in t: hmp("sendkey " + c)
def foto(n): f = f"{C}/{n}.ppm"; hmp("screendump " + f); time.sleep(1); im = Image.open(f).convert("RGB"); im.save(f"{C}/{n}.png"); os.unlink(f); return im
def palabras(im):
    r = []; z = im.crop((0, 0, 360, im.height))
    for g in (ImageOps.invert(ImageOps.grayscale(z)), ImageOps.grayscale(z)):
        ImageOps.autocontrast(g.resize((z.width * 4, z.height * 4))).save(C + "/ocr.png"); t = subprocess.run(["tesseract", C + "/ocr.png", "-", "--psm", "11", "tsv"], capture_output=True, text=True).stdout
        r += [(c[11], (int(c[6]) + int(c[8]) // 2) // 4, (int(c[7]) + int(c[9]) // 2) // 4) for c in (l.split("\t") for l in t.splitlines()[1:]) if len(c) == 12 and c[11].strip()]
    return r
def hay(im, t): return [w for w in palabras(im) if t.lower() in w[0].lower()]
def clic(im, x, y):
    def ev(*e): j.sendall((json.dumps({"execute": "input-send-event", "arguments": {"events": list(e)}}) + "\n").encode()); time.sleep(.3)
    ev({"type": "abs", "data": {"axis": "x", "value": x * 32767 // im.width}}, {"type": "abs", "data": {"axis": "y", "value": y * 32767 // im.height}})
    for d in (True, False): ev({"type": "btn", "data": {"down": d, "button": "left"}})
    time.sleep(1.5)
def esperar(f, seg):
    fin = time.time() + seg
    while time.time() < fin:
        if f(): return True
        time.sleep(2)
    return False
try:
    ok("arranca", esperar(lambda: "P_AP" in serie(), 400), serie()); esperar(lambda: linea("P_PERSIST"), 60); ok("«persona» puede usar sonido, video y Wi-Fi", all(g in linea("P_PERSONA") for g in ("audio", "video", "netdev")), linea("P_PERSONA"))
    ok("encuentra la clave en un pendrive de verdad", esperar(lambda: linea("P_PERSIST"), 60) and "LA-CLAVE" in linea("P_PERSIST"), linea("P_PERSIST"))
    ok("mide la potencia: esta máquina sin placa de video queda liviana, con el atardecer de fondo", esperar(lambda: linea("P_POTENCIA"), 120) and "liviana" in linea("P_POTENCIA") and "atardecer" in linea("P_POTENCIA"), linea("P_POTENCIA"))
    time.sleep(45); foto("1-escritorio"); hmp("sendkey meta_l"); esperar(lambda: hay(foto("2-panel"), "Volumen"), 60); im = foto("2-panel"); w = hay(im, "Navegador"); ok("la tecla Super abre el panel", w)
    v = hay(im, "Volumen"); ok("hay sonido y no arranca mudo", v and im.getpixel((175, v[0][2]))[2] > 200, v); w = hay(im, "Wi-Fi"); ok("está el Wi-Fi", w)
    if w: clic(im, w[-1][1], w[-1][2])
    time.sleep(8); im = foto("3-redes"); w = hay(im, "OctoPrueba"); ok("ve la red, sin pedir contraseña de administrador", w)
    if w: clic(im, w[-1][1], w[-1][2])
    im = foto("4-clave"); teclas("clavemala9"); hmp("sendkey ret"); ok("clave mala: lo dice", esperar(lambda: hay(foto("5-mala"), "Revis"), 60)); teclas("clave12345"); hmp("sendkey ret")
    ok("con la clave buena y Enter conecta y recibe dirección", esperar(lambda: linea("P_CONECTADO"), 60), serie()); ok("la red queda recordada y la clave no va al registro", "OctoPrueba.psk" in linea("P_CONECTADO") and "registro=0" in linea("P_CONECTADO"), linea("P_CONECTADO"))
    time.sleep(4); im = foto("6-conectado"); ok("el panel muestra a qué red está conectado", any(w[1] > 215 for w in hay(im, "OctoPrueba"))); hmp("sendkey esc"); time.sleep(2); ok("Escape lo cierra", not hay(foto("7-cerrado"), "Buscar"))
    hmp("sendkey meta_l"); esperar(lambda: hay(foto("8-abre"), "Volumen"), 60); teclas("apaga"); time.sleep(1); hmp("sendkey esc"); time.sleep(1); im = foto("8-pie"); clic(im, 307, im.height - 95); im = foto("9-apagar"); w = hay(im, "Apagar?"); ok("apagar pide confirmación", w); clic(im, 307, im.height - 95); time.sleep(3); ok("un doble clic en apagar no apaga", "P_PEDIDO" not in serie() and hay(foto("10-sigue"), "computadora"))
finally: p.kill()
print("TODO BIEN" if not mal else f"{mal} FALLAS"); sys.exit(mal > 0)
