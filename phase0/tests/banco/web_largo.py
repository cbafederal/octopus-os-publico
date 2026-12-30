# Pantalla con un programa largo: plano, cada archivo en vivo, pasada 1 (lectura) y pasada 2 (resultados).
import json, re, sys, time, urllib.request
U = "http://127.0.0.1:%s" % sys.argv[1]
tok = re.search(r'data-token="([0-9a-f]{32})"', urllib.request.urlopen(U + "/").read().decode()).group(1)
def api(r, c=None):
    q = urllib.request.Request(U + r, data=json.dumps(c).encode() if c else None, headers={"X-Octo-Token": tok, "Content-Type": "application/json"})
    return json.loads(urllib.request.urlopen(q, timeout=30).read())
ev, n, mal = [], 0, 0
def esperar(tipo, seg=60):
    global n
    fin = time.time() + seg
    while time.time() < fin:
        for e in api("/eventos?desde=%d" % n)["eventos"]:
            n = e["n"] + 1; ev.append(e)
            if e["tipo"] == tipo: return e
def chk(c, m):
    global mal; print(("ok   " if c else "MAL  ") + m); mal += not c
api("/orden", {"texto": "creá un programa en partes que calcule el precio con ganancia e IVA"})
chk(esperar("pregunta") is not None, "pide permiso para guardar el programa largo")
api("/respuesta", {"texto": "si"}); esperar("fin")
chk(any(e["tipo"] == "plan" and e.get("titulo", "").startswith("Plano") and len(e["pasos"]) == 2 for e in ev), "plano con 2 archivos en la pantalla")
chk({e.get("archivo") for e in ev if e["tipo"] == "codigo"} >= {"calculos.py", "programa.py"}, "cada archivo aparece con su nombre")
chk(any(e["tipo"] == "escribiendo" and not e.get("fin") and '"codigo"' in e["texto"] for e in ev), "los archivos se ven mientras se escriben")
chk(any(e["tipo"] == "revision" and e.get("etapa") == "lectura" and not e["ok"] for e in ev), "pasada 1 (lectura) encontró el error")
chk(any(e["tipo"] == "codigo" and e.get("archivo") == "calculos.py" and e["intento"] == 2 for e in ev), "corrección de un solo archivo")
chk(any(e["tipo"] == "revision" and e.get("etapa") == "pruebas" and e["ok"] for e in ev), "pasada 2 (resultados) aprobó")
chk(any(p["id"] == "presupuesto" for p in api("/estado")["programas"]), "programa largo en Mis programas")
sys.exit(1 if mal else 0)
