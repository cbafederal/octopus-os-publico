#!/usr/bin/env python3
"""IA de guion para probar octo-banco: habla como llama-server (/health, /v1/chat/completions) y como Groq (/groq).
Responde según el rol del prompt de sistema, sacando la próxima respuesta de cada cola del guion (JSON)."""
import json, sys, time
from http.server import BaseHTTPRequestHandler, HTTPServer
GUION = json.load(open(sys.argv[2], encoding="utf-8"))
LOG = open(sys.argv[3], "a", encoding="utf-8")
ROLES = [("Sos el arquitecto", "plano"), ("Sos el programador por partes", "parte"), ("Sos el lector", "lectura"), ("Sos el corrector", "arreglo"),
         ("Sos OCTOPUS,", "plan"), ("Sos el verificador", "verif"), ("Sos el programador", "prog"), ("Sos el revisor", "rev")]
class H(BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def _r(self, cod, obj):
        b = json.dumps(obj).encode(); self.send_response(cod); self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)
    def do_GET(self): self._r(200, {"status": "ok"})
    def do_POST(self):
        q = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        sis = q["messages"][0]["content"]; rol = next(r for p, r in ROLES if sis.startswith(p))
        via = "groq" if self.path.startswith("/groq") else "local"
        if via == "groq": assert "Respondé SOLO con un objeto JSON" in sis and q.get("model") and self.headers.get("Authorization", "").startswith("Bearer gsk_")
        else: assert "schema" in q["response_format"]
        LOG.write(f"{via} {rol}\n"); LOG.flush()
        cola = GUION.get(rol) or [{"cumplido": True, "respuesta": "Listo."}]
        r = cola.pop(0) if len(cola) > 1 else cola[0]
        c = json.dumps(r, ensure_ascii=False)
        if not q.get("stream"):
            return self._r(200, {"choices": [{"message": {"content": c}}]})
        LOG.write(f"{via} stream\n"); LOG.flush()
        self.send_response(200); self.send_header("Content-Type", "text/event-stream"); self.end_headers()
        for i in range(0, len(c), 40):
            self.wfile.write(("data: " + json.dumps({"choices": [{"delta": {"content": c[i:i + 40]}}]}) + "\n\n").encode()); self.wfile.flush(); time.sleep(float(__import__("os").environ.get("FALSA_PAUSA", "0.03")))
        self.wfile.write(b"data: [DONE]\n\n")
HTTPServer(("127.0.0.1", int(sys.argv[1])), H).serve_forever()
