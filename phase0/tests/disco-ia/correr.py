#!/usr/bin/env python3
"""OCTOPUS instalado en el disco: arranca SIN pendrive y corre un guion adentro, por la salida serie. QEMU sin KVM.
  correr.py instalar ISO DISCO.img [GB]              instala en modo texto sobre un disco con una tabla GPT y datos viejos
  correr.py armar ISO DISCO.img [GB]                 deja el disco igual que octo-instalar, pero desde acá (sin KVM, el instalador tarda media hora en comprobar 2 GB)
  correr.py adentro ISO DISCO.img GUION.sh [SEG] [CORTE]    arranca del disco con el núcleo de la ISO, corre GUION; con CORTE mata la máquina (sin apagar) al leer ese texto
Variables: MEM (4096), CPU (max), EXTRA (más argumentos de QEMU), APPEND. Sale 0 si llegó a PR_FIN o a CORTE."""
import gzip, os, re, shlex, socket, subprocess, sys, tempfile, time
que, ISO, D = sys.argv[1:4]; T = tempfile.mkdtemp(prefix="octo-disco-"); APP = os.environ.get("APPEND", "")
subprocess.run(["xorriso", "-osirrox", "on", "-indev", ISO, "-extract", "/boot/vmlinuz", T + "/v", "-extract", "/boot/initrd.xz", T + "/i"], check=True, capture_output=True); os.chmod(T + "/i", 0o644)
def qemu(extra, append, guion=None):
    if guion:
        os.makedirs(T + "/x", exist_ok=True); open(T + "/x/prueba.sh", "w").write("#!/bin/sh\nexport PATH=/octopus/bin:/usr/sbin:/usr/bin:/sbin:/bin LANG=C.UTF-8\nrm -f /etc/octopus/prueba.sh\n" + open(guion).read() + "\nsync; echo PR_FIN\n"); os.chmod(T + "/x/prueba.sh", 0o755)
        c = subprocess.run(["cpio", "-o", "-H", "newc", "--quiet"], input=b"prueba.sh\n", cwd=T + "/x", stdout=subprocess.PIPE).stdout; b = open(T + "/i", "rb").read(); open(T + "/ini", "wb").write(b + b"\0" * (-len(b) % 4) + gzip.compress(c))
    a = ["qemu-system-x86_64", "-accel", "tcg,thread=multi,tb-size=1024", "-cpu", os.environ.get("CPU", "max"), "-m", os.environ.get("MEM", "4096"), "-smp", "2", "-display", "none", "-vga", "std", "-no-reboot", "-serial", f"unix:{T}/s,server=on,wait=on", "-monitor", f"unix:{D}.mon,server=on,wait=off",
         "-kernel", T + "/v", "-initrd", T + ("/ini" if guion else "/i"), "-append", "console=ttyS0 loglevel=3 " + append, "-device", "ahci,id=ah", "-drive", f"if=none,id=h,format=raw,file={D}", "-device", "ide-hd,drive=h,bus=ah.0"]
    p = subprocess.Popen(a + extra + shlex.split(os.environ.get("EXTRA", ""))); t = time.time()
    while not os.path.exists(T + "/s"): time.sleep(.1)
    k = socket.socket(socket.AF_UNIX); k.connect(T + "/s"); k.settimeout(1); return p, k, bytearray(), t
def esperar(q, *textos, seg=900):
    p, k, b, t = q; fin = time.time() + seg
    while time.time() < fin:
        for x in textos:
            if x.encode() in b: i = b.index(x.encode()) + len(x.encode()); r = bytes(b[:i]).decode("utf8", "replace"); del b[:i]; return r
        try:
            d = k.recv(65536)
            if not d: return None
            b += d; sys.stdout.write(d.decode("utf8", "replace")); sys.stdout.flush()
        except socket.timeout: pass
def decir(q, s): time.sleep(.5); q[1].sendall((s + "\n").encode())
if que == "instalar":
    if os.path.exists(D): os.unlink(D)
    open(D, "wb").truncate(int(sys.argv[4] if len(sys.argv) > 4 else 40) << 30); subprocess.run(["/usr/sbin/sfdisk", "-q", D], input=b"label: gpt\nsize=100M,type=U\nsize=10G,name=Windows\n", check=True)
    q = qemu(["-drive", f"if=none,id=u,format=raw,file={ISO},snapshot=on", "-device", "qemu-xhci", "-device", "usb-storage,drive=u"], "octopus.instalar=ttyS0")
    d = re.search(r"\((sd\w)\)", esperar(q, "cancelar: ") or "")[1]; decir(q, d); esperar(q, f"BORRAR {d}: "); decir(q, f"BORRAR {d}"); r = esperar(q, "Enter para", seg=1800) or ""; decir(q, "")
    try: q[0].wait(90)
    except subprocess.TimeoutExpired: q[0].kill()
    sys.exit("LISTO" not in r)
if que == "armar":
    if os.path.exists(D): os.unlink(D)
    subprocess.run(["cp", "--sparse=always", ISO, D], check=True); t = int(sys.argv[4] if len(sys.argv) > 4 else 40) << 30; os.truncate(D, t); INI = 8388608; n = t // 512 - INI - 2048
    with open(D, "r+b") as f: f.seek(478); f.write(bytes(32))
    subprocess.run(["/usr/sbin/sfdisk", "-q", "--append", "--force", "--wipe", "never", D], input=f"start={INI}, size={n}, type=83\n".encode(), check=True)
    os.makedirs(T + "/r/arriba"); os.makedirs(T + "/r/trabajo"); subprocess.run(["mkfs.ext4", "-F", "-q", "-b", "4096", "-L", "OCTOSISTEMA", "-d", T + "/r", "-E", f"offset={INI * 512}", D, str(n // 8) ], check=True); sys.exit(0)
q = qemu([], APP, sys.argv[4]); corte = sys.argv[6] if len(sys.argv) > 6 else "PR_FIN"
r = esperar(q, corte, "PR_FIN\r", seg=int(sys.argv[5]) if len(sys.argv) > 5 else 1800); q[0].kill(); q[0].wait(); print(f"\n[{time.time() - q[3]:.0f} s]"); sys.exit(r is None)
