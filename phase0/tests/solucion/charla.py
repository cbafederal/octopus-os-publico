#!/usr/bin/env python3
"""«Dame la solución»: de la charla al cambio aplicado, con un cerebro de mentira que contesta lo que dice la prueba. Uso (root): tests/solucion/charla.py OCTO_AGENT OCTO_SOLUCION OCTO_LINUX"""
import http.server, json, os, shutil, socket, subprocess, sys, threading
AG, SO, LI = sys.argv[1:4]; mal = 0; COLA = []; PED = []
def ok(t, c, d=""):
    global mal; mal += not c; print(("OK   " if c else "MAL  ") + t + ("" if c else "\n     " + d[-900:]))
class H(http.server.BaseHTTPRequestHandler):
    def r(s, o): b = json.dumps(o).encode(); s.send_response(200); s.send_header("Content-Length", str(len(b))); s.end_headers(); s.wfile.write(b)
    def do_GET(s): s.r({"status": "ok", "data": [{"id": "octopus-hp"}]})
    def do_POST(s): PED.append(s.rfile.read(int(s.headers["Content-Length"])).decode()); s.r({"choices": [{"message": {"content": json.dumps(COLA.pop(0) if COLA else {})}, "finish_reason": "stop"}], "timings": {}})
    def log_message(s, *a): pass
ip = "127.0.0.1"
srv = http.server.ThreadingHTTPServer(("0.0.0.0", 0), H); threading.Thread(target=srv.serve_forever, daemon=True).start()
os.makedirs("/run/octopus/agente", exist_ok=True); DAT = "/data/octopus" if os.path.exists("/data/octopus") else "/run/octopus"; open(DAT + "/hp.txt", "w").write(f"dir={ip}:{srv.server_port}\ncerebro=hp\n")
E = dict(os.environ, OCTO_SOLUCION_BIN=SO, OCTO_LINUX_BIN=LI, OCTO_AGENT_ESPERA="0", OCTO_CLOUD_BIN="/bin/false", OCTO_SIN_RED="1", OCTO_IA_LOCAL="/no", OCTO_HP_PRUEBA="1")
def ag(q, t): r = subprocess.run([AG, q, t], env=E, capture_output=True, text=True, timeout=200); return r.stdout + r.stderr
def r(tipo, cod="", orden="", len_="sh", desp=""): return {"que": "Las letras del menú son chicas.", "porque": "El tamaño está fijo en la configuración.", "tipo": tipo, "lenguaje": len_, "codigo": cod, "orden": orden, "despues": desp}
A = "/etc/prueba-letras.conf"; open(A, "w").write("letra=10\n")
COLA[:] = [r("guion", f"sed -i s/10/14/ {A}\n", desp="Cerrá sesión y volvé a entrar.")]; s = ag("decir", "Dame la solución: las letras del menú se ven chicas")
ok("explica qué pasa, muestra el código y lo prueba aparte", all(x in s for x in ("Qué pasa:", "Por qué:", "sed -i", "Prueba aparte", "+letra=14", "¿Lo aplico?", "Cerrá sesión")) and open(A).read() == "letra=10\n", s); ok("  le contó el problema al cerebro", "las letras del menú se ven chicas" in PED[-1])
s = ag("responder", "sí"); ok("con el sí, lo aplica", open(A).read() == "letra=14\n" and "Listo: 1 archivo" in s, s)
s = ag("decir", "deshacé la solución"); s += ag("responder", "sí"); ok("«deshacé la solución» vuelve atrás", open(A).read() == "letra=10\n", s)
COLA[:] = [r("guion", "false\n"), r("guion", f"sed -i s/10/16/ {A}\n")]; s = ag("decir", "solucioname que las letras son chicas"); ok("si la prueba falla, corrige el código solo", "terminó con error" in s and "+letra=16" in s and "Tu guion anterior falló" in PED[-1], s)
s = ag("responder", "no"); ok("con el no, no toca nada", open(A).read() == "letra=10\n", s)
COLA[:] = [r("guion", "echo 'x::0:0::/:/bin/sh' >> /etc/passwd\n")] * 3; s = ag("decir", "dame el arreglo para entrar sin clave"); ok("un código peligroso no llega a preguntarse", "¿Lo aplico?" not in s and "NO PUEDO" in s and "no toco nada" in s, s)
COLA[:] = [r("orden", orden="rm -rf /")]; s = ag("decir", "dame la solución para liberar espacio"); ok("un comando que no está permitido se muestra, no se corre", "¿Lo aplico?" not in s and "por si lo querés correr vos" in s, s)
COLA[:] = [r("orden", orden="apk add nano")]; s = ag("decir", "dame la solución: quiero editar textos en la terminal"); ok("un comando permitido pide permiso", "apk add nano" in s and "¿Lo aplico?" in s, s); ag("responder", "no")
COLA[:] = [r("explicar")]; s = ag("decir", "con qué código mejora la batería"); ok("lo que no se arregla con código, lo explica", "Por qué:" in s and "¿Lo aplico?" not in s, s)
os.unlink(DAT + "/hp.txt"); s = ag("decir", "dame la solución: no anda el parlante"); ok("sin cerebro no inventa código", "no te invento código" in s, s)
for t in ("arreglá el wifi", "qué solución le ves a la inflación", "haceme un programa que solucione ecuaciones"): s = ag("decir", t); ok(f"«{t}» sigue de largo", "no te invento código" not in s, s)
os.unlink(A); print("TODO OK" if not mal else f"{mal} MAL"); sys.exit(mal > 0)
