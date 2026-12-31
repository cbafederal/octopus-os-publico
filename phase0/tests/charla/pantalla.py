#!/usr/bin/env python3
"""La pantalla de la charla mientras la IA piensa: cuánto va, frenar, y que un mensaje escrito en el medio no se pierda ni pase por un «sí». Panel de mentira y Chrome de verdad.
Uso: tests/charla/pantalla.py [FOTO.png]   (hace falta playwright y google-chrome)"""
import http.server, json, os, sys, threading, time
from playwright.sync_api import sync_playwright
W = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../.."); EV = []; ORD = []; RESP = []; FR = []; oc = [False]; APP = []; IA = ["sin IA"]; mal = 0
def ok(t, c, d=""):
    global mal; mal += not c; print(("OK   " if c else "MAL  ") + t + ("" if c else f"\n     {d}"))
def ev(tipo, **k): EV.append(dict(k, tipo=tipo, n=len(EV)))
class H(http.server.BaseHTTPRequestHandler):
    def r(s, b, t="application/json", c=200): b = b if isinstance(b, bytes) else json.dumps(b).encode(); s.send_response(c); s.send_header("Content-Type", t); s.send_header("Content-Length", str(len(b))); s.end_headers(); s.wfile.write(b)
    def do_GET(s):
        p, _, q = s.path.partition("?")
        if p.endswith("/eventos"):
            d = int(q.split("=")[1] or 0); f = time.time() + 1
            while len(EV) <= d and time.time() < f: time.sleep(.05)
            return s.r({"eventos": EV[d:], "total": len(EV), "ocupado": oc[0]})
        if p.endswith("/estado"): return s.r({"programas": [], "cerebro": IA[0], "local": {"estado": "lista"}, "version": "prueba", "ram": 4096})
        for d in ("banco", "panel/www"):
            f = os.path.join(W, d, "ui.html" if p == "/ia.html" else p.lstrip("/"))
            if os.path.isfile(f): return s.r(open(f, "rb").read(), {"html": "text/html; charset=utf-8", "js": "text/javascript", "css": "text/css", "svg": "image/svg+xml"}.get(f.rsplit(".", 1)[1], "application/octet-stream"))
        s.r({}, c=404)
    def do_POST(s):
        j = json.loads(s.rfile.read(int(s.headers["Content-Length"])) or b"{}")
        if s.path.endswith("/orden"):
            if oc[0]: return s.r({"error": {"message": "Estoy trabajando: tu mensaje queda esperando."}}, c=409)
            ORD.append(j["texto"]); oc[0] = True; ev("inicio", texto=j["texto"]); ev("fase", texto="Entendiendo lo que pedís…"); ev("espera", seg=40)
        elif s.path.endswith("/launch"): APP.append(j["app"])
        elif s.path.endswith("/frenar"): FR.append(1)
        elif s.path.endswith("/respuesta"): RESP.append(j["texto"])
        s.r({"ok": True})
    def log_message(s, *a): pass
def terminar(): oc[0] = False; ev("texto", texto="Hecho."); ev("fin")
v = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H); threading.Thread(target=v.serve_forever, daemon=True).start()
with sync_playwright() as pw:
    b = pw.chromium.launch(executable_path="/usr/bin/google-chrome", args=["--no-sandbox"]); g = b.new_page(viewport={"width": 1280, "height": 720}); er = []; g.on("pageerror", lambda e: er.append(str(e)))
    g.goto(f"http://127.0.0.1:{v.server_port}/ia.html#t=x"); g.wait_for_timeout(1500)
    def decir(t): g.fill("#texto", t); g.press("#texto", "Enter")
    ok("sin IA, la tarjeta ofrece agregar una clave", "Agregar clave" in g.inner_text("#sinIA")); ok("la llavecita está arriba", g.is_visible("#llave")); g.click("#llave"); g.wait_for_timeout(300); t = g.inner_text("#claveIA")
    ok("explica para qué sirve y que es opcional", all(x in t for x in ("¿Para qué?", "criollo", "Python", "opcional", "viaja por internet")), t)
    if len(sys.argv) > 1: g.screenshot(path=sys.argv[1].replace(".png", "-clave.png"))
    g.click("text=Crear mi clave en Groq"); g.wait_for_timeout(300); ok("abre la página exacta de Groq", APP == ["clave-groq"], APP)
    g.fill("#pegarClave", "xai-abcdefghijklmnopqrstuvwxyz"); g.click("#claveIA .pegar button"); ok("avisa que Grok no es Groq", "Groq, con «q»" in g.inner_text("#claveIA") and not ORD)
    g.click("#claveIA .elegir button:nth-child(2)"); g.click("text=Crear mi clave en OpenRouter"); g.wait_for_timeout(300); ok("y la de OpenRouter", APP[-1:] == ["clave-openrouter"], APP)
    K = "gsk_" + "aB3" * 17; g.fill("#pegarClave", " " + K + " "); g.press("#pegarClave", "Enter"); g.wait_for_timeout(500); ok("al pegarla, la manda y no queda a la vista", ORD == ["clave " + K] and not g.query_selector("#claveIA"), ORD)
    IA[0] = "IA externa"; oc[0] = False; ev("conectado"); ev("fin"); g.wait_for_timeout(1500); ok("la llavecita muestra que ya está", "✓" in g.inner_text("#llave")); decir(K); g.wait_for_timeout(400); ok("pegada directo en la charla también vale", ORD[1:] == ["clave " + K], ORD); oc[0] = False; ev("fin"); g.wait_for_timeout(1500)
    ev("clave"); g.wait_for_timeout(1500); ok("pedirlo en la charla abre la tarjeta", g.is_visible("#claveIA")); g.click("#claveIA .cabeza button"); ORD.clear()
    ok("en reposo no hay botón de frenar", not g.is_visible("#cortar")); decir("ordename las fotos"); g.wait_for_timeout(6500)
    t = g.inner_text("#tiempo"); ok("dice cuánto va y cuánto calculó", " s de unos 40 s" in t, t); ok("el botón Frenar está a la vista", g.is_visible("#cortar"))
    decir("y después apagá la luz"); decir("contame un chiste"); g.wait_for_timeout(400); c = g.inner_text("#enCola"); ok("lo que escribís mientras trabaja queda esperando", "apagá la luz" in c and "chiste" in c and len(ORD) == 1, c)
    if len(sys.argv) > 1: g.screenshot(path=sys.argv[1])
    terminar(); g.wait_for_timeout(2500); ok("al terminar, manda el primero solo", ORD[1:] == ["y después apagá la luz"], ORD); ok("  y el segundo sigue esperando", "chiste" in g.inner_text("#enCola"))
    oc[0] = False; ev("pregunta", texto="¿Lo guardo? (si/no)"); g.wait_for_timeout(2500); ok("si quedó una pregunta, no se manda como respuesta: vuelve al casillero", not RESP and len(ORD) == 2 and g.input_value("#texto") == "contame un chiste", (RESP, ORD, g.input_value("#texto")))
    g.fill("#texto", "no"); g.press("#texto", "Enter"); g.wait_for_timeout(500); ok("la respuesta que escribís sí va", RESP == ["no"], RESP); ev("respondido", texto="no"); ev("fin"); g.wait_for_timeout(1500)
    decir("otra cosa"); g.wait_for_timeout(1500); g.click("#cortar"); g.wait_for_timeout(300); ok("Frenar avisa al panel", len(FR) == 1 and "Frenando" in g.inner_text("#cortar"), FR); terminar(); g.wait_for_timeout(1500)
    decir("una más"); g.wait_for_timeout(1500); decir("frená"); g.wait_for_timeout(400); ok("escribir «frená» también frena", len(FR) == 2 and not g.inner_text("#enCola"), FR); terminar(); g.wait_for_timeout(1500); ok("al terminar se esconde", not g.is_visible("#cortar") and not g.inner_text("#tiempo")); ok("sin errores en la página", not er, er); b.close()
print("TODO OK" if not mal else f"{mal} MAL"); sys.exit(mal > 0)
