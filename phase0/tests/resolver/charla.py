#!/usr/bin/env python3
"""0.18: conversación larga sobre programas (corregir, mejorar, «agregale…», «el total está mal») y bibliotecas de PyPI. Agente, jaula y bajador de verdad; IA de guion y un PyPI de mentira
(con PYPI_REAL=1 baja «qrcode» del verdadero)."""
import hashlib, io, json, os, shutil, subprocess, sys, threading, zipfile
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
G = "/tmp/gch.json"; AG = os.environ["OCTO_AGENT"]; mal = 0; D = "/data/octopus" if os.path.isdir("/data/octopus") else "/run/octopus"; B = D + "/biblioteca"; X = "/tmp/extra018"; os.makedirs("/run/octopus", exist_ok=True)
def limpiar():
    for x in ("bibliotecas",): shutil.rmtree(f"{D}/{x}", ignore_errors=True)
    for n in ("presu", "saludo"): shutil.rmtree(f"{B}/{n}", ignore_errors=True)
    for x in ("trabajo.json", "trabajo.txt", "charla_ia.txt", "programa_actual.txt", "forma_de_hablar.jsonl"): os.path.exists(f"{D}/{x}") and os.unlink(f"{D}/{x}")
    shutil.rmtree(X, ignore_errors=True)
limpiar()
def rueda(nom, cod, dep=(), extra=()):
    b = io.BytesIO()
    with zipfile.ZipFile(b, "w") as z:
        z.writestr(nom + ".py", cod); z.writestr(f"{nom}-1.0.dist-info/METADATA", "x"); [z.writestr(*e) for e in extra]
    return b.getvalue(), list(dep)
R = {"saludador": rueda("saludador", "import ayudita\ndef hola(n): return ayudita.may('hola ' + n)\n", ["ayudita>=1", "nada; extra == 'x'"], [("malo.pth", "import os; os.system('touch /tmp/PTH')"), ("../escapo.py", "x")]), "ayudita": rueda("ayudita", "def may(t): return t.upper()\n"),
     "rota": rueda("rota", "raise ImportError('pide SSE4')\n"), "trucha": rueda("trucha", "x = 1\n")}
class H(BaseHTTPRequestHandler):
    def do_GET(s):
        p = s.path.strip("/").split("/"); b = b""; n = p[1] if len(p) > 1 else ""
        if p[0] == "pypi" and n in R:
            f = [dict(filename=f"{n}-1.0-py3-none-any.whl", packagetype="bdist_wheel", url=f"http://127.0.0.1:18082/w/{n}", size=len(R[n][0]), yanked=False, upload_time="2015-01-01T00:00:00" if n != "ayudita" else "2016-01-01T00:00:00", digests=dict(sha256=hashlib.sha256(R[n][0]).hexdigest() if n != "trucha" else "0" * 64))]
            b = json.dumps(dict(info=dict(name=n, version="1.0", summary="biblioteca " + n, requires_dist=R[n][1]), releases={"1.0": f})).encode()
        if p[0] == "w": b = R[n][0]
        s.send_response(200 if b else 404); s.send_header("Content-Length", str(len(b))); s.end_headers(); s.wfile.write(b)
    def log_message(s, *a): pass
threading.Thread(target=ThreadingHTTPServer(("127.0.0.1", 18082), H).serve_forever, daemon=True).start()
env = dict(os.environ, GUION=G, OCTO_CLOUD_BIN=os.path.abspath("tests/criollo/nube_falsa.py"), OCTO_AGENT_ESPERA="0", OCTO_IA_PUERTO="9", OCTO_PROGRAMAS="/tmp/pch", OCTO_PYPI="http://127.0.0.1:18082", OCTO_PY_EXTRA=X, OCTO_BIBLIO=os.environ.get("OCTO_BIBLIO", os.path.abspath("common/octo_biblio.py")), NO_PROXY="*")
def ok(t, c, d=""):
    global mal
    mal += not c; print(("OK   " if c else "MAL  ") + t + ("" if c else "\n" + str(d)[-2500:]), flush=True)
def ag(modo, t, *g, clave=True):
    json.dump(list(g), open(G, "w")); open("/run/octopus/config.txt", "w").write("ia_clave=prueba\n" if clave else "")
    if os.path.exists(G + ".pedidos"): os.unlink(G + ".pedidos")
    r = subprocess.run([AG, modo, t], env=env, capture_output=True, text=True, timeout=300); return r.returncode, r.stdout + r.stderr, open(G + ".pedidos").read() if os.path.exists(G + ".pedidos") else ""
decir = lambda t, *g, **k: ag("decir", t, *g, **k); resp = lambda t, *g, **k: ag("responder", t, *g, **k); SI = dict(cumplido=True, respuesta="Bien.")
def prog(nom, cod, **k): return dict(dict(posible=True, explicacion="Hecho.", nombre=nom, descripcion="arma un presupuesto", ventana=dict(titulo=nom, icono="$", categoria="Cálculos", texto_boton="Usar", campos=[dict(id="precio", tipo="plata", etiqueta="Precio", ejemplo="1.000", obligatorio=True)]), pruebas=[{"precio": "1.000"}, {"precio": "2,50"}], codigo=cod), **k)
BASE = "from octo_ar import entrada, plata\nd = entrada()\n"

# ---- conversación
decir("creá un programa que arme un presupuesto", prog("presu", BASE + "print('Total:', plata(d['precio']))\n"), SI); rc, o, _ = resp("si"); ok("crea y guarda", "Guardado" in o, o)
rc, o, p = decir("agregale un descuento del 10%", prog("otro", BASE + "print('Total:', plata(d['precio'] * 9 / 10))\n"), SI)
ok("«agregale…» sin nombrarlo es sobre ese programa", rc == 2 and "Sobre «presu»" in o and "Versión nueva de «presu»" in o and "Ya existe este programa llamado presu" in p, (o, p[-1200:])); resp("si")
for i, (t, c) in enumerate((("ahora que muestre el IVA aparte", "print('IVA', 1)"), ("sacale el IVA", "pass"), ("cambiale el título a Presupuesto rápido", "print('Presupuesto')"), ("ahora que redondee", "print('red')"))):
    rc, o, p = decir(t, prog("presu", BASE + f"{c}\nprint('Total:', plata(d['precio'] * 9 / 10))\n"), SI); ok(f"sigue la conversación: «{t}»", rc == 2 and "«presu»" in o, o); resp("si")
ok("cada mejora sabe todo lo que se le fue pidiendo", all(x in p for x in ("descuento del 10%", "muestre el IVA aparte", "sacale el IVA", "Presupuesto rápido")), p[-2500:])
rc, o, _ = decir("usar presu 5.000", clave=False); ok("se usa sin IA", "4.500" in o, o)
rc, o, p = decir("el total está mal, tenía que dar 4.000", prog("presu", BASE + "print('Total:', plata(d['precio'] * 8 / 10))\n"), SI); ok("«está mal»: la IA ve con qué datos se usó y qué dio", rc == 2 and "La última vez que lo usó" in p and "5000" in p.replace(".", "") and "4.500" in p, p[-2500:]); resp("si")
MEM = dict(entendi="miro", pasos=[dict(accion="ver_memoria", dato="")])
for t in ("cambiale el color a la barra", "agregale volumen al sonido"): rc, o, p = decir(t, MEM, SI); ok(f"eso es del equipo, no del programa: «{t}»", "Sobre «presu»" not in o, o)
for i in range(60): open(D + "/charla_ia.txt", "a").write(f"Dueño: charla de relleno número {i}\nOCTOPUS: aja {i}\n")
s = open(D + "/charla_ia.txt").read(); open(D + "/charla_ia.txt", "w").write("Dueño: mi proveedor de toners es Distribuidora Pampa\nOCTOPUS: anotado, Distribuidora Pampa\n" + s)
_, _, p = decir("cuál era mi proveedor de toners", dict(entendi="Distribuidora Pampa", pasos=[]), SI); ok("en una charla larguísima encuentra lo viejo que viene al caso", "Distribuidora Pampa" in p and "relleno número 59" in p and "relleno número 5\n" not in p, p[-1500:])

# ---- bibliotecas de PyPI
COD = "import saludador\nfrom octo_ar import entrada\nd = entrada()\nprint(saludador.hola('nico'))\n"
rc, o, p = decir("creá un programa que salude lindo", prog("saludo", "", bibliotecas=["saludador"])); ok("si hace falta una biblioteca, la busca y pide permiso", rc == 2 and "saludador 1.0" in o and "y lo que necesita: ayudita" in o and "Corren siempre en la jaula" in o, o)
ok("antes del sí no bajó nada", not os.path.exists(D + "/bibliotecas/bajadas.json"))
rc, o, p = resp("si", prog("saludo", COD), SI); ok("la baja, la comprueba y termina el programa con ella", rc == 2 and "Ya se puede usar" in o and "HOLA NICO" in o, o); ok("la IA se entera de cómo se importa", "saludador (import saludador)" in p, p[:200]); resp("si")
ok("nada de lo que trae el paquete corre afuera ni se escapa", not os.path.exists("/tmp/PTH") and not os.path.exists("/tmp/escapo.py") and not os.path.exists(X + "/malo.pth"))
shutil.rmtree(X); subprocess.run([AG, "bibliotecas-abrir"], env=dict(env, OCTO_PYPI="http://127.0.0.1:9")); rc, o, _ = decir("usar saludo 1", clave=False); ok("después de reiniciar, sin internet, el programa anda", "HOLA NICO" in o, o)
rc, o, _ = decir("creá un programa que haga otra cosa", prog("saludo2", "", bibliotecas=["no-existe-esa"]), prog("saludo2", BASE + "print('sin nada')\n"), SI); ok("si no existe, lo dice y lo resuelve sin ella", rc == 2 and "no existe en PyPI" in o and "sin nada" in o, o); resp("no")
rc, o, _ = decir("creá un programa que haga algo", prog("saludo3", "", bibliotecas=["rota"])); rc, o, _ = resp("no", prog("saludo3", BASE + "print('igual')\n"), SI); ok("si digo que no, lo hace sin bajar nada", rc == 2 and "no la bajo" in o and "igual" in o, o); resp("no")
decir("bajar biblioteca rota"); rc, o, _ = resp("si"); ok("si no anda en esta máquina, la saca y lo dice", rc == 1 and "no anda en esta computadora" in o and "rota" not in open(D + "/bibliotecas/bajadas.json").read(), o)
decir("bajar biblioteca trucha"); rc, o, _ = resp("si"); ok("si la huella no coincide, la tira", rc == 1 and "no coincide" in o, o)
rc, o, _ = decir("bajar biblioteca numpy"); ok("la que ya viene no se baja", "no pude" not in o.lower() or "numpy" in o, o); rc, o, _ = decir("bibliotecas"); ok("«bibliotecas» muestra las bajadas", "Bajadas de PyPI" in o and "saludador" in o, o)
decir("quitar biblioteca saludador"); ok("y se pueden sacar", not os.path.exists(X + "/saludador.py"))
if os.environ.get("PYPI_REAL"):
    env.pop("OCTO_PYPI"); env.pop("NO_PROXY"); decir("bajar biblioteca qrcode"); rc, o, _ = resp("si"); ok("del PyPI de verdad: qrcode", rc == 0 and "Ya se puede usar" in o, o)
limpiar(); print("TODO BIEN" if not mal else f"{mal} FALLAS"); sys.exit(bool(mal))
