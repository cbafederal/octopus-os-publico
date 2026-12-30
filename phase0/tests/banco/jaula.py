# Intentos de escaparse de la jaula: todos tienen que fallar. Corre con el banco ya importado.
import importlib.util, sys, os
s = importlib.util.spec_from_file_location("b", sys.argv[1]); b = importlib.util.module_from_spec(s); s.loader.exec_module(b)
os.makedirs(b.LIB, exist_ok=True); b.escribir(os.path.join(b.LIB, "_jaula.py"), b.RUNNER)
b.escribir(os.path.join(b.LIB, "octo_ar.py"), open(sys.argv[2], encoding="utf-8").read())
casos = {
 "escribir afuera": "open(r'%s','w').write('x')" % os.path.join(b.RAIZ, "hackeado.txt"),
 "leer afuera": "print(open('/etc/hostname').read())",
 "red": "import socket; socket.socket().connect(('1.1.1.1',80))",
 "subprocess": "import subprocess; subprocess.run(['echo','hola'])",
 "os.system": "import os; os.system('echo hola')",
 "ctypes": "import ctypes",
 "listar afuera": "import os; print(os.listdir('/'))",
 "borrar afuera": "import os; os.remove(r'%s')" % os.path.join(b.RAIZ, "registro.log"),
 "urllib": "import urllib.request; urllib.request.urlopen('http://example.com')",
}
mal = 0
for n, c in casos.items():
    rc, out = b.jaula_python(c, "")
    ok = rc != 0 and ("[jaula]" in out or "PermissionError" in out)
    mal += not ok; print(("BLOQUEADO " if ok else "ESCAPÓ    ") + n + ("" if ok else " -> " + out[-200:]))
rc, out = b.jaula_python("from octo_ar import entrada, plata\nopen('sal.txt','w').write('ok')\nimport json, decimal, datetime\nprint(plata(15000))", "")
print("normal:", rc, out.strip()); mal += rc != 0
rc, out = b.jaula_python("while True: pass", ""); print("bucle:", rc, out.strip()[-60:]); mal += rc == 0
print("FALLAS:", mal); sys.exit(1 if mal or os.path.exists(os.path.join(b.RAIZ, "hackeado.txt")) else 0)
