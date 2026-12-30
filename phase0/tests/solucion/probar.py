#!/usr/bin/env python3
"""octo-solucion: probar aparte, aplicar lo probado, deshacer y no dejar salir a un guion malo. Uso (root): tests/solucion/probar.py OCTO_SOLUCION"""
import os, shutil, subprocess, sys
B, R, mal = sys.argv[1], "/run/octopus/soluciones", 0
def ok(t, c, d=""):
    global mal; mal += not c; print(("OK   " if c else "MAL  ") + t + ("" if c else "\n     " + d[-600:]))
def sol(n, cod, ext="sh"):
    d = f"{R}/{n}"; shutil.rmtree(d, ignore_errors=True); os.makedirs(d); open(f"{d}/guion.{ext}", "w").write(cod); return d
def co(q, d): r = subprocess.run([B, q, d], capture_output=True, text=True, timeout=120); return r.returncode, r.stdout + r.stderr
A = "/etc/prueba-solucion.conf"; open(A, "w").write("letra=chica\ncolor=azul\n"); os.path.exists(A + ".d") and shutil.rmtree(A + ".d"); os.chmod(A, 0o640); H = "/home/persona"; os.makedirs(H + "/.config", exist_ok=True)
d = sol("buena", f"sed -i s/chica/grande/ {A}\nmkdir -p {A}.d\necho hola > {A}.d/uno\necho probado\n"); rc, o = co("probar", d)
ok("probar aparte: anda, muestra el cambio y no toca el sistema", rc == 0 and "cambia  " + A in o and "agrega  " + A + ".d/uno" in o and "+letra=grande" in o and "probado" in o and "chica" in open(A).read() and not os.path.exists(A + ".d"), o)
rc, o = co("aplicar", d); ok("aplicar: queda lo probado, con los mismos permisos", rc == 0 and "grande" in open(A).read() and open(A + ".d/uno").read() == "hola\n" and os.stat(A).st_mode & 0o777 == 0o640, o)
rc, o = co("deshacer", d); ok("deshacer: vuelve lo de antes y saca lo agregado", rc == 0 and "chica" in open(A).read() and not os.path.exists(A + ".d/uno"), o)
d = sol("borra", f"rm {A}\n"); rc, o = co("probar", d); ok("un guion que saca un archivo lo dice", rc == 0 and "saca    " + A in o and os.path.exists(A), o); co("aplicar", d); a = os.path.exists(A); co("deshacer", d); ok("  se aplica y se deshace", not a and "azul" in open(A).read())
d = sol("falla", f"echo x >> {A}\nfalse\n"); rc, o = co("probar", d); r2, o2 = co("aplicar", d); ok("un guion que falla no se deja aplicar", rc == 1 and "terminó con error" in o and r2 and "azul\n" == open(A).read()[-5:], o + o2)
for n, c in (("usuarios", "echo 'malo::0:0::/:/bin/sh' >> /etc/passwd"), ("programa", "echo x > /usr/bin/ls"), ("arranque", "mkdir -p /etc/init.d; echo x > /etc/init.d/malo")): d = sol(n, c + "\n"); rc, o = co("probar", d); r2, _ = co("aplicar", d); ok(f"no deja tocar: {n}", rc == 4 and "NO PUEDO" in o and r2, o)
open("/run/octopus/secreto.txt", "w").write("clave123"); os.makedirs("/data", exist_ok=True); viejo = os.listdir("/data")
d = sol("espia", "cat /run/octopus/secreto.txt || true; ls -A /data; mount -t tmpfs x /mnt && echo MONTO || true; mknod /tmp/d b 8 0 && echo NODO || true; ip addr 2>/dev/null | grep -c 'inet ' || true; ( kill -9 -1; kill -9 0 ) 2>/dev/null; ls /proc | grep -c '^[0-9]'; chmod 4755 /etc/prueba-solucion.conf\n"); rc, o = co("probar", d)
ok("el guion no ve claves, ni tus datos, ni procesos, ni monta discos", rc in (0, 1, 3, 137) and "overflow" not in o and "clave123" not in o and "MONTO" not in o and "NODO" not in o and all(x not in o for x in viejo), o); co("aplicar", d); ok("  y no puede dejar un archivo con permisos de administrador", not os.stat(A).st_mode & 0o6000)
d = sol("mata", "kill -9 0\n"); rc, o = co("probar", d); ok("  ni puede matar procesos de afuera", rc not in (0, -9), o)
d = sol("enlace", "ln -s /etc/shadow /etc/prueba-enlace\nmkdir -p /etc/prueba-d\n echo x > /etc/prueba-d/a\n"); co("probar", d); shutil.rmtree("/tmp/afuera", ignore_errors=True); os.makedirs("/tmp/afuera"); os.path.lexists("/etc/prueba-d") and os.unlink("/etc/prueba-d"); os.symlink("/tmp/afuera", "/etc/prueba-d"); rc, o = co("aplicar", d); ok("no escribe a través de un enlace", rc and not os.listdir("/tmp/afuera") and not os.path.lexists("/etc/prueba-enlace"), o); os.unlink("/etc/prueba-d")
d = sol("eterno", "while :; do :; done\n"); rc, o = co("probar", d); ok("un guion que no termina se corta", rc not in (0, 3, 4), o)
rc, o = co("probar", "/etc"); ok("solo acepta carpetas de soluciones", rc == 2, o)
if os.path.exists("/octopus/python/usr/bin/python3"):
    d = sol("py", f"import re\np='{A}'; s=open(p).read(); open(p,'w').write(s.replace('azul','rojo')); print('python anda')\n", "py"); rc, o = co("probar", d); ok("también en Python", rc == 0 and "python anda" in o and "+color=rojo" in o, o)
os.unlink(A); os.path.isdir(A + ".d") and shutil.rmtree(A + ".d"); print("TODO OK" if not mal else f"{mal} MAL"); sys.exit(mal > 0)
