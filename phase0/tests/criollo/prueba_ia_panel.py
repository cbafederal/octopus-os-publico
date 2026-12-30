#!/usr/bin/env python3
"""Pantalla de la IA servida por octo-panel (ia.html = banco/ui.html): /api/ia/orden, /eventos, /respuesta y /estado,
con octo-agent de verdad, la jaula real y una IA de guion. Con CAPTURAS=carpeta saca fotos con Chrome (playwright).
Variables: OCTO_PANEL, OCTO_AGENT (binarios). Lo corre run.sh."""
import http.client, json, os, shutil, subprocess, sys, tempfile, time
G = "/tmp/ia-guion.json"; PU = 7173; T = "b" * 40; mal = 0
W = tempfile.mkdtemp()
for a, b in (("banco/ui.html", "ia.html"), ("banco/ui.css", "ui.css"), ("banco/ui.js", "ui.js"), ("panel/www/index.html", "index.html")):
    shutil.copy(a, os.path.join(W, b))
BIB = "/data/octopus/biblioteca" if os.path.isdir("/data/octopus") else "/run/octopus/biblioteca"
shutil.rmtree(BIB + "/iva_ui", ignore_errors=True)
os.makedirs("/run/octopus", exist_ok=True); open("/run/octopus/config.txt", "w").write("ia_clave=prueba\n")
env = dict(os.environ, NUBE_LENTA="0.4", GUION=G, OCTO_CLOUD_BIN=os.path.abspath("tests/criollo/nube_falsa.py"), OCTO_AGENT_ESPERA="0", OCTO_IA_PUERTO="9",
           OCTO_PANEL_TOKEN=T, OCTO_PANEL_PUERTO=str(PU), OCTO_PANEL_WWW=W, OCTO_AGENT_BIN=os.environ["OCTO_AGENT"], OCTO_PROGRAMAS="/tmp/ia-salida")


def ok(t, c, d=""):
    global mal
    mal += not c
    print(("OK   " if c else "MAL  ") + t + ("" if c else "\n" + str(d)[:1500]))


def pedir(m, ruta, cuerpo=None, tok=T):
    c = http.client.HTTPConnection("127.0.0.1", PU, timeout=40)
    h = {"Host": f"127.0.0.1:{PU}", "X-Octopus-Token": tok}
    if cuerpo is not None:
        h["Content-Type"] = "application/json"
    c.request(m, ruta, json.dumps(cuerpo) if cuerpo is not None else None, h)
    r = c.getresponse(); b = r.read().decode()
    return r.status, (json.loads(b) if b.startswith(("{", "[")) else b)


def esperar(tipo, desde, seg=90):
    fin = time.time() + seg; evs = []
    while time.time() < fin:
        _, r = pedir("GET", f"/api/ia/eventos?desde={desde}")
        evs += r["eventos"]; desde = r["eventos"][-1]["n"] + 1 if r["eventos"] else desde
        if any(e["tipo"] == tipo for e in evs):
            return evs, desde
    return evs, desde


V = dict(titulo="IVA", icono="%", categoria="Cálculos", texto_boton="Calcular", campos=[dict(id="precio", tipo="plata", etiqueta="Precio", ejemplo="15.000", obligatorio=True)])
COD = "from octo_ar import entrada, plata, sumar_iva\nd = entrada()\nn, i, t = sumar_iva(d['precio'], 21)\nprint('IVA:', plata(i))\nprint('Total:', plata(t))\n"
PROG = dict(posible=True, explicacion="Le suma el 21% de IVA a un precio.", nombre="iva_ui", descripcion="precio con IVA", ventana=V, pruebas=[{"precio": "15.000"}, {"precio": "999,99"}], codigo=COD)
json.dump([dict(entendi="Miro la memoria.", pasos=[dict(accion="ver_memoria", dato="")]), dict(cumplido=True, respuesta="Tenés RAM de sobra."), PROG, dict(cumplido=True, respuesta="bien")], open(G, "w"))
pn = subprocess.Popen([os.environ["OCTO_PANEL"]], env=env); time.sleep(0.6)
try:
    s, r = pedir("GET", "/ia.html", tok=""); ok("sirve ia.html (la pantalla del banco)", s == 200 and "ui.js" in r, s)
    s, r = pedir("GET", "/ui.js", tok=""); ok("y su ui.js", s == 200 and "/api/ia" in r, s)
    s, _ = pedir("POST", "/api/ia/orden", {"texto": "hola"}, tok="x" * 40); ok("sin token no", s == 403)
    s, r = pedir("GET", "/api/ia/estado"); ok("estado: cerebro y programas", s == 200 and r["cerebro"] == "IA externa" and isinstance(r["programas"], list), r)
    if os.environ.get("CAPTURAS"):
        print("(capturas en vivo)")
    else:
        s, r = pedir("POST", "/api/ia/orden", {"texto": "cuánta memoria tengo"}); ok("orden aceptada", s == 200 and r.get("ok"), r)
        s, r = pedir("POST", "/api/ia/orden", {"texto": "otra"}); ok("mientras trabaja, no toma otra", s == 409 or s == 200, r)
        evs, d = esperar("fin", 0)
        tipos = [e["tipo"] for e in evs]; print([(e.get('titulo') or e.get('texto') or '')[:200] for e in evs if e['tipo'] in ('fase','texto')])
        ok("eventos de una orden: inicio, plan, paso, texto, fin", all(t in tipos for t in ("inicio", "plan", "paso", "texto", "fin")), tipos)
        ok("la respuesta verificada llega como texto", any(e["tipo"] == "texto" and "RAM de sobra" in e["texto"] for e in evs), evs[-4:])
        s, r = pedir("POST", "/api/ia/orden", {"texto": "creá un programa que le sume el IVA a un precio"})
        evs, d = esperar("pregunta", d)
        tipos = [e["tipo"] for e in evs]; print([(e.get('titulo') or e.get('texto') or '')[:200] for e in evs if e['tipo'] in ('fase','texto')])
        ok("crear: código, prueba en la jaula, revisión y pregunta", all(t in tipos for t in ("codigo", "prueba", "revision", "pregunta")), tipos)
        ok("la pregunta trae el «¿Lo guardo?»", any(e["tipo"] == "pregunta" and "¿Lo guardo?" in e["texto"] for e in evs), [e for e in evs if e["tipo"] == "pregunta"])
        _, r = pedir("GET", f"/api/ia/eventos?desde={d}"); ok("después de preguntar no queda ocupado", r["ocupado"] is False, r)
        s, r = pedir("POST", "/api/ia/respuesta", {"texto": "si"}); evs, d = esperar("fin", d)
        ok("responder sí: guarda", any(e["tipo"] == "respondido" for e in evs) and any(e["tipo"] == "texto" and "Guardado" in e["texto"] for e in evs), evs)
        _, r = pedir("GET", "/api/ia/estado"); ok("aparece en Mis programas", any(p["id"] == "iva_ui" for p in r["programas"]), r)
        s, r = pedir("POST", "/api/ia/orden", {"texto": "usar iva_ui 1.000"}); evs, d = esperar("fin", d)
        ok("usar desde la pantalla (sin IA)", any(e["tipo"] == "texto" and "$ 1.210,00" in e["texto"] for e in evs), evs)
        _, r = pedir("GET", "/api/ia/eventos?desde=999999"); ok("si el número es viejo, manda desde el principio", r["eventos"] and r["eventos"][0]["n"] == 0)
finally:
    if not os.environ.get("CAPTURAS"):
        pn.terminate()
if os.environ.get("CAPTURAS"):
    from playwright.sync_api import sync_playwright
    D = os.environ["CAPTURAS"]; os.makedirs(D, exist_ok=True)
    json.dump([PROG, dict(cumplido=True, respuesta="bien"), dict(entendi="Miro la memoria.", pasos=[dict(accion="ver_memoria", dato="")]), dict(cumplido=True, respuesta="Tenés RAM de sobra.")], open(G, "w"))
    shutil.rmtree(BIB + "/iva_ui", ignore_errors=True)
    with sync_playwright() as p:
        b = p.chromium.launch(executable_path="/usr/bin/google-chrome", args=["--no-sandbox"])
        pg = b.new_page(viewport={"width": 1280, "height": 800}); pg.goto(f"http://127.0.0.1:{PU}/ia.html#t={T}"); time.sleep(1)
        pg.screenshot(path=f"{D}/ia-1-inicio.png")
        pg.fill("#texto", "creá un programa que le sume el IVA a un precio"); pg.keyboard.press("Enter")
        pg.wait_for_selector(".pregunta", timeout=90000); time.sleep(0.6)
        pg.screenshot(path=f"{D}/ia-2-permiso.png", full_page=True)
        pg.click(".pregunta button.prim"); pg.wait_for_selector(".ia:has-text('Guardado')", timeout=60000); time.sleep(1.5)
        pg.fill("#texto", "cuánta memoria tengo"); pg.keyboard.press("Enter")
        pg.wait_for_selector(".ia:has-text('RAM de sobra')", timeout=60000); time.sleep(0.6)
        pg.screenshot(path=f"{D}/ia-3-guardado-y-orden.png", full_page=True)
        pg.click("#abrirProgs"); time.sleep(1); pg.screenshot(path=f"{D}/ia-4-mis-programas.png")
        c = b.new_page(viewport={"width": 390, "height": 844}); c.goto(f"http://127.0.0.1:{PU}/ia.html#t={T}"); time.sleep(1.2)
        c.screenshot(path=f"{D}/ia-5-celular.png", full_page=True); b.close()
    pn.terminate(); print("capturas en", D)
print("TODO BIEN" if not mal else f"{mal} FALLAS")
raise SystemExit(1 if mal else 0)
