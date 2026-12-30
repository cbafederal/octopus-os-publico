#!/usr/bin/env python3
"""Instalador en disco (octo-instalar) en QEMU: cancelar no toca nada, instala sobre un disco GPT usado, arranca sin
pendrive por BIOS y UEFI, conserva cambios entre reinicios, actualiza sin perder datos y arranca limpio.
Requiere build-alpine.sh hecho, qemu, ovmf y cpio. Uso: tests/qemu-instalar/run.py"""
import gzip, hashlib, os, re, shutil, socket, subprocess, sys, time
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../.."))
T = "/tmp/octo-qemu-instalar"; ISO = "out-alpine/octopus-alpine-x86_64.iso"; D = T + "/disco.img"
shutil.rmtree(T, ignore_errors=True); os.makedirs(T + "/x"); mal = 0
def ok(t, c):
    global mal; mal += not c; print(("  OK    " if c else "  FALLA ") + t, flush=True)
USB = ["-drive", f"if=none,id=u,format=raw,file={ISO},snapshot=on", "-device", "qemu-xhci", "-device", "usb-storage,drive=u"]
DISCO = ["-drive", f"if=none,id=h,format=raw,file={D}", "-device", "ahci,id=ah", "-device", "ide-hd,drive=h,bus=ah.0"]
n = 0
def qemu(extra, append=None, prueba=None):
    global n; n += 1; s = f"{T}/s{n}"
    a = ["qemu-system-x86_64", "-m", "2048", "-smp", "2", "-display", "none", "-vga", "std", "-no-reboot", "-serial", f"unix:{s},server=on,wait=on"]
    if append is not None:
        ini = "out-alpine/base/initrd.xz"
        if prueba:
            open(T + "/x/prueba.sh", "w").write("#!/bin/sh\nexport PATH=/octopus/bin:/usr/sbin:/usr/bin:/sbin:/bin\nsleep 3\n" + prueba + "\nsync; echo PR_FIN\n")
            os.chmod(T + "/x/prueba.sh", 0o755)
            c = subprocess.run(["cpio", "-o", "-H", "newc", "--quiet"], input=b"prueba.sh\n", cwd=T + "/x", stdout=subprocess.PIPE).stdout
            open(T + "/ini", "wb").write(open(ini, "rb").read() + gzip.compress(c)); ini = T + "/ini"
        a += ["-kernel", "out-alpine/base/vmlinuz", "-initrd", ini, "-append", "console=ttyS0 loglevel=3 " + append]
    p = subprocess.Popen(a + extra, stderr=subprocess.DEVNULL)
    while not os.path.exists(s): time.sleep(0.1)
    k = socket.socket(socket.AF_UNIX); k.connect(s); k.settimeout(1)
    return p, k, bytearray()
def esperar(q, texto, seg=400):
    p, k, b = q; fin = time.time() + seg
    while time.time() < fin:
        if texto.encode() in b:
            i = b.index(texto.encode()) + len(texto.encode()); r = bytes(b[:i]).decode("utf8", "replace"); del b[:i]; return r
        try:
            d = k.recv(65536)
            if not d: break
            b += d; open(T + "/serie.log", "ab").write(d)
        except socket.timeout: pass
    return None
def decir(q, t): time.sleep(0.5); q[1].sendall((t + "\n").encode())
def cortar(q): q[0].kill(); q[0].wait()
def terminar(q, seg=60):
    try: q[0].wait(seg); return True
    except subprocess.TimeoutExpired: cortar(q); return False
def cabeza(): return hashlib.sha256(open(D, "rb").read(64 << 20)).hexdigest()

with open(D, "wb") as f: f.truncate(24 << 30)          # disco "con Windows": GPT y datos
subprocess.run(["/usr/sbin/sfdisk", "-q", D], input=b"label: gpt\nsize=100M,type=U\nsize=10G,name=Windows\n", check=True)
with open(D, "r+b") as f: f.seek(2 << 20); f.write(os.urandom(8 << 20))
h = cabeza()
print("Cancelar")
q = qemu(USB + DISCO, "octopus.instalar=ttyS0"); r = esperar(q, "cancelar: "); ok("lista el disco interno y no el pendrive", bool(r) and "sdb" not in r.split("nombre del disco")[0] or bool(r) and len(re.findall(r"\(sd\w\)", r)) == 1)
disco = re.search(r"\((sd\w)\)", r or "(sdx)").group(1)
decir(q, disco); esperar(q, f"BORRAR {disco}: "); decir(q, "si"); ok("sin la frase exacta, cancela", bool(esperar(q, "No se instaló", 20))); cortar(q)
ok("cancelar no tocó el disco", cabeza() == h)
print("Instalar")
q = qemu(USB + DISCO, "octopus.instalar=ttyS0"); esperar(q, "cancelar: "); decir(q, disco); esperar(q, f"BORRAR {disco}: "); decir(q, f"BORRAR {disco}")
r = esperar(q, "Enter para", 900) or ""; ok("instala", "LISTO" in r)
if "LISTO" not in r: print(r[-1500:]); sys.exit(1)
decir(q, ""); ok("apaga al terminar", terminar(q))
print("Arranque sin pendrive")
q = qemu(DISCO); ok("BIOS", bool(esperar(q, "OCTOPUS_READY"))); cortar(q)
shutil.copy("/usr/share/OVMF/OVMF_VARS_4M.fd", T + "/v.fd")
q = qemu(DISCO + ["-drive", "if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd", "-drive", f"if=pflash,format=raw,file={T}/v.fd"])
ok("UEFI", bool(esperar(q, "OCTOPUS_READY"))); cortar(q)
print("Persistencia")
def correr(extra, append, s):
    q = qemu(extra, append, s); r = esperar(q, "PR_FIN\r\n") or ""; cortar(q); return r
r = correr(DISCO, "", """grep ' / overlay' /proc/mounts; [ -e /run/octopus/instalado ] && echo PR_INST; cat /run/octopus/persist.txt
[ -d /data/octopus ] && echo PR_DATA; grep -q swap /proc/swaps && echo PR_SWAP; echo hola > /home/persona/nota.txt; echo clave > /data/octopus/prueba.txt; echo x > /etc/octopus/cambio""")
ok("la raíz queda en OCTOSISTEMA", "PR_INST" in r); ok("OCTOPUS usa /data persistente", "PR_DATA" in r and "disco=interno" in r); ok("memoria de intercambio activa", "PR_SWAP" in r)
VER = "cat /home/persona/nota.txt; cat /data/octopus/prueba.txt; [ -e /etc/octopus/cambio ] && echo PR_CAMBIO || echo PR_SIN; cat /etc/octopus/version"
r = correr(DISCO, "", VER); ok("los cambios siguen después de un corte y reinicio", "hola" in r and "clave" in r and "PR_CAMBIO" in r)
r = correr(DISCO, "octopus.limpio", VER); ok("arranque limpio: no usa los cambios", "PR_SIN" in r and "hola" not in r)
print("Actualizar")
q = qemu(USB + DISCO, "octopus.instalar=ttyS0"); esperar(q, "cancelar: "); decir(q, disco); ok("detecta el OCTOPUS instalado", bool(esperar(q, "de cero): ", 60))); decir(q, "ACTUALIZAR")
ok("actualiza", "LISTO" in (esperar(q, "Enter para", 900) or "")); decir(q, ""); terminar(q)
r = correr(DISCO, "", VER + "; echo 0.0.1 > /etc/octopus/vieja; mount | grep -c OCTO"); ok("conserva los datos al actualizar", "hola" in r and "clave" in r)
# simular que la versión guardada es otra: el sistema vuelve limpio y los datos quedan
off = 8388608 * 512; lo = T + "/p3.img"
subprocess.run(["dd", f"if={D}", f"of={lo}", "bs=1M", f"skip={off >> 20}", "conv=sparse"], stderr=subprocess.DEVNULL)
open(T + "/ver", "w").write("0.0.1\n"); subprocess.run(["/usr/sbin/e2fsck", "-fy", lo], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
subprocess.run(["/usr/sbin/debugfs", "-w", "-R", "rm version", lo], stderr=subprocess.DEVNULL); subprocess.run(["/usr/sbin/debugfs", "-w", "-R", f"write {T}/ver version", lo], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
subprocess.run(["dd", f"if={lo}", f"of={D}", "bs=1M", f"seek={off >> 20}", "conv=sparse,notrunc"], stderr=subprocess.DEVNULL)
r = correr(DISCO, "", VER); ok("versión nueva: sistema limpio con tus datos", "hola" in r and "clave" in r and "PR_SIN" in r)
print("Pendrive (OCTODATA)")
P = T + "/pendrive.img"; shutil.copy(ISO, P); os.truncate(P, 4 << 30)
PEN = ["-drive", f"if=none,id=u,format=raw,file={P}", "-device", "qemu-xhci", "-device", "usb-storage,drive=u"]
correr(PEN, "", "octo-persist crear; echo clave > /data/octopus/prueba.txt")
r = correr(PEN, "", "cat /run/octopus/persist.txt /data/octopus/prueba.txt"); ok("el pendrive guarda entre reinicios", "estado=montado" in r and "clave" in r)
q = qemu(PEN + DISCO, "octopus.instalar=ttyS0"); esperar(q, "cancelar: "); decir(q, disco); esperar(q, "de cero): "); decir(q, "BORRAR"); esperar(q, f"BORRAR {disco}: "); decir(q, f"BORRAR {disco}")
r = esperar(q, "Enter para", 900) or ""; ok("reinstalar de cero trae la configuración del pendrive", "Traje tu" in r and "LISTO" in r); decir(q, ""); terminar(q)
r = correr(DISCO, "", VER); ok("la configuración del pendrive quedó en el disco y lo viejo se borró", "clave" in r and "hola" not in r)
sys.exit(1 if mal else 0)
