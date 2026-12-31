#!/usr/bin/env python3
"""El cerebro se cae mientras escribe un programa. Cerebro de mentira en el puerto de la IA local; el programa corre en la jaula de verdad si la hay. Uso (root): tests/resolver/cortada.py OCTO_AGENT"""
import http.server, json, os, socket, subprocess, sys, threading, time
AG = sys.argv[1]; mal = 0; COLA = []; PED = []; srv = None; PTO = 18099
def ok(t, c, d=""):
    global mal; mal += not c; print(("OK   " if c else "MAL  ") + t + ("" if c else "\n     " + d[-1500:]))
class H(http.server.BaseHTTPRequestHandler):
    def r(s, o): b = json.dumps(o).encode(); s.send_response(200); s.send_header("Content-Length", str(len(b))); s.end_headers(); s.wfile.write(b)
    def do_GET(s): s.r({"status": "ok"})
    def do_POST(s):
        PED.append(s.rfile.read(int(s.headers["Content-Length"])).decode()); x = COLA.pop(0) if COLA else {}
        if x in ("caer", "morir"):                                  # se cae sin contestar; con «caer» vuelve a los 3 s, como con octo-infer
            threading.Thread(target=bajar, args=(3 if x == "caer" else 0,)).start(); time.sleep(.5); s.close_connection = True; return
        s.r({"choices": [{"message": {"content": x if isinstance(x, str) else json.dumps(x)}, "finish_reason": "stop"}]})
    def log_message(s, *a): pass
def subir():
    global srv; http.server.ThreadingHTTPServer.allow_reuse_address = True; srv = http.server.ThreadingHTTPServer(("127.0.0.1", PTO), H); threading.Thread(target=srv.serve_forever, daemon=True).start()
def bajar(vuelve):
    srv.shutdown(); srv.server_close()
    if vuelve: time.sleep(vuelve); subir()
def prog(cod): return {"posible": True, "explicacion": "Suma el IVA.", "nombre": "precio_con_iva", "descripcion": "Suma el IVA", "codigo": cod, "pruebas": [{"precio": "100"}, {"precio": "1500"}],
    "ventana": {"titulo": "Precio con IVA", "icono": "$", "categoria": "Cálculos", "texto_boton": "Calcular", "campos": [{"id": "precio", "tipo": "numero", "etiqueta": "Precio", "ejemplo": "100"}]}}
MALO = prog("print(1/0)\n"); BIEN = prog("print('Total: 121')\n"); SI = {"cumplido": True, "respuesta": "Da bien."}
DAT = "/data/octopus" if os.path.exists("/data/octopus") else "/run/octopus"; os.makedirs("/run/octopus/agente", exist_ok=True); open(DAT + "/hp.txt", "w").write("cerebro=local\n")
E = dict(os.environ, OCTO_IA_PUERTO=str(PTO), OCTO_CLOUD_BIN="/bin/false", OCTO_AGENT_ESPERA="1", OCTO_SIN_RED="1", OCTO_IA_LOCAL="/no", OCTO_ESPERA_CEREBRO="12")
def pedir(*cola, q="haceme un programa que sume el IVA a un precio"):
    for _ in range(50):                                             # que el cerebro de mentira esté prendido al empezar cada caso
        with socket.socket() as c:
            if not c.connect_ex(("127.0.0.1", PTO)): break
        time.sleep(.1)
    else: subir()
    COLA[:] = cola; PED.clear(); r = subprocess.run([AG, "decir", q], env=E, capture_output=True, text=True, timeout=400); return r.stdout + r.stderr
CRUDO = ("Traceback", 'File "', "<module>"); subir()
s = pedir(MALO, "caer", BIEN, SI); ok("se corta al corregir y vuelve: la espera, repite el pedido y termina", len(PED) == 4 and PED[1] == PED[2] and "precio_con_iva" in s and "guard" in s.lower() and "Se me cortó" not in s, f"{len(PED)} pedidos\n{s}")
subprocess.run([AG, "responder", "no"], env=E, capture_output=True)
s = pedir("caer", BIEN, SI); ok("se corta al escribir la primera versión y vuelve: también termina", len(PED) == 3 and "precio_con_iva" in s, s); subprocess.run([AG, "responder", "no"], env=E, capture_output=True)
s = pedir(*[MALO] * 5); ok("cinco intentos malos: lo explica en un renglón, sin el error crudo", "Lo intenté 5 veces" in s and "ZeroDivisionError" in s and not any(x in s for x in CRUDO), s)
s = pedir(MALO, "morir"); ok("se corta y no vuelve: lo dice claro, sin el error crudo de Python", "Se me cortó la IA local" in s and "intento 2 de 5" in s and not any(x in s for x in CRUDO + ("ZeroDivision", "Lo intenté")), s); print("     " + s.strip().replace("\n", "\n     ")[-420:])
g = open(DAT + "/registro.log").read() if os.path.exists(DAT + "/registro.log") else ""; ok("el detalle queda en el registro", "ZeroDivisionError" in g, g)
# el cerebro chico (4 GB de RAM) escribe por otro camino: octo_aprende.medida, con dos ejemplos del dueño
CH = "/run/octopus/ia-local-prueba.txt"; open(CH, "w").write("estado=lista\nnivel=2\ncompacto=1\n"); E["OCTO_IA_LOCAL"] = CH
Q = "creá un programa que duplique un número y le sume uno\nejemplo: 3 => 7\nejemplo: 10 => 21"; NOM = {"titulo": "Doble más uno", "datos": ["Número"]}; F = "```python\ndef resolver(numero):\n    return numero * 2 + 1\n```"; FM = "```python\ndef resolver(numero):\n    return numero / 0\n```"
no = lambda: subprocess.run([AG, "responder", "no"], env=E, capture_output=True)
s = pedir(NOM, F, q=Q); ok("cerebro chico: sin cortes, escribe el programa", "Lo escribí yo" in s, s); no()
s = pedir(NOM, "caer", F, q=Q); ok("cerebro chico: se corta y vuelve, lo espera y termina", "Lo escribí yo" in s and len(PED) == 3, f"{len(PED)} pedidos\n{s}"); no()
s = pedir(NOM, *[FM] * 7, q=Q); ok("cerebro chico: siete intentos malos, sin el error crudo", "Probé 7 veces" in s and "ZeroDivisionError" in s and not any(x in s for x in CRUDO), s)
s = pedir(NOM, "morir", q=Q); ok("cerebro chico: se corta y no vuelve, lo dice claro", "Se me cortó la IA" in s and not any(x in s for x in CRUDO), s); print("     " + s.strip().replace("\n", "\n     ")[-420:])
os.unlink(CH); os.unlink(DAT + "/hp.txt"); print("TODO OK" if not mal else f"{mal} MAL"); sys.exit(mal > 0)
