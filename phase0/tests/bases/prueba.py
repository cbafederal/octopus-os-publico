#!/usr/bin/env python3
"""Programas base en la PC, sin ninguna IA conectada y con un cerebro de guion: el agente de la ISO con su panel, y el banco de Windows, en un Chrome de verdad. Lo larga run.sh"""
import base64, http.server, io, json, os, re, socket, subprocess, sys, threading, time, urllib.request, zipfile
from playwright.sync_api import sync_playwright
T = sys.argv[1]; P0 = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../..")); mal = 0; D = "/run/octopus"
def ok(t, c, d=""):
    global mal; mal += not c; print(("OK   " if c else "MAL  ") + t + ("" if c else "\n     " + str(d)[:1200]), flush=True)
def planilla(b): import openpyxl; return [[c.value for c in f] for f in openpyxl.load_workbook(io.BytesIO(b)).active]
sys.path.insert(0, P0 + "/common"); import octo_saber as S
# ---- lo que arma, sin pantalla
r = S.js(op="armar", tipo="stock", texto="control de stock"); ok("arma y ensaya sin navegador", "error" not in r and "octopus.guardar" in r["adentro"], r)
roto = open(S.JS, encoding="utf-8").read().replace("v(f,\"cantidad\")*v(f,\"precio\")", "v(f,\"cantidad\")+v(f,\"precio\")"); open(T + "/octo-base.js", "w").write(roto); os.path.exists(T + "/qjs") or os.symlink(S.QJS, T + "/qjs"); j = S.JS; S.JS = T + "/octo-base.js"
r = S.js(op="armar", tipo="stock", texto="control de stock"); ok("con la cuenta mal hecha a propósito, el ensayo la frena", "la cuenta está mal" in r.get("error", ""), r); S.JS = j
# ---- cerebro de guion con la forma de llama-server
guion, pedidos = [], []
class H(http.server.BaseHTTPRequestHandler):
    def log_message(s, *a): pass
    def resp(s, o): b = json.dumps(o).encode(); s.send_response(200); s.send_header("Content-Length", str(len(b))); s.end_headers(); s.wfile.write(b)
    def do_GET(s): s.resp({"status": "ok"})
    def do_POST(s): pedidos.append(json.loads(s.rfile.read(int(s.headers["Content-Length"])))); s.resp({"choices": [{"message": {"content": json.dumps(guion.pop(0)) if guion else "{}"}}]})
srv = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H); threading.Thread(target=srv.serve_forever, daemon=True).start(); URL = f"http://127.0.0.1:{srv.server_port}"
# ---- el agente de la ISO
for x in ("biblioteca", "agente", "ia", "ia-local.txt", "charla_ia.txt"): subprocess.run(["rm", "-rf", f"{D}/{x}"])
os.makedirs(D, exist_ok=True); os.makedirs(T + "/Programas", exist_ok=True)
E = dict(os.environ, OCTO_SABER=P0 + "/common/octo_saber.py", OCTO_AGENT_ESPERA="0", OCTO_LLAMA="/no", OCTO_SIN_RED="1", OCTO_CLOUD_BIN="/bin/false", OCTO_PROGRAMAS=T + "/Programas", OCTO_IA_PUERTO=str(srv.server_port), OCTO_AGENT_BIN=os.environ["OCTO_AGENT"])
def ag(m, t): p = subprocess.run([os.environ["OCTO_AGENT"], m, t], capture_output=True, text=True, env=E, timeout=90); return p.returncode, p.stdout + p.stderr
rc, o = ag("decir", "haceme un control de stock"); ok("ISO sin IA ni internet: arma el stock y pide permiso", rc == 2 and "¿Lo guardo?" in o and not os.path.exists(D + "/biblioteca/stock"), (rc, o))
rc, o = ag("responder", "si"); ok("con el sí, queda en Mis programas y suelto para abrir con doble clic", rc == 0 and os.path.exists(D + "/biblioteca/stock/interfaz.html") and os.path.exists(T + "/Programas/Stock.html"), (rc, o))
rc, o = ag("decir", "cuánto es el 15% de 3.000"); ok("cuentas al toque", "450" in o, o)
rc, o = ag("decir", "haceme una planilla de clientes con nombre, teléfono y saldo"); ok("a medida y sin cerebro: no inventa columnas", not os.path.exists(D + "/agente/base.json"), (rc, o))
open(D + "/ia-local.txt", "w").write("estado=lista\nnivel=2\nmodelo=prueba.gguf\ncompacto=1\n")
guion[:] = [dict(titulo="Clientes", columnas=[dict(nombre="Nombre", tipo="texto"), dict(nombre="Teléfono", tipo="texto"), dict(nombre="Saldo", tipo="plata")])]; rc, o = ag("decir", "haceme una planilla de clientes con nombre, teléfono y saldo"); ok("con el cerebro chico, a medida", rc == 2 and "Nombre, Teléfono y Saldo" in o and pedidos[-1]["response_format"]["type"] == "json_schema", (rc, o)); ag("responder", "si")
guion[:] = [dict(titulo="Clientes", agregar=[dict(nombre="Mail", tipo="texto")], sacar=[])]; rc, o = ag("decir", "agregale el mail a clientes"); ok("lo cambia hablando y dice qué cambió", rc == 2 and "Agregué: Mail." in o and "Cambio en" in o, (rc, o)); ag("responder", "si"); m = open(D + "/biblioteca/clientes/tentaculo.manifest").read(); ok("queda la versión 2, con la anterior guardada", "version=2" in m and "Mail" in open(D + "/biblioteca/clientes/ficha.json").read() and "Mail" not in open(D + "/biblioteca/clientes/ficha.anterior.json").read(), m)
rc, o = ag("decir", "version anterior clientes"); ok("se puede volver a la versión anterior", rc == 0 and "Mail" not in open(D + "/biblioteca/clientes/interfaz.html").read(), o)
def libre(): s = socket.socket(); s.bind(("127.0.0.1", 0)); p = s.getsockname()[1]; s.close(); return p
def usar(p, m, donde):
    for k, x in enumerate(("Funda iPhone", "3", "5", "12.500")): m.locator("input").nth(k).fill(x)
    m.locator("text=Agregar").click(); p.wait_for_timeout(500); ok(donde + ": carga y suma", "$ 37.500,00" in m.locator("body").inner_text(), m.locator("body").inner_text())
with sync_playwright() as pw:
    nav = pw.chromium.launch(executable_path=os.environ.get("CHROME") or None); ctx = nav.new_context(viewport={"width": 1100, "height": 800}, accept_downloads=True); p = ctx.new_page(); p.on("dialog", lambda d: d.accept())
    # suelto: un archivo que abre cualquier navegador
    p.goto("file://" + T + "/Programas/Stock.html"); usar(p, p, "suelto, con doble clic"); p.reload(); p.wait_for_timeout(300); ok("suelto: al volver a abrir están los datos", "Funda iPhone" in p.inner_text("body"))
    with p.expect_download() as dl: p.click("text=Pasar a Excel")
    w = planilla(open(dl.value.path(), "rb").read()); ok("suelto: Excel de verdad", w[1] == ["Funda iPhone", 3, 5, 12500], w); p.screenshot(path=T + "/suelto.png")
    # adentro de OCTOPUS (panel de la ISO)
    pto, tok = libre(), "t" * 40; os.makedirs(D + "/panel", exist_ok=True); open(D + "/panel/token", "w").write(tok)
    pn = subprocess.Popen([os.environ["OCTO_PANEL"]], env=dict(E, OCTO_PANEL_TOKEN=tok, OCTO_PANEL_PUERTO=str(pto), OCTO_PANEL_WWW=P0 + "/panel/www", OCTO_WWW=P0 + "/panel/www"), stdout=subprocess.PIPE, stderr=subprocess.STDOUT); time.sleep(1)
    tok = open(D + "/panel/token").read().strip() if os.path.exists(D + "/panel/token") else tok
    p.goto(f"http://127.0.0.1:{pto}/programa.html#p=stock&t={tok}"); p.wait_for_selector("iframe", timeout=8000); m = p.frame_locator("iframe"); usar(p, m, "ventana en la ISO")
    p.reload(); p.wait_for_timeout(1200); ok("ISO: los datos quedan guardados en el equipo", "Funda iPhone" in m.locator("body").inner_text() and "Funda" in open(D + "/biblioteca/stock/datos.json").read())
    m.locator("text=Pasar a Excel").click(); p.wait_for_timeout(1500); f = T + "/Programas/Stock.xlsx"; ok("ISO: pasa a Excel en la carpeta Programas", os.path.exists(f) and planilla(open(f, "rb").read())[1] == ["Funda iPhone", 3, 5, 12500], os.listdir(T + "/Programas")); p.screenshot(path=T + "/iso.png")
    def api(r, c): 
        q = urllib.request.Request(f"http://127.0.0.1:{pto}{r}", json.dumps(c).encode(), {"X-Octopus-Token": tok, "Content-Type": "application/json"})
        try: return json.load(urllib.request.urlopen(q))
        except urllib.error.HTTPError as e: return {"cod": e.code}
    ok("un programa no puede leer datos fuera de los suyos", api("/api/ia/app/datos", {"nombre": "../../etc"}).get("cod") == 400 and api("/api/ia/app/datos", {"nombre": "noexiste"}).get("cod") == 404); pn.terminate()
    # el banco de Windows, sin IA
    pto = libre(); os.makedirs(T + "/banco", exist_ok=True); open(T + "/banco/config.txt", "w").write(f"web_puerto={pto}\nllama_url=http://127.0.0.1:9\n")
    b = subprocess.Popen([sys.executable, P0 + "/banco/octo-banco.py", "--web", "--sin-navegador"], env=dict(os.environ, OCTO_BANCO_DIR=T + "/banco"), stdout=subprocess.DEVNULL, stderr=open(T + "/banco.log", "w")); time.sleep(2.5)
    p.goto(f"http://127.0.0.1:{pto}/"); p.wait_for_timeout(800); p.fill("#texto", "haceme un excel con debe y haber"); p.keyboard.press("Enter"); p.wait_for_selector("text=Cuenta corriente", timeout=20000); p.get_by_role("button", name=re.compile("^S[ií]")).first.click(); p.wait_for_timeout(1500)
    ok("Windows sin IA: queda guardado y suelto", os.path.exists(T + "/banco/biblioteca/cuenta_corriente/interfaz.html") and os.path.exists(T + "/banco/Programas/Cuenta corriente.html"), open(T + "/banco.log").read()[-600:])
    p.evaluate("cargarProgs()"); p.wait_for_timeout(500); p.evaluate("abrirVentana({id:'cuenta_corriente',ventana:{titulo:'Cuenta corriente'}})"); p.wait_for_timeout(800); m = p.frame_locator("#ventanaApp iframe"); m.locator("input").nth(0).fill("Venta"); m.locator("input").nth(2).fill("1.500,50"); m.locator("text=Agregar").click(); p.wait_for_timeout(600)
    ok("Windows: la ventana guarda y suma", "$ 1.500,50" in m.locator("body").inner_text() and "Venta" in open(T + "/banco/biblioteca/cuenta_corriente/datos.json").read(), m.locator("body").inner_text()); p.screenshot(path=T + "/windows.png"); b.terminate(); nav.close()
for x in ("biblioteca", "agente", "ia-local.txt"): subprocess.run(["rm", "-rf", f"{D}/{x}"])
print("TODO OK" if not mal else f"{mal} MAL"); sys.exit(mal > 0)
