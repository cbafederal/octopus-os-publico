#!/usr/bin/env python3
"""Los brazos en un disco con Windows (NTFS de mentira), en QEMU con el ntfs3 de OCTOPUS. Comprueba que se escriba solo la carpeta OCTOPUS y que con BitLocker, hibernado, «Inicio rápido» o sin cerrar no se escriba ni un byte.
Uso (root): probar.py ISO [CASO...]   casos: limpio apagon hibernado bitlocker sucio registro.   Requiere ntfs-3g y qemu."""
import hashlib, http.server, os, re, struct, subprocess, sys, threading
A = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, A + "/../../common"); import octo_brazos as O
ISO = os.path.abspath(sys.argv[1]); T = os.environ.get("TMP_WIN", "/tmp/octo-windows"); os.makedirs(T, exist_ok=True); D = T + "/win.img"; mal = 0; INI = 1 << 20; GB = 40
def ok(q, si):
    global mal; print(("  OK   " if si else "  MAL  ") + q, flush=True); mal += not si
g = os.urandom(1 << 20) * 400; H = hashlib.sha256(g).hexdigest()
class S(http.server.BaseHTTPRequestHandler):
    def log_message(s, *a): pass
    def do_GET(s):
        b = f"chico\t400\t900\tx\tc.gguf\t{H}\thttp://10.0.2.2:8931/c.gguf\tprueba\n".encode() if s.path == "/cerebros.txt" else g if s.path == "/c.gguf" else None
        if b is None: s.send_error(404); return
        d = int((re.match(r"bytes=(\d+)-", s.headers.get("Range", "")) or [0, 0])[1]); s.send_response(206 if d else 200); s.send_header("Content-Length", str(len(b) - d)); s.end_headers()
        try: s.wfile.write(b[d:])
        except OSError: pass
threading.Thread(target=http.server.ThreadingHTTPServer(("127.0.0.1", 8931), S).serve_forever, daemon=True).start()
def sh(*a, **k): return subprocess.run(a, capture_output=True, **k)
P = T + "/p.dev"
def lazo():
    r = sh("losetup", "-f", "--show", "-o", str(INI), "--sizelimit", str((GB << 30) - 2 * INI), D, text=True); assert not r.returncode, r.stderr; return r.stdout.strip()
def crear(caso):
    if os.path.exists(D): os.unlink(D)
    open(D, "wb").truncate(GB << 30); subprocess.run(["/usr/sbin/sfdisk", "-q", D], input=f"label: dos\nstart=2048,size={(GB << 21) - 4096},type=7\n".encode(), check=True); l = lazo()
    r = sh("mkntfs", "-Q", "-F", "-L", "Windows", l); assert not r.returncode, r.stderr
    for n, c in ARCH.items(): f = T + "/a"; open(f, "wb").write(c); r = sh("ntfscp", l, f, "/" + n); assert not r.returncode, r.stderr
    if caso == "hibernado": open(T + "/a", "wb").write(b"hibr" + bytes(8188)); sh("ntfscp", l, T + "/a", "/hiberfil.sys")
    with open(l, "r+b") as f:
        b = f.read(512); cl = 512 * b[13]; mft = struct.unpack("<Q", b[48:56])[0] * cl
        if caso == "bitlocker": f.seek(3); f.write(b"-FVE-FS-")
        if caso == "sucio":
            f.seek(mft + 3 * 1024); r = bytearray(f.read(1024)); o = struct.unpack("<H", r[20:22])[0]
            while struct.unpack("<I", r[o:o + 4])[0] != 0x70: o += struct.unpack("<I", r[o + 4:o + 8])[0]
            o += struct.unpack("<H", r[o + 20:o + 22])[0] + 10; r[o] |= 1; f.seek(mft + 3 * 1024); f.write(r)
        if caso == "registro":      # como queda con «Inicio rápido»: el registro abierto, con un cliente en uso y sin la marca de cerrado
            f.seek(mft + 2 * 1024); r = f.read(1024); o = struct.unpack("<H", r[20:22])[0]
            while struct.unpack("<I", r[o:o + 4])[0] != 0x80: o += struct.unpack("<I", r[o + 4:o + 8])[0]
            x = r[o + struct.unpack("<H", r[o + 32:o + 34])[0]:]; n1, n2 = x[0] & 15, x[0] >> 4; p = bytearray(4096); p[:4] = b"RSTR"; p[24:26] = struct.pack("<H", 48); p[48:64] = struct.pack("<QHHHH", 99, 1, 0xffff, 0, 0); f.seek(int.from_bytes(x[1 + n1:1 + n1 + n2], "little") * cl); f.write(p)
    os.sync(); m = O.ntfs_mal(l); sh("losetup", "-d", l); return m
ARCH = {"foto.jpg": os.urandom(3000000), "tesis.docx": os.urandom(70000), "nota.txt": b"no me toques\n"}
def huella(): return subprocess.run(f"sha256sum {D}", shell=True, capture_output=True).stdout[:64]
def correr(corte=""):
    r = subprocess.run([sys.executable, A + "/../disco-ia/correr.py", "adentro", ISO, D, A + "/adentro.sh", "900"] + ([corte] if corte else []), capture_output=True, text=True,
        env=dict(os.environ, MEM="2048", EXTRA=f"-drive if=none,id=u,format=raw,file={ISO},snapshot=on -device qemu-xhci -device usb-storage,drive=u -nic user,model=e1000")); L = [l[2:].rstrip() for l in r.stdout.splitlines() if l.startswith("R ")]; print("\n".join("    " + l[:330] for l in L), flush=True); return "\n".join(L)
def revisar(si):
    l = lazo(); r = sh("ntfsfix", "-n", l, text=True); antes = O.ntfs_mal(l)
    if not si: r2 = sh("ntfsfix", l, text=True); ok("se repara (acá con ntfsfix; en la PC lo hace Windows)", not r2.returncode)      # cortado en el medio, el espejo de la tabla queda atrás y estas herramientas no lo abren sin eso
    ls = sh("ntfsls", "-a", l, text=True).stdout.split("\n"); ok("los archivos de Windows siguen iguales", all(sh("ntfscat", l, "/" + n).stdout == c for n, c in ARCH.items())); extra = {x for x in ls if x and x[0] not in "$."} - set(ARCH) - {"hiberfil.sys"}
    ok("en la raíz solo se sumó OCTOPUS: " + " ".join(sorted(extra)), extra == {"OCTOPUS"}); print("    ntfsfix -n: " + " ".join((r.stdout + r.stderr).split())[-200:]); m = antes; sh("losetup", "-d", l); ok(f"el disco quedó {'cerrado y sano' if si else 'marcado para revisar, o sano'}: {m or 'sano'}", (not m and not r.returncode) if si else True); return m
for caso in sys.argv[2:] or ["limpio", "apagon", "hibernado", "bitlocker", "sucio", "registro"]:
    print("== " + caso, flush=True); m = crear(caso)
    if caso in ("limpio", "apagon"):
        ok("de entrada se puede usar", not m); r = correr("ESCRIBIENDO" if caso == "apagon" else "")
        if caso == "limpio":
            ok("lo ofrece y pide el sí antes de tocar", "tocó antes del sí: 0" in r and "¿Lo hago?" in r); ok("bajó entero", "bajó: " + H in r); ok("queda para leer nada más y trabado", "trabada: 1" in r and " rw," not in r.split("quedó:")[1].split("\n")[0].replace("tmpfs /run/octopus/brazos/sda1 tmpfs rw", "")); ok("el usuario común no ve el resto por ahí", "foto.jpg" not in r.split("persona ve el resto:")[1].split("\n")[0]); ok("el buscador lo sigue abriendo, solo para leer", "foto.jpg" in r.split("buscador:")[1].split("\n")[0] and "Read-only" in r); revisar(True)
        else:
            r = correr(); ok("después del corte: sigue, o explica qué hacer", "bajó: " + H in r or "Prendé Windows" in r); revisar(False)
    else:
        if caso != "hibernado": ok("se da cuenta: " + m[:70], bool(m))
        h = huella(); r = correr(); ok("no lo usa y dice por qué", "no se usa" in r and '"estado": "no"' in r); ok("no cambió ni un byte del disco", h == huella())
print("TODO OK" if not mal else f"{mal} MAL"); sys.exit(mal > 0)
