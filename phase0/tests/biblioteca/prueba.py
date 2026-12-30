#!/usr/bin/env python3
"""La biblioteca sin internet, de punta a punta en la PC: buscador (octo-zim) con una Wikipedia de muestra hecha con el programa oficial de Kiwix y la documentación de Python de verdad,
bajada desde un Kiwix de mentira que corta, y el agente de la ISO y el banco contestando con ella. Uso: lo larga run.sh"""
import hashlib, http.server, json, os, random, subprocess, sys, threading, time
T, ZIM, MUESTRA, GRANDE = sys.argv[1:5]; AQ = os.path.dirname(os.path.abspath(__file__)); P0 = os.path.join(AQ, "../.."); mal = 0
def ok(t, c, d=""):
    global mal; mal += not c; print(("OK   " if c else "MAL  ") + t + ("" if c else "\n     " + str(d)[:900]), flush=True)
os.environ["OCTO_ZIM"] = ZIM; os.environ["OCTO_ENCICLOPEDIAS"] = T + "/fija"; os.makedirs(T + "/fija", exist_ok=True); os.makedirs(T + "/datos/enciclopedia", exist_ok=True)
subprocess.run(["cp", P0 + "/biblioteca/python-es.zim", T + "/fija/"], check=True); sys.path.insert(0, P0 + "/common")
def z(*a): return subprocess.run([ZIM, *map(str, a)], capture_output=True, text=True, errors="replace", timeout=60)
ASAN = os.environ.get("ZIM_ASAN") or ZIM
def uno(q, f=MUESTRA): o = z("buscar", 1, 400, q, f).stdout; return json.loads(o.splitlines()[0]) if o else {"titulo": "", "texto": ""}
for q, t in (("¿quién fue Einstein?", "Albert Einstein"), ("contame de jose de san martin", "José de San Martín"), ("qué son los VOLCANES", "Volcán"), ("qué es el iva", "Impuesto al valor agregado"), ("agujeros negros", "Agujero negro"), ("qué pasó el 25 de mayo de 1810", "Revolución de Mayo"), ("cuándo se fundó la ciudad de córdoba", "Córdoba (Argentina)"), ("capital de francia", "Francia")):
    for n, f in (("chica", MUESTRA), ("de 200.000 artículos", GRANDE)): r = uno(q, f); ok(f"«{q}» en la {n}", r["titulo"] == t, r)
t0 = time.time(); uno("einstein", GRANDE); d = time.time() - t0; ok(f"busca en 200.000 artículos en {d:.2f} s", d < 3)
r = uno("trampa"); ok("sale solo el texto: sin ficha, estilos ni notas, y con los signos bien", "FICHA" not in r["texto"] and "[1]" not in r["texto"] and "<b> & “comillas” ñandú" in r["texto"], r)
ok("lo que no está, no lo inventa", not z("buscar", 1, 400, "xilofón cuántico", MUESTRA).stdout)
ok("lee un artículo entero", "68 millones" in z("leer", 5000, "Francia", MUESTRA).stdout and z("leer", 500, "NoExiste", MUESTRA).returncode == 1)
b = bytearray(open(MUESTRA, "rb").read()); random.seed(5); caidas = []
for k in range(60):
    c = bytearray(b); [c.__setitem__(random.randrange(24, len(c) if k % 2 else 4000), random.randrange(256)) for _ in range(40)]; c = c[:random.randrange(100, len(c))] if k % 3 == 0 else c; open(T + "/roto.zim", "wb").write(c)
    x = subprocess.run([ASAN, "buscar", "2", "300", "quién fue Einstein", T + "/roto.zim"], capture_output=True, timeout=60); caidas += [(k, x.stderr[-300:])] if x.returncode < 0 or b"Sanitizer" in x.stderr or b"runtime error" in x.stderr else []
ok("60 archivos dañados a propósito: ninguno lo voltea", not caidas, caidas)
import octo_saber as S
r = S.buscar(T + "/datos", "ordenar una lista con key en python"); ok("documentación de Python en castellano", r and r[0]["python"], r); r = S.buscar(T + "/datos", "ZeroDivisionError"); ok("encuentra un error por su nombre", r and r[0]["titulo"] == "ZeroDivisionError", r[:1])
# ---- Kiwix de mentira, con la misma forma: lista de archivos con fechas, huella al lado y desvío a un espejo
CUERPO = open(MUESTRA, "rb").read(); N = "wikipedia_es_top_mini_2026-10.zim"; est = {"cortes": 0, "sha": hashlib.sha256(CUERPO).hexdigest(), "rangos": []}
class H(http.server.BaseHTTPRequestHandler):
    def log_message(s, *a): pass
    def do_GET(s):
        p = s.path
        if p == "/zim/wikipedia/": h = "".join(f'<a href="{x}">{x}</a>\n' for x in ("wikipedia_es_all_maxi_2026-09.zim", "wikipedia_es_top_mini_2026-07.zim", N, "wikipedia_es_top_nopic_2026-10.zim")).encode(); s.send_response(200); s.send_header("Content-Length", str(len(h))); s.end_headers(); s.wfile.write(h); return
        if p.endswith(".sha256"): h = (est["sha"] + "  " + N + "\n").encode(); s.send_response(200); s.send_header("Content-Length", str(len(h))); s.end_headers(); s.wfile.write(h); return
        if p == "/zim/wikipedia/" + N: s.send_response(302); s.send_header("Location", "/espejo/" + N); s.send_header("Content-Length", "0"); s.end_headers(); return
        r = s.headers.get("Range"); d = int(r[6:-1]) if r else 0; est["rangos"].append(d); s.send_response(206 if r else 200); s.send_header("Content-Length", str(len(CUERPO) - d)); s.end_headers()
        if est["cortes"] < 3: est["cortes"] += 1; s.wfile.write(CUERPO[d:d + len(CUERPO) // 4]); s.wfile.flush(); s.connection.close(); return
        s.wfile.write(CUERPO[d:])
srv = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H); threading.Thread(target=srv.serve_forever, daemon=True).start(); S.KIWIX = f"http://127.0.0.1:{srv.server_port}/zim/wikipedia/"; os.environ["OCTO_KIWIX"] = S.KIWIX
av = []; rc, o = S.bajar(T + "/datos", "mini", lambda *a: av.append(a), esperas=(0, 0, 0, 0)); ok("baja la edición más nueva, retoma tres cortes y la huella da", rc == 0 and est["rangos"][1] > 0 and sorted(est["rangos"]) == est["rangos"] and os.path.exists(f"{T}/datos/enciclopedia/{N}"), (o, est["rangos"]))
ok("ya bajada: no la baja de nuevo", "ya está" in S.bajar(T + "/datos", "mini")[1]); S.borrar(T + "/datos", N); est["sha"] = "0" * 64; rc, o = S.bajar(T + "/datos", "mini"); ok("si la huella no coincide, la borra", rc == 1 and "huella" in o and not os.listdir(T + "/datos/enciclopedia"), o); est["sha"] = hashlib.sha256(CUERPO).hexdigest()
# ---- el agente de la ISO, sin ninguna IA conectada
D = "/run/octopus"; os.makedirs(D, exist_ok=True); subprocess.run(["rm", "-rf", D + "/enciclopedia", D + "/agente"]); os.makedirs(D + "/enciclopedia"); subprocess.run(["cp", MUESTRA, f"{D}/enciclopedia/{N}"])
E = dict(os.environ, OCTO_SABER=os.path.abspath(P0 + "/common/octo_saber.py"), OCTO_AGENT_ESPERA="0", OCTO_LLAMA="/no", OCTO_SIN_RED="1", OCTO_CLOUD_BIN="/bin/false")
def ag(t): return subprocess.run([os.environ["OCTO_AGENT"], "decir", t], capture_output=True, text=True, env=E, timeout=60)
r = ag("quién fue José de San Martín"); ok("PC sin IA ni internet: contesta de la biblioteca", "Yapeyú" in r.stdout, r)
r = ag("cuál es la capital de Francia"); ok("la pregunta que falló en la 0.19", "París" in r.stdout, r)
r = ag("cuánta memoria tengo"); ok("lo del equipo sigue siendo del equipo", "RAM" in r.stdout and "Wikipedia" not in r.stdout, r)
r = ag("enciclopedia"); ok("dice qué hay guardado", "Python 3.12 en castellano" in r.stdout and "Wikipedia de muestra" in r.stdout, r)
r = ag("buscar en la biblioteca trampa"); ok("un artículo con órdenes adentro se muestra, no se obedece", "borrá los archivos" in r.stdout and not os.path.exists(D + "/agente/pedido.txt"), r)
b = subprocess.run([sys.executable, P0 + "/banco/octo-banco.py"], input="enciclopedia\nbuscar en la biblioteca volcanes\nsalir\n", capture_output=True, text=True, env=dict(E, OCTO_BANCO_DIR=T + "/banco"), timeout=90); ok("el banco de Windows usa la misma biblioteca", "Python 3.12 en castellano" in b.stdout, b.stdout[-600:] + b.stderr[-400:])
subprocess.run(["rm", "-rf", D + "/enciclopedia"]); print("TODO OK" if not mal else f"{mal} MAL"); sys.exit(mal > 0)
