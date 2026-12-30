#!/usr/bin/env python3
"""Python en criollo (octo-agent crear/cambiar/continuar/usar) con una IA de guion y la jaula real. Lo corre run.sh (root)."""
import json, os, re, shutil, subprocess, sys
G = "/tmp/criollo-guion.json"; P = "/tmp/criollo-salida"; BIB = None; mal = 0
for d in ("/data/octopus/biblioteca", "/run/octopus/biblioteca"):
    if os.path.isdir(os.path.dirname(d)): BIB = d; break
BIB = BIB or "/run/octopus/biblioteca"
shutil.rmtree(BIB, ignore_errors=True); shutil.rmtree(P, ignore_errors=True)
os.makedirs("/run/octopus", exist_ok=True); open("/run/octopus/config.txt", "w").write("ia_clave=prueba\n")
env = dict(os.environ, GUION=G, OCTO_CLOUD_BIN=os.path.abspath("tests/criollo/nube_falsa.py"), OCTO_AGENT_ESPERA="0", OCTO_PROGRAMAS=P, OCTO_IA_PUERTO="9")
def ag(*a, guion=()):
    json.dump(list(guion), open(G, "w"))
    if os.path.exists(G + ".pedidos"): os.unlink(G + ".pedidos")
    r = subprocess.run([os.environ["OCTO_AGENT"], *a], env=env, capture_output=True, text=True, timeout=180)
    return r.returncode, r.stdout + r.stderr, open(G + ".pedidos").read() if os.path.exists(G + ".pedidos") else ""
def ok(t, c, d=""):
    global mal; mal += not c; print(("OK   " if c else "MAL  ") + t + ("" if c else "\n" + str(d)[:900]))
V1 = dict(titulo="Sumar IVA", icono="%", categoria="Cálculos", texto_boton="Calcular", campos=[dict(id="precio", tipo="plata", etiqueta="Precio", ejemplo="15.000", obligatorio=True)])
def prog(codigo, nombre="precio_iva", ventana=V1, pruebas=({"precio": "15.000"}, {"precio": "1.234,56"}), **k):
    return dict(dict(posible=True, explicacion="Suma el IVA.", nombre=nombre, descripcion="suma el 21% de IVA", ventana=ventana, pruebas=list(pruebas), codigo=codigo), **k)
SI = dict(cumplido=True, respuesta="bien")
BUENO = "from octo_ar import entrada, plata, sumar_iva\nd = entrada()\nn, i, t = sumar_iva(d['precio'], 21)\nprint('Total:', plata(t))\n"
rc, o, p = ag("crear", "creá un programa que sume el IVA", guion=[prog("print(1/0)"), prog(BUENO.replace("21)", "12)")), dict(cumplido=False, respuesta="el IVA es 21%"), prog(BUENO), SI])
ok("se corrige solo: error de Python, resultado mal y recién ahí lo ofrece", rc == 2 and "Total: $ 18.150,00" in o and "Total: $ 1.493,82" in o and "¿Lo guardo?" in o, o)
ok("le pasa a la IA el error real y la observación del revisor", "ZeroDivisionError" in p and "el IVA es 21%" in p, p[-1500:])
ok("no guarda nada sin permiso", not os.path.exists(BIB + "/precio_iva"))
rc, o, _ = ag("continuar", "no"); ok("decir no: no guarda", rc == 0 and not os.path.exists(BIB + "/precio_iva"), o)
ag("crear", "iva", guion=[prog(BUENO), SI]); open("/run/octopus/agente/programa.py", "a").write("#x\n")
rc, o, _ = ag("continuar", "si"); ok("programa alterado después de mostrarlo: no guarda", rc == 1 and not os.path.exists(BIB + "/precio_iva"), o)
ag("crear", "iva", guion=[prog(BUENO), SI])
rc, o, p = ag("cambiar", "que sea 10,5%", guion=[prog(BUENO.replace("21)", "10.5)")), SI])
ok("pedir un cambio antes de guardar parte del programa mostrado", rc == 2 and "$ 16.575,00" in o and "21)" in p and "Su ventana actual" in p and "10,5%" in p, o)
rc, o, _ = ag("continuar", "si"); ok("con permiso, guarda", rc == 0 and "usar precio_iva" in o and os.path.exists(BIB + "/precio_iva/programa.py"), o)
rc, o, p = ag("usar", "precio_iva 2.000"); ok("usar: corre sin IA", rc == 0 and "$ 2.210,00" in o and p == "", o)
rc, o, _ = ag("programas"); ok("lista los programas", "precio_iva" in o, o)
rc, o, p = ag("crear", "modificá el programa precio iva para que sea 27%", guion=[prog(BUENO.replace("21)", "27)"), nombre="otro"), SI])
ok("modificar uno guardado: parte de ese y mantiene el nombre", rc == 2 and "10.5)" in p and "Versión nueva de «precio_iva»" in o, o)
ag("continuar", "si"); ok("queda la versión anterior de respaldo", "10.5)" in open(BIB + "/precio_iva/programa.anterior.py").read())
rc, o, _ = ag("crear", "leé mis mails", guion=[prog("", posible=False, explicacion="Necesita internet.")]); ok("lo imposible lo dice", rc == 0 and "Necesita internet" in o, o)
rc, o, p = ag("crear", "iva", guion=[None, prog(BUENO), None, SI]); ok("límite por minuto de la IA gratis: espera y sigue", rc == 2, o); ag("continuar", "no")
rc, o, _ = ag("crear", "algo difícil", guion=[prog("raise SystemExit(3)")] * 5); ok("si no sale, no ofrece guardarlo", rc == 0 and "¿Lo guardo?" not in o and "no me salió" in o, o)
J = lambda **d: json.dumps(d)
def catalogo(): return {p["id"]: p for p in json.loads(ag("programas-json")[1])}
c = catalogo()["precio_iva"]; ok("Mis programas: datos de la ventana", c["ventana"]["campos"][0]["tipo"] == "plata" and c["anterior"] and c["version"] == 2, c)
rc, o, _ = ag("ventana", "precio_iva", J(precio="15.000", intruso="x")); ok("ventana: 15.000 es quince mil", rc == 0 and "$ 19.050,00" in o, o)
rc, o, _ = ag("ventana", "precio_iva", J(precio="1.234.56")); ok("ventana: número mal escrito, lo explica sin error de Python", rc == 1 and "Precio:" in o and "Traceback" not in o and "código" not in o, o)
rc, o, _ = ag("ventana", "precio_iva", J()); ok("ventana: falta un dato obligatorio", rc == 1 and "falta completarlo" in o, o)
rc, o, _ = ag("anterior", "precio_iva"); r2 = ag("usar", "precio_iva 1.000")[1]; ok("versión anterior: vuelve", rc == 0 and "$ 1.105,00" in r2, o + r2)
ag("anterior", "precio_iva"); ok("y se puede deshacer", "$ 1.270,00" in ag("usar", "precio_iva 1.000")[1])
rc, o, _ = ag("codigo", "precio_iva"); ok("ver código", "sumar_iva" in o, o)
RARA = dict(titulo="<b>x</b>" + "ñ" * 90, icono="<script>", categoria="C", texto_boton="", campos=[dict(id="../x", tipo="texto", etiqueta="a", ejemplo="", obligatorio=False), dict(id="ok", tipo="html", etiqueta="a", ejemplo="", obligatorio=False),
    dict(id="op", tipo="opcion", etiqueta="Tasa", ejemplo="21", obligatorio=True, opciones=["21", "27"]), dict(id="op", tipo="texto", etiqueta="rep", ejemplo="", obligatorio=False), dict(id="f", tipo="fecha", etiqueta="Día", ejemplo="", obligatorio=False)])
ag("crear", "cosa rara", guion=[prog("from octo_ar import entrada\nprint(entrada())", nombre="rara", ventana=RARA, pruebas=[dict(op="21", f="16/12/2026")]), SI]); ag("continuar", "si")
c = catalogo()["rara"]["ventana"]; ok("ventana de la IA: descarta lo que no está permitido", [x["id"] for x in c["campos"]] == ["op", "f"] and len(c["titulo"].encode()) <= 60 and c["texto_boton"] == "Calcular", c)
rc, o, _ = ag("usar", "rara 27; 1/2/2026"); ok("usar con varios datos separados con ;", "'op': '27'" in o and "date(2026, 2, 1)" in o, o)
GROQ = "La IA respondió con error 429: Rate limit reached. Please try again in %s. Need more tokens?"
rc, o, p = ag("orden", "revisá el equipo", guion=[GROQ % "3.3675s", dict(entendi="Miro.", pasos=[dict(accion="ver_memoria", dato="")]), GROQ % "820ms", dict(cumplido=True, respuesta="todo en orden")])
ok("planificar y verificar también esperan el límite por minuto", rc == 0 and "todo en orden" in o, o)
rc, o, p = ag("orden", "revisá el equipo", guion=[GROQ % "12m30.5s", dict(entendi="", pasos=[])]); ok("límite del día: no se cuelga esperando y lo explica", "límite gratis" in o and "13 minutos" in o, o)
rc, o, _ = ag("ventana", "precio_iva", J(precio="-500")); ok("precio negativo: avisa", rc == 1 and "no puede ser negativo" in o, o)
NEG = dict(V1, campos=[dict(V1["campos"][0], negativos=True)])
ag("crear", "saldo", guion=[prog("from octo_ar import entrada, plata\nprint(plata(entrada()['precio']))", nombre="saldo", ventana=NEG, pruebas=[{"precio": "-500"}]), SI]); ag("continuar", "si")
rc, o, _ = ag("ventana", "saldo", J(precio="-500")); ok("salvo que el programa los necesite", rc == 0 and "500,00" in o, o)
open("/tmp/hora.py", "w").write("import datetime; print(datetime.datetime.now().strftime('%H %z'), datetime.datetime.now().astimezone().utcoffset())")
for z, esp in (("America/Argentina/Cordoba", "-1 day, 21:00:00"), ("Asia/Kolkata", "5:30:00"), ("UTC", "0:00:00")):
    r = subprocess.run([os.environ.get("OCTO_PY_BIN", "/octopus/bin/octo-py"), "probar", "/tmp/hora.py"], env=dict(env, TZ=z), capture_output=True, text=True); ok("hora local en la jaula: " + z, esp in r.stdout, r.stdout + r.stderr)
os.makedirs(BIB + "/viejo", exist_ok=True); open(BIB + "/viejo/programa.py", "w").write("import sys; print('hola', sys.argv[1])"); open(BIB + "/viejo/tentaculo.manifest", "w").write("nombre=viejo\nversion=1\ndescripcion=x\n")
rc, o, _ = ag("ventana", "viejo", J(dato="che")); ok("los programas de la 0.15 siguen andando", "hola che" in o and catalogo()["viejo"]["ventana"]["campos"][0]["id"] == "dato", o)
V2 = dict(titulo="Lista", icono="▤", categoria="Oficina", texto_boton="Crear", campos=[dict(id="t", tipo="texto", etiqueta="Texto", ejemplo="a", obligatorio=True)])
XLS = "import openpyxl\nfrom octo_ar import entrada\nd = entrada()\nw = openpyxl.Workbook(); w.active['A1'] = d['t']; w.save('lista.xlsx'); print('Planilla lista')"
rc, o, _ = ag("orden", "necesito una lista de precios", guion=[dict(entendi="Te armo un programa.", pasos=[dict(accion="crear_programa", dato="planilla de precios")]), prog(XLS, nombre="Lista de Precios", ventana=V2, pruebas=[{"t": "a"}, {"t": "b"}]), SI])
ok("una orden común también puede crear un programa", rc == 2 and "«lista_de_precios»" in o, o); ag("continuar", "si")
rc, o, _ = ag("usar", "lista_de_precios hola"); ok("entrega los archivos que crea", rc == 0 and os.listdir(P) == ["lista.xlsx"] and "archivo creado" in o, o)
rc, o, _ = ag("orden", "x", guion=[dict(entendi="", pasos=[dict(accion="probar_python", dato="print(1)")]), dict(cumplido=True, respuesta="listo")])
ok("el planificador no puede meter código por otro lado", "RECHAZADO" in open(G + ".pedidos").read(), o)
rc, o, p = ag("orden", "cuánto es 1.000 con iva", guion=[dict(entendi="Uso tu programa.", pasos=[dict(accion="correr_tentaculo", dato="precio_iva: 1.000")]), dict(cumplido=True, respuesta="listo")])
ok("el agente usa un programa guardado, con sus casilleros", "$ 1.270,00" in p and "entrada: precio" in p, p[-900:])
if os.environ.get("OCTO_PANEL"):
    import http.client, time
    T = "a" * 40; pn = subprocess.Popen([os.environ["OCTO_PANEL"]], env=dict(env, OCTO_PANEL_TOKEN=T, OCTO_PANEL_PUERTO="7171", OCTO_SSH_BIN=os.path.abspath("tests/criollo/ssh_falso.sh"), OCTO_AGENT_BIN=os.environ["OCTO_AGENT"])); time.sleep(0.6)
    def api(m, r, d=None, t=T):
        k = http.client.HTTPConnection("127.0.0.1", 7171, timeout=60); k.request(m, r, json.dumps(d) if d is not None else None, {"X-Octopus-Token": t, "Content-Type": "application/json"}); x = k.getresponse(); return x.status, json.loads(x.read())
    st, d = api("GET", "/api/programas"); ok("panel: lista", st == 200 and "precio_iva" in [p["id"] for p in d["programas"]], d)
    st, d = api("POST", "/api/programas", dict(accion="correr", nombre="precio_iva", datos=dict(precio="15.000"))); ok("panel: corre el programa", st == 200 and d["ok"] and "$ 19.050,00" in d["texto"], d)
    malos = [dict(accion="correr", nombre="../x", datos={}), dict(accion="crear", nombre="precio_iva"), dict(accion="continuar", nombre="si"), dict(accion="correr", nombre="precio_iva", datos=dict(precio=1)), dict(accion="correr", nombre="precio_iva")]
    ok("panel: rechaza pedidos inválidos", all(api("POST", "/api/programas", x)[0] == 400 for x in malos)); ok("panel: sin token no", api("GET", "/api/programas", t="b" * 40)[0] == 403)
    st, d = api("GET", "/api/puerta"); ok("conectar: estado", st == 200 and d["prendida"] is False and d["ips"] == ["10.0.0.9"] and d["llaves"] == 1, d)
    st, d = api("POST", "/api/puerta", dict(accion="prender")); ok("conectar: prende y muestra la huella", st == 200 and d["ok"] and d["prendida"] and d["huella"].startswith("SHA256:"), d)
    st, d = api("POST", "/api/puerta", dict(accion="apagar")); ok("conectar: apaga", st == 200 and d["prendida"] is False, d)
    ok("conectar: solo prender o apagar, y con token", api("POST", "/api/puerta", dict(accion="llave x"))[0] == 400 and api("POST", "/api/puerta", dict(accion="prender"), t="b" * 40)[0] == 403)
    os.makedirs("/run/persona", exist_ok=True); a = api("GET", "/api/chat")[1]["inicio"]; open("/run/persona/inicio", "w").close(); os.utime("/run/persona/inicio"); ok("botón Inicio: la página se entera", api("GET", "/api/chat")[1]["inicio"] > a)
    pn.kill()
rc, o, _ = ag("borrar", "precio_iva"); ok("borrar: va a la papelera", rc == 0 and not os.path.exists(BIB + "/precio_iva") and os.listdir(BIB + "/.papelera"), o)
rc, o, _ = ag("usar", "../../etc/passwd x"); ok("nombre tramposo: no existe", rc == 1, o)
print("TODO BIEN" if not mal else f"{mal} FALLAS"); sys.exit(1 if mal else 0)
