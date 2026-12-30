#!/usr/bin/env python3
"""Lo que la 0.16.4 trajo del banco: la HP como cerebro, forma de hablar, código vetado, capacidades (red local, archivo), bibliotecas,
ventana HTML propia, exportar/importar (cruzado con el banco), comandos de la pantalla e íconos del escritorio.
Agente y panel de verdad, jaula real, IA de guion. Lo corre run.sh y tests/qemu-criollo dentro de la ISO.
Con PRUEBA_RED=1 (en la ISO: hace falta cgroup v2 y red) prueba también el cerco de la red local."""
import glob, hashlib, http.client, json, os, shutil, socket, subprocess, sys, threading, time, zipfile
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
G = "/tmp/g164.json"; AG = os.environ["OCTO_AGENT"]; mal = 0
D = "/data/octopus" if os.path.isdir("/data/octopus") else "/run/octopus"; BIB = D + "/biblioteca"
CASA = "/tmp/casa164"; PROG = CASA + "/Programas"; COP = CASA + "/Copias"
shutil.rmtree(CASA, ignore_errors=True); os.makedirs(PROG); os.makedirs("/run/octopus", exist_ok=True)
for f in ("forma_de_hablar.jsonl", "forma_de_hablar_lora.jsonl", "hp.txt", "charla_ia.txt", "notas.txt", "memoria.txt"):
    if os.path.exists(f"{D}/{f}"): os.unlink(f"{D}/{f}")
for n in ("lector", "red_casa", "iva80", "sin_red"): shutil.rmtree(f"{BIB}/{n}", ignore_errors=True)
open("/run/octopus/config.txt", "w").write("ia_clave=prueba\n")
env = dict(os.environ, GUION=G, OCTO_CLOUD_BIN=os.path.abspath("tests/criollo/nube_falsa.py"), OCTO_AGENT_ESPERA="0", OCTO_IA_PUERTO="9", OCTO_PROGRAMAS=PROG,
           OCTO_CASA=CASA, OCTO_COPIAS=COP)


def ok(t, c, d=""):
    global mal
    mal += not c
    print(("OK   " if c else "MAL  ") + t + ("" if c else "\n" + str(d)[-1800:]), flush=True)


def ag(*a, guion=(), **k):
    json.dump(list(guion), open(G, "w"))
    if "ia_clave=" not in open("/run/octopus/config.txt").read(): open("/run/octopus/config.txt", "a").write("ia_clave=prueba\n")     # el asistente la reescribe al arrancar
    if os.path.exists(G + ".pedidos"): os.unlink(G + ".pedidos")
    r = subprocess.run([AG, *a], env=dict(env, **k), capture_output=True, text=True, timeout=400)
    return r.returncode, r.stdout + r.stderr, open(G + ".pedidos").read() if os.path.exists(G + ".pedidos") else ""


def decir(t, *g, **k): return ag("decir", t, guion=g, **k)
def resp(t, *g, **k): return ag("responder", t, guion=g, **k)


SI = dict(cumplido=True, respuesta="Tenés RAM de sobra.")
MEM = dict(entendi="querés saber la memoria", pasos=[dict(accion="ver_memoria", dato="")])
reg = lambda: open("/run/octopus/registro.log", encoding="utf-8", errors="replace").read()


def prog(nombre, codigo, campos=(), pruebas=({},), **k):
    return dict(dict(posible=True, explicacion="Hace lo pedido.", nombre=nombre, descripcion="de prueba",
                     ventana=dict(titulo=nombre, icono="$", categoria="Cálculos", texto_boton="Usar", campos=list(campos)), pruebas=list(pruebas), codigo=codigo), **k)


# ---- forma de hablar
decir("che fijate cuanta ram me queda", MEM, SI)
f = [json.loads(l) for l in open(D + "/forma_de_hablar.jsonl", encoding="utf-8")]
ok("una orden que salió bien queda aprendida", len(f) == 1 and f[0]["plan"]["pasos"] == [{"accion": "ver_memoria", "dato": ""}] and f[0]["orden"].startswith("che fijate"), f)
_, _, p = decir("fijate la ram que tengo", MEM, SI)
ok("el planificador recibe cómo pidió algo parecido", "Así habla el dueño" in p and "«che fijate cuanta ram me queda» → {" in p, p[-1500:])
decir("CHE FIJATE cuanta RAM me queda", MEM, SI)
ok("la misma orden dicha igual no se repite", len(open(D + "/forma_de_hablar.jsonl").readlines()) == 2)
decir("qué onda el disco rígido", MEM, dict(cumplido=False, respuesta="no"), MEM)
ok("lo que no se cumplió no se aprende", len(open(D + "/forma_de_hablar.jsonl").readlines()) == 2)
_, o, p = decir("forma de hablar"); ok("«forma de hablar» muestra lo aprendido, sin IA", "Aprendí 2" in o and not p, o)
decir("forma de hablar exportar"); l = [json.loads(x) for x in open(D + "/forma_de_hablar_lora.jsonl", encoding="utf-8")]
ok("exporta los ejemplos para entrenar (LoRA)", len(l) == 2 and [m["role"] for m in l[0]["messages"]] == ["system", "user", "assistant"], l)
_, o, _ = decir("olvidá la última"); ok("«olvidá la última»", "olvidé" in o and len(open(D + "/forma_de_hablar.jsonl").readlines()) == 1, o)

# ---- la HP como cerebro
vistos = []
class H(BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def _r(self, c, o):
        b = json.dumps(o).encode(); self.send_response(c); self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)
    def do_GET(self):
        vistos.append(("GET", self.path, self.headers.get("Authorization"))); self._r(200, {"status": "ok"} if self.path == "/health" else {"data": [{"id": "octopus-hp"}]})
    def do_POST(self):
        c = json.loads(self.rfile.read(int(self.headers["Content-Length"]))); a = self.headers.get("Authorization")
        if a != "Bearer secreta": return self._r(401, {"error": "clave"})
        vistos.append(("POST", "schema" in json.dumps(c.get("response_format", {})), a)); q = json.dumps(c.get("response_format", {}))
        self._r(200, {"choices": [{"message": {"content": json.dumps(MEM if "pasos" in q else dict(cumplido=True, respuesta="contestó la HP"))}}]})
srv = ThreadingHTTPServer(("127.0.0.1", 0), H); PH = str(srv.server_address[1]); threading.Thread(target=srv.serve_forever, daemon=True).start()
K = dict(OCTO_HP_PRUEBA=PH)
rc, o, _ = decir("buscar hp", **K); ok("buscar hp la encuentra en la red propia y pide la clave", rc == 0 and "Encontré la HP en 127.0.0." in o and "Falta la clave" in o, o)
ok("al buscar no manda ninguna clave", all(v[2] is None for v in vistos), vistos)
_, o, _ = decir("cuánta memoria tengo", MEM, dict(cumplido=True, respuesta="contestó Groq"), **K); ok("sin clave la HP rechaza y responde Groq de respaldo", "contestó Groq" in o and "hp_error" in reg(), o)
_, o, _ = decir("hp clave mala", **K); ok("clave equivocada: lo dice", "no acepta esa clave" in o, o)
vistos.clear(); _, o, _ = decir("hp clave secreta", **K); ok("hp clave: la prueba y anda", "contesta con tu clave" in o, o)
ok("la clave de la HP queda con permisos 0600", D.startswith("/data") or oct(os.stat(D + "/hp.txt").st_mode)[-3:] == "600", oct(os.stat(D + "/hp.txt").st_mode))
_, o, p = decir("cuánta memoria tengo", **K); ok("con clave piensa la HP, con esquema forzado y sin tocar Groq", "contestó la HP" in o and not p and ("POST", True, "Bearer secreta") in vistos, o)
_, o, _ = decir("cerebro groq", **K); ok("cerebro groq", "ahora uso IA externa" in o, o)
_, o, _ = decir("cerebro hp", **K); _, e, _ = decir("estado", **K); ok("cerebro hp", "ahora uso IA de la HP" in o and "IA de la HP lista" in e, o + e)
srv.shutdown(); srv.server_close()
_, o, _ = decir("cuánta memoria tengo", MEM, dict(cumplido=True, respuesta="contestó Groq"), **K); ok("HP apagada: Groq de respaldo", "contestó Groq" in o, o)
decir("cerebro auto", **K)

# ---- código vetado, sin correr
rc, o, p = ag("crear", "creá un programa que salude", guion=[prog("sin_red", "n = input('nombre')\nprint(n)\n"), prog("sin_red", "print('hola')\n"), SI])
ok("input() se rechaza sin correr y la IA lo corrige", rc == 2 and "Rechazado sin correrlo" in p and "codigo_vetado" in reg(), o + p[-600:])
resp("no")

# ---- capacidades: archivo
LEE = "from octo_ar import archivo\nr = archivo()\nprint(str(open(r).read().count('LINEA')) + ' renglones de ' + r if r else 'Elegí el archivo al usar el programa')\n"
rc, o, p = ag("crear", "creá un programa que cuente los renglones de un archivo", guion=[prog("lector", LEE), SI])
ok("el pedido de guardar dice qué permiso quiere", rc == 2 and "Pide permiso para: leer un archivo que elijas vos" in o and "Elegí el archivo" in o, o)
ok("el programador se entera de las bibliotecas y de archivo()", "ruta = archivo()" in p and "ezdxf" in p and "impacket" in p, p[:300])
resp("si"); ok("lo aprobado queda en el manifiesto", "capacidades=archivo" in open(f"{BIB}/lector/tentaculo.manifest").read())
open(CASA + "/plano uno.txt", "w").write("LINEA 1\nLINEA 2\n")
_, o, _ = decir(f'usar lector archivo="{CASA}/plano uno.txt"'); ok("lee el archivo que eligió el dueño, con su nombre", "2 renglones de /archivo/plano uno.txt" in o, o)
rc, o, _ = decir("usar lector archivo=/run/octopus/config.txt"); ok("no le pasa archivos de afuera de la carpeta del dueño", rc == 1 and "Solo puedo pasarle" in o, o)
os.symlink("/run/octopus/config.txt", CASA + "/truco.txt"); rc, o, _ = decir(f"usar lector archivo={CASA}/truco.txt"); ok("ni por un enlace", rc == 1 and "Solo puedo pasarle" in o, o)
os.makedirs(CASA + "/.oculta"); open(CASA + "/.oculta/x", "w").write("LINEA"); rc, o, _ = decir(f"usar lector archivo={CASA}/.oculta/x"); ok("ni de carpetas ocultas (perfiles de Firefox)", rc == 1 and "Solo puedo pasarle" in o, o)
_, o, _ = ag("usar", f'lector archivo={CASA}/plano uno.txt'); ok("una IA por MCP no puede elegir el archivo", "Elegí el archivo" in o, o)
_, o, _ = ag("archivos-json"); ok("la pantalla ofrece los archivos del dueño y nada oculto", "plano uno.txt" in o and "oculta" not in o and "truco" not in o, o)
MALO = "from octo_ar import archivo\nr = archivo()\ntry:\n    open(r, 'a').write('x'); print('ESCRIBIO')\nexcept OSError as e: print('solo lectura')\n"
open(f"{BIB}/lector/programa.py", "a").write("\n"); _, o, _ = decir(f'usar lector archivo="{CASA}/plano uno.txt"'); ok("si el código cambió después de aprobarlo, no corre", "el código cambió" in o, o)
open(f"{BIB}/lector/programa.py", "w").write(MALO); m = open(f"{BIB}/lector/tentaculo.manifest").read()
open(f"{BIB}/lector/tentaculo.manifest", "w").write("\n".join("sha256=" + hashlib.sha256(MALO.encode()).hexdigest() if l.startswith("sha256=") else l for l in m.splitlines()) + "\n")
_, o, _ = decir(f'usar lector archivo="{CASA}/plano uno.txt"'); ok("el archivo del dueño es de solo lectura", "solo lectura" in o and open(CASA + "/plano uno.txt").read() == "LINEA 1\nLINEA 2\n", o)
open(f"{BIB}/lector/programa.py", "a").write("import socket\n"); _, o, _ = decir("usar lector"); ok("si pide más de lo aprobado, no corre", "pide más de lo que aprobaste" in o, o)

# ---- bibliotecas offline: que de verdad anden en la jaula
_, o, _ = decir("bibliotecas"); ok("depósito completo en la imagen", all(x in o for x in ("documentos", "datos", "seguridad", "interfaz", "✓ numpy", "✓ impacket")) and o.count("○") <= 2, o)
BIBS = ("import io, numpy as np, matplotlib.pyplot as plt, pypdf, pdfminer.high_level, openpyxl, docx, pptx, ezdxf, lxml.etree, PIL.Image\n"
        "import netaddr, dpkt, cryptography.fernet, dns.message, impacket.smb, paramiko\nplt.plot(np.arange(5)); plt.savefig('g.png')\n"
        "d = ezdxf.new(); d.modelspace().add_line((0, 0), (1, 1)); d.saveas('p.dxf')\nprint('dxf', len(ezdxf.readfile('p.dxf').modelspace()), 'red', netaddr.IPNetwork('192.168.1.0/24').size)\n")
for nom, cod, esp in (("documentos, datos y seguridad", BIBS, "dxf 1 red 256"),):
    open("/tmp/b164.py", "w").write(cod); r = subprocess.run([os.environ.get("OCTO_PY_BIN", "/octopus/bin/octo-py"), "probar", "/tmp/b164.py"], env=dict(env, OCTO_PY_TIEMPO="150", OCTO_PY_CPU="120"), capture_output=True, text=True)
    ok(f"andan en la jaula, sin internet: {nom}", r.returncode == 0 and esp in r.stdout, r.stdout + r.stderr)

# ---- red local
RED = "import socket\nprint('hola')\n"
if os.environ.get("PRUEBA_RED"):
    ip = subprocess.run("ip -4 -o addr show scope global | awk '{print $4}' | cut -d/ -f1 | head -1", shell=True, capture_output=True, text=True).stdout.strip(); base = ip.rsplit(".", 1)[0]
    v = os.environ["PRUEBA_RED"]                            # HOST:PUERTO de la red propia que contesta "OCTO"
    cod = ("import socket, os\ndef va(h, p, t=socket.SOCK_STREAM):\n    s = None\n    try:\n        s = socket.socket(socket.AF_INET, t); s.settimeout(4); s.connect((h, p)); s.sendall(b'x' * 20); return 'SI ' + s.recv(4).decode('latin1')\n"
           "    except Exception as e: return 'NO ' + type(e).__name__\n    finally: s and s.close()\n"
           f"print('red', os.environ.get('OCTO_RED'))\nprint('propia', va({v.split(':')[0]!r}, {v.split(':')[1]}))\nprint('internet', va('1.1.1.1', 80))\nprint('equipo', va({ip!r}, 7070))\nprint('interno', va('127.0.0.1', 7070))\nprint('dns', va({v.split(':')[0]!r}, 53, socket.SOCK_DGRAM))\n"
           "for f, n in ((socket.AF_INET6, 'ipv6'), (socket.AF_UNIX, 'unix')):\n    try: socket.socket(f); print(n, 'SI')\n    except OSError: print(n, 'NO')\n"
           "try: s = socket.socket(); s.bind(('', 0)); s.listen(); print('escucha SI')\nexcept OSError: print('escucha NO')\n"
           "try: u = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); u.sendto(b'x', ('8.8.8.8', 9999)); print('udp SI')\nexcept OSError: print('udp NO')\n")
    rc, o, p = ag("crear", "creá un programa que mire mi red", guion=[prog("red_casa", cod), SI])
    ok("probando: llega a la red propia", "red " + base + ".0/24" in o and "propia SI OCTO" in o, o)
    ok("probando: ni internet, ni este equipo, ni IPv6, ni sockets del sistema, ni escuchar", all(x in o for x in ("internet NO", "equipo NO", "interno NO", "ipv6 NO", "unix NO", "escucha NO", "udp NO")), o)
    ok("probando: sin DNS", "dns NO" in o, o)
    ok("el permiso dice que es solo la red propia", "mirar tu red local (solo equipos de tu red privada, nada de internet)" in o, o)
    resp("si"); _, o, _ = decir("usar red_casa"); ok("aprobado: igual sin internet", "propia SI OCTO" in o and "internet NO" in o and "interno NO" in o and "dns SI" in o, o)
    open("/tmp/b164.py", "w").write(cod); r = subprocess.run([os.environ.get("OCTO_PY_BIN", "/octopus/bin/octo-py"), "probar", "/tmp/b164.py"], env=env, capture_output=True, text=True)
    ok("sin aprobar (probar_python por MCP): sin red", "propia NO" in r.stdout and "unix SI" in r.stdout, r.stdout)
    rc, o, _ = decir("escanear red"); rc2, o2, _ = resp("si"); ok("escanear red: pide permiso y muestra equipos de verdad", rc == 2 and base + "." in o2, o + o2)
else:
    rc, o, _ = ag("crear", "creá un programa que mire mi red", guion=[prog("red_casa", RED)] + [prog("red_casa", RED)] * 4)
    ok("sin cgroup v2 no hay cerco: un programa con red local NO corre", rc != 2 and "la jaula de Python no está disponible" in o and "no puedo cercar la red" in o or "¿Lo guardo?" in o and "hola" in o, o)
rc, o, _ = ag("orden", "escaneá las redes wifi", guion=[dict(entendi="busco equipos", pasos=[dict(accion="escanear_red", dato="")]), dict(cumplido=True, respuesta="Se escanearon las redes cercanas.")])
rc, o, _ = ag("continuar", "si", guion=[dict(cumplido=True, respuesta="Se escanearon las redes cercanas.")] * 3)
ok("la IA no puede inventar el escaneo: va el resultado real", "Resultado real:" in o, o)

# ---- ventana HTML propia
BUENA = ('<!DOCTYPE html><html><head><style>body{background:#000;color:#3f3}</style></head><body><input id="n"><button id="b">=</button><pre id="out"></pre><script>'
         'document.getElementById("b").onclick=function(){octopus.usar([document.getElementById("n").value]).then(function(r){document.getElementById("out").textContent=r.salida})}</script></body></html>')
IVA = "from octo_ar import entrada, plata, sumar_iva\nd = entrada()\nprint('Total:', plata(sumar_iva(d['neto'], 21)[2]))\n"
CA = [dict(id="neto", tipo="plata", etiqueta="Neto", ejemplo="15.000", obligatorio=True)]
ag("crear", "creá una calculadora de IVA estilo hacker de los 80", guion=[prog("iva80", IVA, CA, ({"neto": "15.000"}, {"neto": "1,5"})), SI])
rc, o, p = resp("si", dict(html=BUENA.replace("octopus.usar", "fetch"), explicacion="mala"), dict(html=BUENA, explicacion="Calculadora verde."))
ok("si el pedido habla de estilo, al guardar diseña la ventana y pide permiso", rc == 2 and "Guardado" in o and "Ventana propia para «iva80»" in o, o)
ok("la IA recibe los casilleros y qué tenía mal", "neto (plata, «Neto»" in p and "intenta usar la red" in p and "Sos el diseñador de ventanas" in p, p[-800:])
rc, o, _ = resp("ver codigo"); ok("ver el código de la ventana antes de decidir", rc == 2 and "octopus.usar" in o, o)
_, o, _ = resp("si"); ok("con el sí se guarda", open(f"{BIB}/iva80/interfaz.html").read() == BUENA and "interfaz_guardada" in reg(), o)
for m, t in ((BUENA.replace("<style>", '<script src="x.js"></script><style>'), "script de afuera"), (BUENA.replace("<style>", "<style>@import url(//f.x/a.css);"), "estilos de internet"),
             (BUENA.replace("<body>", '<body><iframe src="/x"></iframe>'), "iframe"), (BUENA.replace("octopus.usar(", "calc("), "no usa el programa"), (BUENA.replace("<body>", '<body><img src="https://x.y/z.png">'), "imagen de internet")):
    rc, o, _ = decir("interfaz iva80: con botones", *[dict(html=m, explicacion="x")] * 3); ok(f"ventana rechazada: {t}", rc == 0 and "no la guardo" in o, o)

# ---- panel
if os.environ.get("OCTO_PANEL"):
    PU, T = 7175, "c" * 40; pn = subprocess.Popen([os.environ["OCTO_PANEL"]], env=dict(env, OCTO_PANEL_TOKEN=T, OCTO_PANEL_PUERTO=str(PU), OCTO_PANEL_WWW=os.environ.get("OCTO_WWW", "/usr/share/octopus/panel"), OCTO_AGENT_BIN=AG)); time.sleep(0.8)
    def web(m, r, c=None, tok=T):
        k = http.client.HTTPConnection("127.0.0.1", PU, timeout=100); h = {"Host": f"127.0.0.1:{PU}"}
        if tok: h["X-Octopus-Token"] = tok
        if c is not None: h["Content-Type"] = "application/json"
        k.request(m, r, json.dumps(c) if c is not None else None, h); x = k.getresponse(); return x.status, x.read().decode(), dict(x.getheaders())
    try:
        s, b, h = web("GET", "/api/ia/app/iva80", tok=None); cs = h["Content-Security-Policy"]
        ok("la ventana va aislada: sandbox, sin red y con el puente", s == 200 and "sandbox allow-scripts" in cs and "default-src 'none'" in cs and "connect-src" not in cs and "window.octopus" in b and h["X-Frame-Options"] == "SAMEORIGIN", h)
        ok("no sirve otra cosa por ahí", web("GET", "/api/ia/app/../../config", tok=None)[0] == 404 and web("GET", "/api/ia/app/lector", tok=None)[0] == 404)
        s, b, _ = web("POST", "/api/ia/app/usar", {"nombre": "iva80", "datos": ["15.000"]}); ok("la ventana corre su programa en la jaula", s == 200 and "$ 18.150,00" in json.loads(b)["salida"], b)
        ok("sin la clave del panel no corre nada", web("POST", "/api/ia/app/usar", {"nombre": "iva80", "datos": ["1"]}, tok=None)[0] == 401)
        ok("un programa sin ventana no se usa por ahí", web("POST", "/api/ia/app/usar", {"nombre": "lector", "datos": [f"archivo={CASA}/plano uno.txt"]})[0] == 404)
        ok("las demás páginas siguen sin poder meterse en un marco", web("GET", "/ia.html", tok=None)[2]["X-Frame-Options"] == "DENY")
        web("POST", "/api/ia/orden", {"texto": "hp clave supersecreta123"}); time.sleep(3); _, b, _ = web("GET", "/api/ia/eventos?desde=0")
        ok("una clave escrita en la charla no queda en eventos ni en el registro", "supersecreta123" not in b and "supersecreta123" not in reg() and "••••" in b, b)
        try:
            from playwright.sync_api import sync_playwright
        except ImportError:
            print("(sin navegador: se saltea la prueba con Chrome)")
        else:
            with sync_playwright() as pw:
                nv = pw.chromium.launch(executable_path="/usr/bin/google-chrome", args=["--no-sandbox"]); pg = nv.new_page(viewport={"width": 980, "height": 640})
                pg.goto(f"http://127.0.0.1:{PU}/programa.html#t={T}&p=iva80"); fr = pg.frame_locator("iframe"); fr.locator("#n").fill("15.000"); fr.locator("#b").click()
                fr.locator("#out").filter(has_text="18.150").wait_for(timeout=30000); ok("en el navegador: la ventana del programa anda", True)
                dentro = pg.frames[-1].evaluate("()=>{try{return String(parent.localStorage.getItem('octo_t'))}catch(e){return 'bloqueado'}}"); ok("desde la ventana no se ve la clave del panel", dentro == "bloqueado", dentro)
                ok("la clave no queda en la dirección", T not in pg.url, pg.url)
                os.unlink(f"{BIB}/iva80/interfaz.html"); pg.reload(); pg.fill("input[name=neto]", "1.000"); pg.click("button"); pg.wait_for_selector("#salida:has-text('1.210,00')", timeout=30000)
                ok("sin ventana propia: sus casilleros", True); pg.screenshot(path="/tmp/ventana-164.png"); nv.close(); open(f"{BIB}/iva80/interfaz.html", "w").write(BUENA)
    finally:
        pn.terminate()

# ---- Groq por QR (en la PC, con Chrome haciendo de celular)
if os.environ.get("OCTO_PANEL") and not os.environ.get("PRUEBA_RED"):
    E = "/tmp/ev164.jsonl"; json.dump([dict(ok=True)], open(G, "w"))
    if os.path.exists(E): os.unlink(E)
    k = dict(env, OCTO_HP_PRUEBA="1", OCTO_EVENTOS=E); subprocess.run([AG, "decir", "conectar groq"], env=k); url = [json.loads(l) for l in open(E)][-1]; sec = url["texto"].split("#")[1]
    ok("conectar groq: manda el QR a la pantalla y la deja libre", url["tipo"] == "qr" and url["texto"].startswith("http://") and len(sec) == 32, url)
    host = url["texto"].split("/")[2]
    def post(b):
        c = http.client.HTTPConnection(host, timeout=20); c.request("POST", "/clave", b); r = c.getresponse(); return r.status
    ok("sin el secreto del QR no entra nada", post("ab" * 100) == 403 and post("x") == 403)
    CL = "gsk_" + "Aa1" * 16; vio = []
    def shell_falso():                                       # hace del asistente: toma «ia clave …» del buzón
        for _ in range(300):
            for m in glob.glob("/run/octopus/panel/entrada/*-ia.msg"):
                vio.append(open(m).read()); os.unlink(m); open("/run/octopus/config.txt", "w").write("ia_clave=" + vio[-1].split()[-1] + "\n"); return
            time.sleep(0.1)
    try:
        from playwright.sync_api import sync_playwright
    except ImportError:
        print("(sin navegador: se saltea el celular)")
    else:
        with sync_playwright() as pw:
            nv = pw.chromium.launch(executable_path="/usr/bin/google-chrome", args=["--no-sandbox"]); pg = nv.new_page(viewport={"width": 390, "height": 780}); cuerpos = []
            pg.on("request", lambda r: cuerpos.append(r.url + " " + (r.post_data or ""))); pg.goto(url["texto"]); pg.screenshot(path="/tmp/celular-164.png")
            pg.fill("#k", "hola"); pg.click("#b"); ok("el celular avisa si la clave no parece de Groq", "empieza con gsk_" in pg.inner_text("#r"))
            th = threading.Thread(target=shell_falso); th.start(); pg.fill("#k", CL); pg.click("#b"); pg.wait_for_selector("#r:has-text('Listo')", timeout=40000); th.join()
            ok("la clave llega y queda guardada", vio == ["ia clave " + CL], vio); ok("por la red no viaja ni la clave ni el secreto", not any(CL in c or sec in c for c in cuerpos), cuerpos); nv.close()
        time.sleep(1); t = [json.loads(l) for l in open(E)]; ok("la pantalla se entera sola", any(e["tipo"] == "conectado" for e in t) and any("Groq conectado" in e.get("texto", "") for e in t), t)
        try: post("ab" * 100); ok("después de usarlo se cierra", False)
        except OSError: ok("después de usarlo se cierra", True)
        ok("la clave no queda en registro ni eventos", CL not in reg() and CL not in open(E).read())
    open("/run/octopus/config.txt", "w").write("ia_clave=prueba\n")

# ---- exportar / importar
if os.path.exists(D + "/hp.txt"): open(D + "/hp.txt", "w").write("dir=192.168.1.9:8080\nclave=secretahp\n")
open(D + "/notas.txt", "w").write("2026-12-23 10:00\tcomprar cables\n"); open(D + "/memoria.txt", "w").write("2026-12-23 10:00\tme llamo Nico\n"); open(PROG + "/planilla.txt", "w").write("hecha\n")
_, o, _ = decir("exportar"); Z = sorted(glob.glob(COP + "/octopus-ia-*.zip")); ok("exportar deja la copia", len(Z) == 1 and "Copié la IA" in o, o)
z = zipfile.ZipFile(Z[0]); n = z.namelist(); todo = b"".join(z.read(x) for x in n)
ok("viajan programas, ventanas, notas, recuerdos, charla y forma de hablar", all("octopus/" + x in n for x in ("biblioteca/iva80/programa.py", "biblioteca/iva80/interfaz.html", "notas.txt", "recuerdos.txt", "forma_de_hablar.jsonl", "charla_ia.txt", "Programas/planilla.txt")), n)
ok("sin ninguna clave", b"secretahp" not in todo and b"ia_clave" not in todo)
rc, o, _ = decir("exportar con clave"); ok("con clave: avisa y pregunta", rc == 2 and "la puede usar" in o, o); resp("no")
shutil.rmtree(BIB + "/iva80"); open(D + "/notas.txt", "w").write("otra\n")
rc, o, _ = decir("importar"); ok("importar sin ruta encuentra la copia y dice qué trae", rc == 2 and "iva80" in o and "permisos" in o, o)
_, o, _ = resp("si"); ok("importar trae todo de vuelta", os.path.exists(BIB + "/iva80/interfaz.html") and "comprar cables" in open(D + "/notas.txt").read() and "Importé" in o, o)
ant = sorted(glob.glob(D + "/anterior-*")); ok("lo que había queda guardado aparte", ant and open(ant[-1] + "/notas.txt").read() == "otra\n", ant)
_, o, _ = decir("usar iva80 15.000"); ok("el programa importado anda", "$ 18.150,00" in o, o)
def trampa(nom, cambio):
    t = CASA + "/Copias/octopus-ia-9.zip"; q = zipfile.ZipFile(t, "w"); m = json.loads(z.read("octopus/ia.manifest.json")); d = {x: z.read("octopus/" + x) for x in m["archivos"]}; cambio(m, d)
    for x, b in d.items(): q.writestr("octopus/" + x, b)
    q.writestr("octopus/ia.manifest.json", json.dumps(m)); q.close(); antes = open(D + "/notas.txt").read()
    rc, o, _ = decir(f"importar {t}"); ok(f"copia rechazada: {nom}", rc == 1 and "No importo nada" in o and open(D + "/notas.txt").read() == antes, o); os.unlink(t)
trampa("dañada", lambda m, d: d.update({"notas.txt": b"x"}))
trampa("con rutas que se escapan", lambda m, d: (d.update({"biblioteca/../../x": b"x"}), m["archivos"].update({"biblioteca/../../x": hashlib.sha256(b"x").hexdigest()})))
trampa("con archivos que no son de la IA", lambda m, d: (d.update({"ssh/llave": b"x"}), m["archivos"].update({"ssh/llave": hashlib.sha256(b"x").hexdigest()})))
if os.path.exists("banco/octo-banco.py"):                    # ida y vuelta con el banco de Windows
    os.environ["OCTO_BANCO_DIR"] = CASA + "/banco/OCTOPUS"; import importlib.util
    sp = importlib.util.spec_from_file_location("b164", "banco/octo-banco.py"); b = importlib.util.module_from_spec(sp); sp.loader.exec_module(b); b.preparar()
    rc, o = b.importar(Z[0]); ok("el banco importa la copia de OCTOPUS", rc == 0 and b.biblioteca_existe("iva80") and "me llamo Nico" in b.leer(b.ruta("recuerdos.txt")), o)
    b.guardar_config("hp_clave", "clavehpbanco"); b.escribir(b.ruta("notas.txt"), "nota del banco\n"); b.escribir(b.ruta("cambios", "1", "x.txt"), "de Windows"); arch, _ = b.exportar(COP)
    ok("la clave de la HP no viaja en la copia del banco", b"clavehpbanco" not in b"".join(zipfile.ZipFile(arch).read(x) for x in zipfile.ZipFile(arch).namelist()))
    rc, o, _ = decir(f"importar {arch}"); _, o2, _ = resp("si")
    ok("OCTOPUS importa la copia del banco y no mezcla lo de Windows", "nota del banco" in open(D + "/notas.txt").read() and "No traje:" in o2 and "puntos de retorno de la otra PC" in o2 and not os.path.exists(D + "/cambios/1/x.txt"), o + o2)

# ---- íconos del escritorio
os.makedirs(CASA + "/apps"); json.dump([dict(id="ia", titulo="OCTOPUS IA", comando="/x ia")], open(CASA + "/fijos.json", "w"))
rc, o, _ = ag("iconos", CASA + "/fijos.json", CASA + "/iconos.json", CASA + "/apps"); bars = json.load(open(CASA + "/iconos.json"))
ok("íconos: los fijos y cada programa, con su lanzador", rc == 0 and "custom/ico-ia" in bars[0] and any("custom/prog-iva80" in x for x in bars) and os.path.exists(CASA + "/apps/octopus-prog-iva80.desktop"), bars)
_, o, _ = decir("clave no-es"); ok("una clave que no es de Groq se rechaza", "No parece" in o or "no parece" in o, o)
print("TODO BIEN" if not mal else f"{mal} FALLAS")
raise SystemExit(1 if mal else 0)
