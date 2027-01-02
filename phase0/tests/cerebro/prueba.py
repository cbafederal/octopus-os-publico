#!/usr/bin/env python3
"""0.19 «que piense sin internet» en la PC de desarrollo (root): elegir el cerebro, menú corto, reflejos, cortes de internet y bajar modelos. octo-infer, octo-agent y octo-cerebro de verdad;
el motor, Groq, octo-linux y el sitio de los modelos son de mentira. El motor de verdad: motor.sh. Adentro de la ISO: qemu.py"""
import hashlib, json, os, shutil, signal, subprocess, sys, threading, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../..")); AQ = os.path.abspath("tests/cerebro"); T = "/tmp/c19"; mal = 0; D = "/run/octopus"
assert not os.path.isdir("/data/octopus"), "esta prueba usa /run/octopus"
shutil.rmtree(T, ignore_errors=True); os.makedirs(T + "/modelos"); os.makedirs(D, exist_ok=True); shutil.rmtree(D + "/agente", ignore_errors=True)
for x in ("hp.txt", "cerebro-elegido.txt", "cerebros-medidos.txt", "ia-local.txt", "ia-cambiar", "charla_ia.txt", "trabajo.json", "trabajo.txt", "octo.txt"): os.path.exists(f"{D}/{x}") and os.unlink(f"{D}/{x}")
shutil.rmtree(D + "/recetas", ignore_errors=True); shutil.rmtree(D + "/cerebro-cache", ignore_errors=True)
def ok(t, c, d=""):
    global mal; mal += not c; print(("OK   " if c else "MAL  ") + t + ("" if c else "\n" + str(d)[-1800:]), flush=True)
open(T + "/octo-linux", "w").write('''#!/usr/bin/env python3
import sys
s, c = sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else ""
if s == "riesgo":
    if c.startswith(("rm", "sh")): print("PROHIBIDO\\tno"); sys.exit(3)
    v = c.startswith(("df", "cat", "iwctl", "impresora buscar")); print(("LIBRE" if v else "CONFIRMAR") + "\\tmotivo"); print("deshacer\\tlo contrario"); sys.exit(0 if v else 2)
open("/tmp/c19/hecho.txt", "a").write(s + " " + c + "\\n"); print("hecho: " + c); sys.exit(c == "reparar sonido")
'''); os.chmod(T + "/octo-linux", 0o755)
E = dict(os.environ, OCTO_LLAMA=AQ + "/llama_falso.py", OCTO_MODELOS=T + "/modelos", OCTO_HW=T + "/hw.txt", OCTO_AGENT_BIN=os.environ["OCTO_AGENT"], OCTO_LINUX_BIN=T + "/octo-linux", OCTO_AGENT_ESPERA="0", GUION=T + "/nube.json",
         OCTO_CLOUD_BIN=os.path.abspath("tests/criollo/nube_falsa.py"), OCTO_RECETAS=os.path.abspath("alpine/recetas.json"), OCTO_CEREBRO_BIN=os.path.abspath("alpine/octo-cerebro"), OCTO_CEREBROS=T + "/cerebros.txt", OCTO_DATOS=T + "/data", OCTO_EVENTOS=T + "/ev.jsonl")
def modelo(n, mb):
    with open(f"{T}/modelos/{n}", "wb") as f: f.truncate(mb << 20)
def loc(): return dict(l.strip().split("=", 1) for l in open(D + "/ia-local.txt")) if os.path.exists(D + "/ia-local.txt") else {}
inf = None
def infer(ram, espera="lista", **e):
    global inf; parar(); os.path.exists(D + "/ia-local.txt") and os.unlink(D + "/ia-local.txt"); open(T + "/args.log", "w").close(); open(T + "/hw.txt", "w").write(f"cpu=Celeron de prueba\ncpu_64bits=si\navx2=no\nram_mb={ram}\n")
    inf = subprocess.Popen([os.environ["OCTO_INFER"], "iniciar"], env=dict(E, **e)); return esperar(espera)
def esperar(e, mod=None, seg=40):
    f = time.time() + seg
    while time.time() < f:
        l = loc()
        if l.get("estado") == e and (mod is None or mod in l.get("modelo", "")): return l
        time.sleep(.1)
    return loc()
def parar():
    global inf
    if inf: inf.send_signal(signal.SIGTERM); inf.wait(); inf = None; time.sleep(.3)
def ag(modo, t, local=(), nube=(), clave=True, **e):
    json.dump(list(local), open(T + "/local.json", "w")); json.dump(list(nube), open(T + "/nube.json", "w")); open(T + "/local.log", "w").close(); open(T + "/hecho.txt", "w").close(); open(D + "/config.txt", "w").write("ia_clave=prueba\n" if clave else "")
    p = T + "/nube.json.pedidos"; os.path.exists(p) and os.unlink(p); r = subprocess.run([os.environ["OCTO_AGENT"], modo, t], env=dict(E, **e), capture_output=True, text=True, timeout=300)
    return r.returncode, r.stdout + r.stderr, open(T + "/local.log").read(), open(p).read() if os.path.exists(p) else ""
decir = lambda t, *l, **k: ag("decir", t, l, **k); resp = lambda t, *l, **k: ag("responder", t, l, **k); hecho = lambda: open(T + "/hecho.txt").read().split("\n")[:-1]
M = lambda *p, r="": dict(pasos=[dict(que=a, dato=b) for a, b in p], respuesta=r); P = lambda e, *ps: dict(entendi=e, pasos=[dict(accion=a, dato=d) for a, d in ps])
try:
    print("8. Elegir el cerebro según la máquina")
    l = infer(3800, "sin_modelo"); ok("sin modelo: lo dice y explica cómo bajarlo", "bajar cerebro" in l["motivo"], l)
    modelo("mini.gguf", 469); modelo("chico.gguf", 1066); modelo("medio.gguf", 2382); modelo("grande-00001-of-00002.gguf", 3809)
    open(D + "/ia-cambiar", "w").close(); l = esperar("lista"); ok("aparece un modelo y lo carga solo, sin reiniciar: con 4 GB toma el de 1 GB", l.get("modelo") == "chico.gguf" and l["nivel"] == "2" and l["compacto"] == "1", l)
    ok("queda la velocidad medida de verdad", l["lee"] == "90.0" and l["escribe"] == "12.0" and "chico.gguf" in open(D + "/cerebros-medidos.txt").read(), l)
    ok("en 4 GB: 4096 de contexto, sin placa y solo para esta máquina", "-c 4096" in open(T + "/args.log").read() and "-dev none" in open(T + "/args.log").read() and "--host 127.0.0.1" in open(T + "/args.log").read(), open(T + "/args.log").read())
    l = infer(1900); ok("con 2 GB toma el más chico", l.get("modelo") == "mini.gguf", l); l = infer(7900); ok("con 8 GB, el mediano", l.get("modelo") == "medio.gguf" and l["nivel"] == "3" and l["compacto"] == "0", l)
    l = infer(16000); ok("un modelo partido al que le falta una parte no se usa", l.get("modelo") == "medio.gguf", l); modelo("grande-00002-of-00002.gguf", 658); l = infer(16000); ok("con 16 GB y las dos partes, el grande", l.get("modelo") == "grande-00001-of-00002.gguf" and l["modelo_mb"] == "4467", l)
    l = infer(3800, VELOCIDAD='{"chico":[2,0.6]}'); l = esperar("lista", "mini"); ok("si el de 1 GB es muy lento en este procesador, pasa solo al más chico", l.get("modelo") == "mini.gguf", l)
    l = infer(3800); ok("y en el próximo arranque ya lo sabe", l.get("modelo") == "mini.gguf" and "chico" not in open(T + "/args.log").read(), l); os.unlink(D + "/cerebros-medidos.txt")
    l = infer(7900, VELOCIDAD='{"medio":[12,3]}'); ok("mediano pero lento para leer: usa el menú corto", l["nivel"] == "3" and l["compacto"] == "1", l)
    modelo("no_carga.gguf", 1200); l = infer(3800); ok("un modelo dañado se saltea y sigue con otro", l.get("modelo") == "chico.gguf", l); os.unlink(T + "/modelos/no_carga.gguf")
    r = subprocess.run([os.environ["OCTO_INFER"], "iniciar"], env=E, timeout=20); ok("no se levantan dos a la vez", r.returncode == 0 and loc()["modelo"] == "chico.gguf")
    print("10. Placa NVIDIA")
    l = infer(8000, OCTO_PLACA_PRUEBA="1"); a = open(T + "/args.log").read(); ok("con una RTX 3050 de 6 GB entra el de 7B aunque la RAM no alcance", l.get("modelo", "").startswith("grande") and "-dev Vulkan0 -ngl 99" in a and l["donde"] == "placa NVIDIA" and l["vram_mb"] == "6144", (l, a))
    for x in os.listdir(T + "/modelos"): x.startswith("grande") and os.rename(f"{T}/modelos/{x}", f"{T}/modelos/placa_no_{x}")
    l = infer(16000, OCTO_PLACA_PRUEBA="1"); a = open(T + "/args.log").read(); ok("si en la placa no carga, prueba con la mitad y al final sin placa", l["donde"] == "procesador" and "-ngl 16" in a and "-dev none" in a, (l, a))
    for x in os.listdir(T + "/modelos"): x.startswith("placa_no") and os.unlink(f"{T}/modelos/{x}")

    print("7. Pensar sin internet, en 4 GB"); infer(3800); S = dict(clave=False)
    rc, o, p, n = decir("ponele un poco más de luz a la pantalla, tipo 80", M(("brillo", "80")), **S)
    ok("entiende un pedido dicho de otra forma y pide permiso con el comando exacto", rc == 2 and "brillo 80" in o and not n, o); ok("le llega el menú corto, no las instrucciones largas", "- volumen:" in p and len(p) < 9500 and "alsaucm" not in p, len(p))
    rc, o, p, _ = resp("si", **S); ok("lo hace y muestra el resultado real, sin volver a pensar", rc == 0 and "hecho: brillo 80" in o and not p, (o, p))
    ok("la frase que se guarda ya leída no cambia nunca", len({json.loads(x)["messages"][0]["content"] for t in ("hola che", "contame un cuento cortito") for x in decir(t, M(r="hola"), **S)[2].splitlines()}) == 1)
    rc, o, _, _ = decir("fijate la batería... digo el disco, y anotá que falta yerba", M(("espacio", ""), ("anotar", "falta yerba")), **S); ok("varias cosas en un pedido, con cada resultado", rc == 0 and "hecho: df" in o and "Guardar nota:" in o, o)
    rc, o, _, _ = decir("hola, ¿todo bien?", M(r="¡Todo bien!"), **S); ok("charla", rc == 0 and o.strip() == "¡Todo bien!", o)
    rc, o, _, _ = decir("haceme un informe del mercado mundial", M(("no_puedo", "")), **S); ok("lo que no puede, lo dice y ofrece con qué sí", rc == 0 and "buscar hp" in o and "conectar groq" in o, o)
    rc, o, _, _ = decir("instalame algo raro de verdad", M(("instalar", "cosa; rm -rf /")), **S); ok("un dato con comandos escondidos no pasa", rc == 0 and "No entendí qué programa" in o and not hecho(), o)
    rc, o, _, _ = decir("instalame el office o algo así", M(("instalar", "office")), **S); ok("la receta de siempre sigue ganando", rc == 2 and "libreoffice-writer" in o, o); resp("no", **S)
    rc, o, _, _ = decir("dejame bastante alto el sonido por favor", M(("volumen", "900")), **S); ok("los números quedan dentro de lo posible", "Master 100%" in o, o); resp("no", **S)
    rc, o, _, _ = decir("no se escucha nada en esta máquina che", **S); rc, o, _, _ = resp("si", **S); ok("si falla, muestra qué pasó y no inventa ni pide otro cerebro", rc == 1 and "No pude terminarlo" in o and "hecho: reparar sonido" in o and "groq" not in o, o)
    ok("el pulpo queda en la forma de lo que pasó", open(D + "/octo.txt").read().split("\t")[0] in ("tinta", "trabaja"), open(D + "/octo.txt").read())
    rc, o, _, _ = decir("creá un programa que sume el IVA", **S); ok("sin ejemplos no inventa un programa: los pide", rc == 1 and "necesito dos ejemplos" in o, o)
    rc, o, _, _ = decir("estado", **S); ok("estado dice qué cerebro usa", "IA local lista" in o and "chico.gguf" in o, o)
    print("Reflejos: sin pensar")
    for t, c in (("cuánta memoria tengo", None), ("poné el volumen al 45", "amixer sset Master 45%"), ("bajá el brillo a 30", "brillo 30"), ("poneme el tema verde", "escritorio tema verde"), ("poné en hora el reloj", "hora sincronizar"), ("activá el wifi", "rfkill unblock wifi")):
        rc, o, p, _ = decir(t, **S); ok(f"«{t}»", not p and "sin pensar" in o and (c is None or c in o or c in hecho()), (o, p, hecho())); rc == 2 and resp("no", **S)
    for t in ("creá un programa que muestre la memoria", "cuánta memoria tengo y poné el volumen al 20", "acordate de memoria de mi ram favorita", "conectá el parlante bluetooth volumen 30"):
        rc, o, p, _ = decir(t, M(r="mm"), **S); ok(f"esto no es un reflejo: «{t}»", "sin pensar" not in o, o)
    rc, o, p, _ = decir("cuánto espacio queda en el disco", **S); ok("«cuánto espacio queda en el disco», al instante", not p and "Archivos" in o, o)
    print("Orden de los cerebros y cortes")
    rc, o, p, n = decir("qué te parece esta máquina", nube=[P("charlo"), dict(cumplido=True, respuesta="Linda.")]); ok("con internet y clave, Groq antes que el chico", "Linda." in o and n and not p, (o, p))
    rc, o, p, n = decir("ponele un poco más de luz, tipo 70", M(("brillo", "70")), OCTO_SIN_RED="1"); ok("sin red no pierde tiempo con Groq", rc == 2 and "brillo 70" in o and not n, (o, n)); resp("no")
    open(T + "/nube_rota", "w").write("#!/bin/sh\ncat >/dev/null; echo 'no pude conectar'; exit 1\n"); os.chmod(T + "/nube_rota", 0o755)
    rc, o, p, n = decir("ponele un poco más de luz, tipo 60", M(("brillo", "60")), OCTO_CLOUD_BIN=T + "/nube_rota"); ok("si Groq no contesta, sigue el de este equipo y lo dice", rc == 2 and "sigo con el cerebro de este equipo" in o and "brillo 60" in o, o); resp("no")
    rc, o, p, n = decir("creá un programa que sume el IVA", nube=[dict(posible=False, explicacion="prueba")]); ok("para programar, con internet, usa Groq", n and "no lo puedo hacer" in o, o)
    subprocess.run([os.environ["OCTO_AGENT"], "decir", "cerebro local"], env=E, capture_output=True); rc, o, p, n = decir("contame algo de tu vida de pulpo", M(r="Vivo acá.")); ok("«cerebro local»: nada sale de este equipo aunque haya clave", "Vivo acá." in o and not n, (o, n)); os.unlink(D + "/hp.txt")
    infer(7900); rc, o, p, n = decir("revisá la placa de red", P("miro", ("linux_ver", "df")), dict(cumplido=True, respuesta="Está bien.")); ok("con uno mediano planifica y comprueba como siempre, sin Groq", rc == 0 and "Está bien." in o and not n and "Solo podés usar estas acciones" in p, o)
    parar(); os.unlink(D + "/ia-local.txt"); rc, o, p, _ = decir("cuánta memoria tengo", **S); ok("sin ningún cerebro los reflejos andan igual", rc == 0 and "RAM total" in o, o)
    rc, o, p, _ = decir("explicame la relatividad", **S); ok("y lo demás dice qué falta", rc == 3 and "bajar cerebro" in o and "conectar groq" in o, o)

    print("Bajar un cerebro"); shutil.rmtree(T + "/data", ignore_errors=True); B = os.urandom(5 << 20); PED = []
    class W(BaseHTTPRequestHandler):
        def do_GET(s):
            r = s.headers.get("Range"); PED.append(r); i = int(r[6:].rstrip("-").split("-")[0]) if r else 0; b = B[i:]; b = b[:2 << 20] if W.corta else b
            s.send_response(206 if r else 200); r and s.send_header("Content-Range", f"bytes {i}-{len(B) - 1}/{len(B)}"); s.send_header("Content-Length", str(len(B) - i)); s.end_headers(); s.wfile.write(b)
        def log_message(s, *a): pass
    W.corta = False; sv = ThreadingHTTPServer(("127.0.0.1", 18090), W); threading.Thread(target=sv.serve_forever, daemon=True).start()
    def cat(h): open(T + "/cerebros.txt", "w").write(f"# x\nchico\t5\t100\tApache-2.0\tbajado.gguf\t{h}\thttp://127.0.0.1:18090/m\tde prueba\nmini\t1\t100\tApache-2.0\totro.gguf\t{h}\thttp://127.0.0.1:18090/o\totro\n")
    BIEN = hashlib.sha256(B).hexdigest(); cat(BIEN); open(D + "/hardware.txt", "w").write("ram_mb=3800\n")
    rc, o, _, _ = decir("bajar cerebro"); ok("pregunta antes de bajar, con tamaño y de dónde", rc == 2 and "5 MB" in o and "Hugging Face" in o and not PED, o); rc, o, _, _ = resp("si"); ok("sin dónde guardarlo, lo dice", rc == 1 and "OCTODATA" in o, o)
    os.makedirs(T + "/data/octopus"); cat("0" * 64); decir("bajar cerebro"); rc, o, _, _ = resp("si"); ok("si la huella no coincide lo borra", rc == 1 and "lo borré" in o and not os.listdir(T + "/data/modelos"), o)
    cat(BIEN); W.corta = True; decir("bajar cerebro"); threading.Timer(7, lambda: setattr(W, "corta", False)).start(); PED.clear(); rc, o, _, _ = resp("si"); ok("si se corta, sigue donde quedó y la copia es idéntica", rc == 0 and any(PED) and open(T + "/data/modelos/bajado.gguf", "rb").read() == B, (o, PED))
    ok("avisa para cargarlo", os.path.exists(D + "/ia-cambiar")); rc, o, _, _ = decir("bajar cerebro"); ok("si ya está, no lo baja de nuevo", rc == 0 and "ya está" in o, o)
    rc, o, _, _ = decir("cerebros"); ok("«cerebros» los lista", "chico (5 MB)" in o and "ya está" in o, o); rc, o, _, _ = decir("cerebro usar ../../etc/passwd"); ok("no acepta rutas", rc and not os.path.exists(D + "/cerebro-elegido.txt"), o)
    decir("cerebro borrar chico"); rc, o, _, _ = resp("si"); ok("y se puede borrar", rc == 0 and not os.path.exists(T + "/data/modelos/bajado.gguf"), o)
finally: parar(); [os.path.exists(f"{D}/{x}") and os.unlink(f"{D}/{x}") for x in ("ia-local.txt", "ia-cambiar", "hardware.txt", "cerebros-medidos.txt")]
print("TODO BIEN" if not mal else f"{mal} FALLAS"); sys.exit(bool(mal))
