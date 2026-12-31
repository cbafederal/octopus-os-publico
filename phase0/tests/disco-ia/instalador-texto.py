#!/usr/bin/env python3
"""Si las ventanas del instalador fallan, tiene que pasar solo al modo texto y poder instalar. Rompe yad (la lista) o cage (todo) adentro de la máquina virtual y escribe en el teclado de verdad.
Uso: instalador-texto.py ISO CARPETA [yad|cage…]    Deja fotos .png de la pantalla. ISO sin cerebro, para que copie rápido."""
import gzip, os, re, socket, subprocess, sys, time
ISO = os.path.abspath(sys.argv[1]); T = os.path.abspath(sys.argv[2]); os.makedirs(T + "/x", exist_ok=True); mal = 0
subprocess.run(["xorriso", "-osirrox", "on", "-indev", ISO, "-extract", "/boot/vmlinuz", T + "/v", "-extract", "/boot/initrd.xz", T + "/i"], check=True, capture_output=True); os.chmod(T + "/i", 0o644)
ROMPE = {"yad": r'''printf '#!/bin/sh\ncase " $* " in *" --list "*) exit 255;; esac\nexec /usr/bin/yad.real "$@"\n' > /nuevo/yad.n; cp /nuevo/usr/bin/yad /nuevo/usr/bin/yad.real; cat /nuevo/yad.n > /nuevo/usr/bin/yad; rm /nuevo/yad.n''', "cage": r'''printf '#!/bin/sh\nexit 1\n' > /nuevo/usr/bin/cage'''}
init = open(os.path.dirname(os.path.abspath(__file__)) + "/../../alpine/init-initramfs").read()
for caso in sys.argv[3:] or ["yad", "cage"]:
    open(T + "/x/init", "w").write(init.replace("exec switch_root", ROMPE[caso] + "\nexec switch_root")); os.chmod(T + "/x/init", 0o755); c = subprocess.run(["cpio", "-o", "-H", "newc", "--quiet"], input=b"init\n", cwd=T + "/x", stdout=subprocess.PIPE).stdout
    b = open(T + "/i", "rb").read(); open(T + "/ini", "wb").write(b + b"\0" * (-len(b) % 4) + gzip.compress(c)); D = f"{T}/{caso}.img"; os.path.exists(D) and os.unlink(D); open(D, "wb").truncate(20 << 30)
    p = subprocess.Popen(["qemu-system-x86_64", "-accel", "tcg,thread=multi", "-cpu", "max", "-m", "2048", "-smp", "2", "-display", "none", "-vga", "std", "-no-reboot", "-serial", "null", "-monitor", f"unix:{T}/m,server=on,wait=off", "-kernel", T + "/v", "-initrd", T + "/ini", "-append", "quiet loglevel=3 octopus.instalar",
        "-drive", f"if=none,id=u,format=raw,file={ISO},snapshot=on", "-device", "qemu-xhci", "-device", "usb-storage,drive=u", "-device", "ahci,id=ah", "-drive", f"if=none,id=h,format=raw,file={D}", "-device", "ide-hd,drive=h,bus=ah.0"], stderr=subprocess.DEVNULL); time.sleep(2)
    m = socket.socket(socket.AF_UNIX); m.connect(T + "/m")
    def mon(x): m.sendall((x + "\n").encode()); time.sleep(.15)
    def foto(n): mon(f"screendump {T}/{caso}-{n}.ppm"); time.sleep(1); subprocess.run([sys.executable, "-c", f"from PIL import Image; Image.open('{T}/{caso}-{n}.ppm').save('{T}/{caso}-{n}.png')"])
    def teclas(t):
        for k in t: mon("sendkey " + {" ": "spc", "\n": "ret"}.get(k, ("shift-" + k.lower()) if k.isupper() else k))
    time.sleep(int(os.environ.get("ESPERA", "130"))); foto(1); teclas("sda\n"); time.sleep(4); teclas("BORRAR sda\n"); time.sleep(6); foto(2); fin = time.time() + int(os.environ.get("SEG", "1500")); tabla = False
    while time.time() < fin and not tabla and p.poll() is None:
        time.sleep(10); tabla = subprocess.run(f"blkid -p -O {8388608 * 512} {D}", shell=True, capture_output=True, text=True).stdout.count("OCTOSISTEMA") > 0
    time.sleep(25); foto(3); teclas("\n")
    try: p.wait(60)
    except subprocess.TimeoutExpired: p.kill()
    print(("  OK   " if tabla else "  MAL  ") + f"sin {caso}: pasó al modo texto e instaló", flush=True); mal += not tabla
sys.exit(mal > 0)
