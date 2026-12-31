"""Pendrives: detectar uno falso, y a cuáles nunca se los vacía. Sin root y sin aparatos. Uso: probar.py"""
import os, sys, tempfile
T = tempfile.mkdtemp(); os.environ.update(OCTO_SYS_BLOCK=T + "/block"); sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "common")); import octo_pendrives as P
MB = P.MB; mal = 0
def ok(q, si):
    global mal; print(("ok   " if si else "MAL  ") + q); mal += not si
class Falso:
    def __init__(s, real, modo): s.r, s.m, s.d = real, modo, {}
    def e(s, p, b):
        if p >= s.r:
            if s.m == "pierde": return
            if s.m == "error": raise OSError(5, "x")
            p %= s.r
        s.d[p] = b
    def l(s, p, t): return s.d.get(p % s.r if s.m == "vuelta" else p, bytes(t))
for dice, real, modo in ((8000, 8000, ""), (3700, 3700, ""), (64000, 8192, "vuelta"), (128000, 16384, "vuelta"), (2000000, 32768, "vuelta"), (64000, 7450, "pierde"), (4000, 2000, "error"), (500, 256, "vuelta")):
    f = Falso(real * MB, modo); r = P.probar(f.e, f.l, dice * MB); ok(f"dice {dice} MB y tiene {real} ({modo or 'verdadero'}): " + ("sirve" if r else "no sirve"), r == (dice == real))
def disco(n, usb=1, rem="1", mb=8000, ro="0", hold=False):
    b = f"{T}/pci/{'usb1/' if usb else 'ata1/'}{n}"; os.makedirs(b + "/device"); os.makedirs(b + "/holders"); os.makedirs(T + "/block", exist_ok=True); os.symlink(b, f"{T}/block/{n}")
    for k, v in (("removable", rem), ("ro", ro), ("size", str(mb * 2048))): open(f"{b}/{k}", "w").write(v)
    if hold: os.makedirs(b + "/holders/dm-0")
disco("sda"); disco("sdb"); disco("sdc", usb=0, rem="1"); disco("sdd", rem="0"); disco("sde", ro="1"); disco("sdf", mb=0); disco("sdg", hold=True); disco("nvme0n1", usb=0)
v = lambda d, a="sda": P.por_que_no(d, a, ["/run/octopus/brazos/"])
ok("un pendrive común se puede vaciar", v("sdb") == "")
for d, q in (("sda", "el de arranque"), ("sdc", "un disco interno, aunque diga extraíble"), ("sdd", "un disco externo"), ("sde", "uno protegido"), ("sdf", "un lector vacío"), ("sdg", "uno en uso"), ("nvme0n1", "un NVMe"), ("sdz", "uno que no está"), ("sdb/../sda", "un nombre raro")): ok(f"no vacía {q}: {v(d)}", v(d))
ok("si no se sabe de cuál arrancó, no vacía ninguno", v("sdb", ""))
for h in ("", "0" * 16):
    try: P.vaciar("sdb", h, "sda", [], lambda: True); ok("huella mala", False)
    except P.Mal as e: ok(f"con la huella «{h[:4]}» no toca nada: {str(e)[:40]}…", "No borré nada" in str(e))
print("TODO OK" if not mal else f"{mal} FALLAS"); sys.exit(bool(mal))
