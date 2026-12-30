# Capacidades declaradas (red local, archivo) y depósito de bibliotecas offline. Uso: python3 capacidades.py RUTA/octo-banco.py
import hashlib, importlib.util, json, os, socket, sys, tempfile, threading, zipfile
T = tempfile.mkdtemp(); os.environ["OCTO_BANCO_DIR"] = os.path.join(T, "OCTOPUS")
sp = importlib.util.spec_from_file_location("bcap", sys.argv[1]); m = importlib.util.module_from_spec(sp); sp.loader.exec_module(m)
m.preparar()
mal = 0
def chk(c, t):
    global mal; print(("ok   " if c else "MAL  ") + t); mal += not c
chk(m.capacidades_de("import socket\nfrom octo_ar import archivo\nr = archivo()") == ["red_local", "archivo"], "las capacidades salen del código")
chk(m.capacidades_de("from octo_ar import entrada\nd = entrada()") == [], "un programa común no pide nada")
# depósito offline: una rueda local, con su huella en el catálogo
rue = os.path.join(m.BIBLIOS, "ruedas"); os.makedirs(rue)
w = os.path.join(rue, "octoprueba-1.0-py3-none-any.whl")
with zipfile.ZipFile(w, "w") as z:
    z.writestr("octoprueba.py", "def hola(): return 'hola desde el depósito'\n")
    z.writestr("octoprueba-1.0.dist-info/METADATA", "Metadata-Version: 2.1\nName: octoprueba\nVersion: 1.0\n")
    z.writestr("octoprueba-1.0.dist-info/WHEEL", "Wheel-Version: 1.0\nGenerator: prueba\nRoot-Is-Purelib: true\nTag: py3-none-any\n")
    z.writestr("octoprueba-1.0.dist-info/RECORD", "octoprueba.py,,\noctoprueba-1.0.dist-info/METADATA,,\noctoprueba-1.0.dist-info/WHEEL,,\noctoprueba-1.0.dist-info/RECORD,,\n")
cat = {"formato": "octopus.bibliotecas/1", "ruedas": {os.path.basename(w): hashlib.sha256(open(w, "rb").read()).hexdigest()}, "extra": ["octoprueba"]}
open(os.path.join(m.BIBLIOS, "catalogo.json"), "w").write(json.dumps(cat))
r = m.bibliotecas("bibliotecas instalar"); chk("Instaladas sin internet" in r and "octoprueba" in r, "instala desde el depósito sin internet")
chk("octoprueba" in m.sis_prog(), "el programador se entera de las bibliotecas instaladas")
rc, out = m.jaula_python("import octoprueba\nprint(octoprueba.hola())", "")
chk(rc == 0 and "hola desde el depósito" in out, "la jaula usa lo instalado")
chk("documentos" in m.bibliotecas("bibliotecas") and "seguridad" in m.bibliotecas("bibliotecas"), "lista los grupos (documentos, seguridad…)")
open(w, "ab").write(b"x")
chk("cambiaron" in m.bibliotecas("bibliotecas instalar"), "una rueda alterada no se instala")
# red local: solo la red propia
srv = socket.socket(); srv.bind(("127.0.0.1", 0)); srv.listen(); P = srv.getsockname()[1]
threading.Thread(target=lambda: [srv.accept()[0].sendall(b"OK") for _ in range(3)], daemon=True).start()
m.red_propia = lambda: "127.0.0.0/24"
red = f"import socket\ns = socket.create_connection(('127.0.0.1', {P}), timeout=2)\nprint('red', s.recv(2).decode())\n"
rc, out = m.jaula_python(red, ""); chk(rc == 0 and "red OK" in out, "con red local habla con un equipo de la red propia")
rc, out = m.jaula_python("import socket\nsocket.create_connection(('1.1.1.1', 80), timeout=2)\n", "")
chk(rc != 0 and "solo puede hablar con equipos de tu red" in out, "internet bloqueado aunque tenga red local")
rc, out = m.jaula_python("import socket\nsocket.getaddrinfo('ejemplo.com', 80)\n", "")
chk(rc != 0 and "sin buscar nombres" in out, "probando: sin DNS (no se escapan datos por nombres)")
rc, out = m.jaula_python(f"s = __import__('socket').create_connection(('127.0.0.1', {P}), timeout=2)\n", "")
chk(rc != 0 and "jaula" in out, "sin declarar la red, no hay red")
# archivo elegido por el dueño, aprobado al guardar
f = os.path.join(T, "plano.txt"); open(f, "w").write("LINEA 1\nLINEA 2\n")
cod = "from octo_ar import archivo\nr = archivo()\nprint(open(r).read().count('LINEA') if r else 'Elegí el archivo al usar el programa')\n"
m.guardar_tentaculo("lector: cuenta renglones", cod, None, m.capacidades_de(cod))
chk("capacidades=archivo" in open(m.ruta("biblioteca", "lector", "tentaculo.manifest")).read(), "la capacidad aprobada queda en el manifiesto")
rc, out = m.ejecutar("correr_tentaculo", "lector: ")
chk("Elegí el archivo" in out, "sin archivo elegido, lo dice")
m.ARCHIVO_ELEGIDO = f; rc, out = m.ejecutar("correr_tentaculo", "lector: "); m.ARCHIVO_ELEGIDO = ""
chk(rc == 0 and out.strip().startswith("2"), "lee el archivo que eligió el dueño")
rc, out = m.jaula_python(f"open({f!r}, 'a').write('x')", "", caps=["archivo"], archivo=f)
chk(rc != 0 and "fuera de la carpeta" in out, "el archivo del dueño es solo lectura")
open(m.ruta("biblioteca", "lector", "programa.py"), "a").write("import socket\n")
rc, out = m.ejecutar("correr_tentaculo", "lector: ")
chk(rc and "más de lo que aprobaste" in out, "si el programa pide más de lo aprobado, no corre")
sys.exit(1 if mal else 0)
