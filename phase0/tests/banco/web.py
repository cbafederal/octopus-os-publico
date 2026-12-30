# Prueba de la pantalla web: token, host, orden, eventos en vivo (plan, pasos, código que se escribe, pruebas) y permiso.
import json, re, sys, time, urllib.request
U = "http://127.0.0.1:%s" % sys.argv[1]
html = urllib.request.urlopen(U + "/").read().decode()
tok = re.search(r'data-token="([0-9a-f]{32})"', html).group(1)
def api(r, c=None, t=tok, host=None):
    q = urllib.request.Request(U + r, data=json.dumps(c).encode() if c else None, headers={"X-Octo-Token": t, "Content-Type": "application/json", **({"Host": host} if host else {})})
    try: return json.loads(urllib.request.urlopen(q, timeout=30).read())
    except urllib.error.HTTPError as e: return {"_cod": e.code}
mal = 0
def chk(c, m):
    global mal; print(("ok   " if c else "MAL  ") + m); mal += not c
chk(api("/orden", {"texto": "x"}, t="malo").get("_cod") == 403, "sin token: rechazado")
chk(api("/estado", host="evil.com:80").get("_cod") == 403, "otro Host (DNS rebinding): rechazado")
ev, n = [], 0
def esperar(tipo, seg=40):
    global n
    fin = time.time() + seg
    while time.time() < fin:
        for e in api("/eventos?desde=%d" % n)["eventos"]:
            n = e["n"] + 1; ev.append(e)
            if e["tipo"] == tipo: return e
    return None
api("/orden", {"texto": "cuánta memoria tengo"}); chk(esperar("fin") is not None, "orden libre por la pantalla")
api("/orden", {"texto": "hacé algo para sumar iva"})
p = esperar("pregunta"); chk(p and "Lo guardo" in p["texto"], "pregunta de permiso llega a la pantalla")
api("/respuesta", {"texto": "si"}); esperar("fin")
tipos = {e["tipo"] for e in ev}
for t in ("inicio", "plan", "paso", "fase", "escribiendo", "codigo", "prueba", "revision", "pregunta", "respondido", "texto", "fin"):
    chk(t in tipos, "evento " + t)
chk(any(e["tipo"] == "escribiendo" and '"codigo"' in e["texto"] and not e.get("fin") for e in ev), "el código llega a medio escribir (en vivo)")
chk(any(e["tipo"] == "texto" and "Guardado" in e["texto"] for e in ev), "programa guardado desde la pantalla")
chk(any(p["id"] == "sumar_iva" for p in api("/estado")["programas"]), "aparece en Mis programas")
sys.exit(1 if mal else 0)
