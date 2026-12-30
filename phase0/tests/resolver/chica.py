#!/usr/bin/env python3
"""Requisito de Nicolás: el sistema completo en una notebook con Celeron, 4 GB de RAM y 16 GB de disco. Instala en un disco de 15,6 GB (lo que trae de verdad una eMMC «de 16»), con 4 GB y un
procesador de 64 bits básico (sin SSE4 ni AVX: peor que cualquier Celeron), y mide. La VELOCIDAD no se mide acá: QEMU va sin aceleración.
Requiere build-alpine.sh y el repositorio local con impresión y LibreOffice (repo.sh). Uso: chica.py REPO"""
import gzip, os, re, shutil, socket, subprocess, sys, time
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../..")); REPO = sys.argv[1]
T = "/tmp/octo-qemu-chica"; ISO = "out-alpine/octopus-alpine-x86_64.iso"; D = T + "/disco.img"; shutil.rmtree(T, ignore_errors=True); os.makedirs(T + "/x"); mal = n = 0
def ok(t, c, d=""):
    global mal; mal += not c; print(("  OK    " if c else "  FALLA ") + t + ("" if c else "\n" + str(d)[-1800:]), flush=True)
USB = ["-drive", f"if=none,id=u,format=raw,file={ISO},snapshot=on", "-device", "qemu-xhci", "-device", "usb-storage,drive=u"]; DISCO = ["-drive", f"if=none,id=h,format=raw,file={D}", "-device", "ahci,id=ah", "-device", "ide-hd,drive=h,bus=ah.0"]
def qemu(extra, append=None, prueba=None):
    global n; n += 1; s = f"{T}/s{n}"; a = ["qemu-system-x86_64", "-m", "4096", "-smp", "2", "-cpu", "qemu64", "-display", "none", "-vga", "std", "-no-reboot", "-serial", f"unix:{s},server=on,wait=on", "-monitor", f"unix:{T}/m{n},server=on,wait=off"]
    if append is not None:
        ini = "out-alpine/base/initrd.xz"
        if prueba:
            open(T + "/x/prueba.sh", "w").write("#!/bin/sh\nexport PATH=/octopus/bin:/usr/sbin:/usr/bin:/sbin:/bin\nsleep 3\n" + prueba + "\nsync; echo PR_FIN\n"); os.chmod(T + "/x/prueba.sh", 0o755)
            c = subprocess.run(["cpio", "-o", "-H", "newc", "--quiet"], input=b"prueba.sh\n", cwd=T + "/x", stdout=subprocess.PIPE).stdout; open(T + "/ini", "wb").write(open(ini, "rb").read() + gzip.compress(c)); ini = T + "/ini"
        a += ["-kernel", "out-alpine/base/vmlinuz", "-initrd", ini, "-append", "console=ttyS0 loglevel=3 " + append]
    p = subprocess.Popen(a + extra, stderr=subprocess.DEVNULL)
    while not os.path.exists(s): time.sleep(.1)
    k = socket.socket(socket.AF_UNIX); k.connect(s); k.settimeout(1); return p, k, bytearray(), f"{T}/m{n}"
def esperar(q, texto, seg=600):
    p, k, b, m = q; fin = time.time() + seg; foto = 0
    while time.time() < fin:
        if texto.encode() in b: i = b.index(texto.encode()) + len(texto.encode()); r = bytes(b[:i]).decode("utf8", "replace"); del b[:i]; return r.replace("\r", "")
        if b"FOTO_YA" in b and not foto: foto = 1; c = socket.socket(socket.AF_UNIX); c.connect(m); c.sendall(f"screendump {T}/foto.ppm\n".encode()); time.sleep(2); c.close()
        try:
            d = k.recv(65536)
            if not d: break
            b += d; open(T + "/serie.log", "ab").write(d)
        except socket.timeout: pass
    return None
def decir(q, t): time.sleep(.5); q[1].sendall((t + "\n").encode())
w = subprocess.Popen([sys.executable, "-m", "http.server", "8090", "--bind", "127.0.0.1"], cwd=REPO, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
try:
    with open(D, "wb") as f: f.truncate(15_634_268_160)
    q = qemu(USB + DISCO, "octopus.instalar=ttyS0"); r = esperar(q, "cancelar: ") or ""; d = (re.search(r"\((\w+)\)", r) or [0, "sdb"])[1]; decir(q, d); esperar(q, f"BORRAR {d}: "); decir(q, f"BORRAR {d}")
    r = esperar(q, "Enter para", 1800) or ""; ok("instala en un disco de 16 GB", "LISTO" in r, r); decir(q, ""); time.sleep(12); q[0].kill(); q[0].wait()
    q = qemu(DISCO, "", """
i=0; while ! pidof waybar >/dev/null && [ $i -lt 120 ]; do sleep 1; i=$((i+1)); done; sleep 10
echo "M_ESCRITORIO $(free -m | awk '/^Mem/ {print $3, $7}')"; echo "M_DISCO $(df -m / | tail -1 | awk '{print $2, $4}')"; echo "M_ZRAM $(grep zram /proc/swaps)"
printf 'http://10.0.2.2:8090/main\\nhttp://10.0.2.2:8090/community\\n' > /etc/apk/repositories; i=0; while ! ip route | grep -q ^default && [ $i -lt 60 ]; do sleep 1; i=$((i+1)); done
su -s /bin/sh persona -c 'XDG_RUNTIME_DIR=/run/persona WAYLAND_DISPLAY=wayland-0 octo-ventana ia' >/tmp/v.log 2>&1 & i=0; while ! su -s /bin/sh persona -c "XDG_RUNTIME_DIR=/run/persona WAYLAND_DISPLAY=wayland-0 lswt" | grep -q octopus-ia && [ $i -lt 400 ]; do sleep 2; i=$((i+2)); done; sleep 60
echo "M_IA $(free -m | awk '/^Mem/ {print $3, $7}') $(pidof firefox | wc -w)"; echo FOTO_YA; sleep 6
octo-linux aplicar "apk add cups cups-filters brlaser"; echo "M_CUPS rc=$?"
octo-linux aplicar "apk add libreoffice-writer libreoffice-calc libreoffice-impress libreoffice-lang-es"; echo "M_OFFICE rc=$?"
echo 'hola;1' > /tmp/a.csv; cd /tmp; timeout 300 soffice --headless --convert-to xlsx a.csv >/tmp/so.log 2>&1; ls -la /tmp/a.xlsx && echo M_XLSX
/octopus/bin/octo-py estado; printf 'import numpy, openpyxl\\nprint("M_PY", numpy.arange(5).sum())' > /tmp/p.py; export OCTO_PY_CPU=120 OCTO_PY_TIEMPO=200; time octo-py probar /tmp/p.py; unset OCTO_PY_CPU OCTO_PY_TIEMPO        # sin aceleración todo tarda ~10 veces más: acá se mira que ande, no cuánto tarda
echo "M_FINAL $(free -m | awk '/^Mem/ {print $3, $7}') disco $(df -m / | tail -1 | awk '{print $4}')"; free -m""")
    r = esperar(q, "PR_FIN", 2400) or bytes(q[2]).decode("utf8", "replace"); q[0].kill(); q[0].wait(); N = lambda k: [int(x) for x in re.findall(r"\d+", (re.search(k + r" (.*)", r) or [0, ""])[1])]
    e, di, ia, f = N("M_ESCRITORIO"), N("M_DISCO"), N("M_IA"), N("M_FINAL"); print("  medidas:", {k: N(k) for k in ("M_ESCRITORIO", "M_DISCO", "M_IA", "M_FINAL")})
    ok("escritorio con más de 3 GB de RAM libres", len(e) == 2 and e[1] > 3000, r[:3000]); ok("quedan más de 9 GB de disco para el dueño", len(di) == 2 and di[1] > 9000, di); ok("memoria comprimida activa", "/dev/zram0" in r, r[:2000])
    ok("con OCTOPUS IA abierta quedan más de 2 GB", len(ia) == 3 and ia[2] and ia[1] > 2000, (ia, r[-3000:])); ok("impresión instalada", "M_CUPS rc=0" in r, r[-3000:]); ok("LibreOffice entra y anda", "M_OFFICE rc=0" in r and "M_XLSX" in r, r[-3000:]); ok("Python en la jaula con numpy en un procesador básico", "M_PY 10" in r, r[-1500:]); ok("con todo puesto quedan más de 7 GB de disco", f and f[-1] > 7000, f)
finally: w.kill()
print("TODO BIEN" if not mal else f"{mal} FALLAS"); sys.exit(bool(mal))
