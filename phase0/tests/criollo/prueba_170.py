#!/usr/bin/env python3
"""Lo nuevo de la 0.17.0: casillero tabla (agente y panel de verdad, jaula real) y conectar Groq con la clave pegada o desde el pendrive."""
import http.client, json, os, re, shutil, subprocess, sys, time
G = "/tmp/g170.json"; AG = os.environ["OCTO_AGENT"]; mal = 0; D = "/data/octopus" if os.path.isdir("/data/octopus") else "/run/octopus"; BIB = D + "/biblioteca"
os.makedirs("/run/octopus/panel/entrada", exist_ok=True); os.makedirs(BIB, exist_ok=True); PEN = "/tmp/pendrive170"; shutil.rmtree(PEN, ignore_errors=True); os.makedirs(PEN)
env = dict(os.environ, GUION=G, OCTO_CLOUD_BIN=os.path.abspath("tests/criollo/nube_falsa.py"), OCTO_AGENT_ESPERA="0", OCTO_IA_PUERTO="9", OCTO_PROGRAMAS="/tmp/prog170", OCTO_CLAVE_DIR=PEN)


def ok(t, c, d=""):
    global mal; mal += not c; print(("OK   " if c else "MAL  ") + t + ("" if c else "\n" + str(d)[-1500:]), flush=True)


def ag(*a, guion=(), **k):
    json.dump(list(guion), open(G, "w"))
    if os.path.exists(G + ".pedidos"): os.unlink(G + ".pedidos")
    r = subprocess.run([AG, *a], env=dict(env, **k), capture_output=True, text=True, timeout=300); return r.returncode, r.stdout + r.stderr


CONF = "/run/octopus/config.txt"; open(CONF, "w").write("ia_clave=prueba\n")
COLS = [dict(id="producto", tipo="texto", etiqueta="Producto"), dict(id="precio", tipo="plata", etiqueta="Precio"), dict(id="cantidad", tipo="numero", etiqueta="Cantidad"), dict(id="mala", tipo="tabla", etiqueta="x"), dict(id="../x", tipo="texto", etiqueta="x")]
COD = """from octo_ar import entrada, plata, numero
d = entrada()
t = 0
for f in d["items"]:
    s = f["precio"] * f["cantidad"]
    t += s
    print(f"{f['producto']}: {plata(s)}")
print(f"Total: {plata(t)}")
"""
P = dict(posible=True, explicacion="Suma una lista.", nombre="presupuesto", descripcion="Presupuesto", codigo=COD,
         ventana=dict(titulo="Presupuesto", icono="$", categoria="Oficina", texto_boton="Calcular", campos=[dict(id="items", tipo="tabla", etiqueta="Productos", ejemplo="Cable | 1.500 | 10", obligatorio=True, columnas=COLS), dict(id="vacia", tipo="tabla", etiqueta="v", ejemplo="", obligatorio=False, columnas=[])]),
         pruebas=[{"items": "Cable | 1.500 | 10 // Ficha | 800,50 | 4"}, {"items": "Uno | 1 | 1"}])
shutil.rmtree(BIB + "/presupuesto", ignore_errors=True); rc, o = ag("decir", "creá un programa que sume una lista de productos", guion=[P, dict(cumplido=True, respuesta="bien")])
ok("la IA crea un programa con tabla y se prueba en la jaula", "Total: $ 18.202,00" in o, o); rc, o = ag("responder", "si"); v = json.load(open(BIB + "/presupuesto/ventana.json")) if os.path.exists(BIB + "/presupuesto/ventana.json") else {}
ok("la ventana guarda solo columnas permitidas y descarta la tabla sin columnas", [c["id"] for c in v.get("campos", [])] == ["items"] and [c["id"] for c in v["campos"][0]["columnas"]] == ["producto", "precio", "cantidad"], v or o)
_, o = ag("decir", "usar presupuesto Cable | 1.500 | 2 // Ficha | $ 10 | 3"); ok("se usa escribiendo las filas", "Total: $ 3.030,00" in o, o)
_, o = ag("decir", "usar presupuesto Cable | mil quinientos | 2 // Ficha | 10"); ok("un dato mal escrito dice fila y columna", "fila 1, Precio" in o and "fila 2, Cantidad" in o and "Traceback" not in o, o)
_, o = ag("decir", "usar presupuesto a | 1 | 1 | sobra"); ok("si sobran datos lo dice", "sobran datos" in o, o)
_, o = ag("ventana", "presupuesto", json.dumps({"items": ""})); ok("tabla obligatoria vacía", "por lo menos una fila" in o, o)
L = " // ".join(f"Producto {i} | 1.000 | 2" for i in range(100)); _, o = ag("ventana", "presupuesto", json.dumps({"items": L})); ok("aguanta 100 filas", "Total: $ 200.000,00" in o, o)

# panel de verdad: mismo límite por la pantalla
T = "ab" * 16; pan = subprocess.Popen([os.environ["OCTO_PANEL"]], env=dict(env, OCTO_PANEL_PUERTO="7099", OCTO_PANEL_TOKEN=T, OCTO_AGENT_BIN=AG, OCTO_PANEL_WWW=os.path.abspath("panel/www")), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); time.sleep(1)
def pedir(m, r, c=None):
    x = http.client.HTTPConnection("127.0.0.1", 7099, timeout=60); x.request(m, r, json.dumps(c) if c is not None else None, {"X-Octopus-Token": T, "Content-Type": "application/json"}); y = x.getresponse(); return y.status, y.read().decode()
s, b = pedir("POST", "/api/programas", dict(accion="correr", nombre="presupuesto", datos={"items": L})); ok("la pantalla manda una tabla de 100 filas", s == 200 and "200.000,00" in b, (s, b))
open("/run/octopus/potencia", "w").write("liviana\n"); s, b = pedir("GET", "/api/ia/estado"); ok("la pantalla se entera de la potencia de la máquina", '"potencia":"liviana"' in b, b); os.unlink("/run/octopus/potencia")

# clave: el asistente (acá, de mentira) es quien escribe la configuración
def asistente():
    return subprocess.Popen([sys.executable, "-c", """
import glob, os, time
for _ in range(300):
    for f in glob.glob('/run/octopus/panel/entrada/*-ia.msg'):
        k = open(f).read().split()[-1]; os.unlink(f); open('/run/octopus/config.txt', 'w').write('ia_clave=' + k + '\\n')
    time.sleep(.05)
"""])
A = asistente(); K = "gsk_" + "Q7x" * 17
open(CONF, "w").write("\n"); _, o = ag("decir", "buscar clave en el pendrive"); ok("sin archivo en el pendrive explica qué hacer", "No encontré la clave" in o and "octopus.txt" in o, o)
open(PEN + "/Notas viejas.TXT", "wb").write(("mi clave de groq:\r\n  " + K + "\r\n").encode("utf-16")); os.symlink("/etc/passwd", PEN + "/a.txt")
_, o = ag("decir", "buscar clave en el pendrive", guion=[dict(ok=True)]); ok("la toma del pendrive (Bloc de notas, UTF-16), la guarda y prueba que Groq contesta", "Groq conectado" in o and K in open(CONF).read(), o); ok("la clave no se muestra", K not in o, o)
open(CONF, "w").write("\n"); K2 = "gsk_" + "Z9y" * 17; s, b = pedir("POST", "/api/ia/orden", dict(texto="clave " + K2)); time.sleep(6)
ok("pegada en la pantalla: queda guardada", s == 200 and K2 in open(CONF).read(), (s, b)); s, b = pedir("GET", "/api/ia/eventos?desde=0"); r = open("/run/octopus/registro.log", errors="replace").read(); ok("no queda en la charla ni en el registro", K2 not in b and K2 not in r and K not in r, b)
A.kill(); pan.kill(); print("TODO BIEN" if not mal else f"{mal} MAL"); sys.exit(mal > 0)
