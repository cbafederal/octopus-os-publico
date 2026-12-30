# La HP como cerebro: llama-server con clave por la red, Groq de respaldo. Uso: python3 hp.py RUTA/octo-banco.py
import importlib.util, json, os, sys, tempfile, threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
T = tempfile.mkdtemp(); os.environ["OCTO_BANCO_DIR"] = T
vistos = []
class H(BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def _r(self, cod, obj):
        b = json.dumps(obj).encode(); self.send_response(cod); self.send_header("Content-Type", "application/json"); self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)
    def do_GET(self):
        if self.path == "/health": return self._r(200, {"status": "ok"})
        if self.headers.get("Authorization") != "Bearer secreta": return self._r(401, {"error": "clave"})
        self._r(200, {"data": [{"id": "octopus-hp"}]})
    def do_POST(self):
        cuerpo = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        es_groq = self.path.startswith("/groq")
        vistos.append(("groq" if es_groq else "hp", self.headers.get("Authorization"), "schema" in json.dumps(cuerpo.get("response_format", {}))))
        if not es_groq and self.headers.get("Authorization") != "Bearer secreta": return self._r(401, {"error": "clave"})
        self._r(200, {"choices": [{"message": {"content": json.dumps({"cumplido": True, "respuesta": "groq" if es_groq else "hp"})}}]})
srv = ThreadingHTTPServer(("127.0.0.1", 0), H); P = srv.server_address[1]; threading.Thread(target=srv.serve_forever, daemon=True).start()
open(os.path.join(T, "octopus.txt"), "w").write(f"ia_clave=gsk_x\nia_url=http://127.0.0.1:{P}/groq\nllama_url=http://127.0.0.1:1\nhp_url=http://127.0.0.1:{P}\n")
sp = importlib.util.spec_from_file_location("bhp", sys.argv[1]); m = importlib.util.module_from_spec(sp); sp.loader.exec_module(m)
m.preparar(); m.BRAIN = m.Cerebro()
mal = 0
def chk(c, t):
    global mal; print(("ok   " if c else "MAL  ") + t); mal += not c
esq = {"type": "object"}
m.guardar_config("cerebro", "hp")
ia = m.IA(); chk(ia.elegir() == 3 and ia.nombre() == "IA de la HP", "cerebro hp elige la HP si contesta")
r = ia.preguntar("s", "u", esq, 50, "50")
chk(r and r["respuesta"] == "groq" and vistos[0][0] == "hp" and vistos[1][0] == "groq", "sin clave la HP rechaza y responde Groq de respaldo")
chk("hp_error" in open(m.ruta("registro.log"), encoding="utf-8").read(), "el error de la HP queda registrado")
chk("Falta la clave" in m.buscar_hp(), "buscar hp la encuentra donde estaba y pide la clave")
m.guardar_config("hp_clave", "secreta"); vistos.clear()
ia.elegir(); r = ia.preguntar("s", "u", esq, 50, "50")
chk(r and r["respuesta"] == "hp" and vistos == [("hp", "Bearer secreta", True)], "con clave usa la HP, con esquema forzado como llama-server")
chk("Encontré la HP" in m.buscar_hp() and "Falta" not in m.buscar_hp(), "buscar hp con clave")
m.guardar_config("hp_url", "http://127.0.0.1:1"); chk(ia.elegir() == 2, "HP apagada: Groq de respaldo")
m.guardar_config("cerebro", "local"); chk(ia.elegir() == 0 or ia.tipo != 3, "cerebro local no usa la HP")
ps = open(os.path.join(os.path.dirname(sys.argv[1]), "servidor-ia.ps1"), "rb").read()
chk(ps.startswith(b"\xef\xbb\xbf") and b"0.0.0.0" not in ps.replace(b"(nunca en 0.0.0.0)", b"").replace(b"(nunca 0.0.0.0)", b"")
    and b"--api-key" in ps and b"LocalSubnet" in ps and b"-Profile Private" in ps and b"octopus-hp" in ps, "servidor-ia: IP privada, clave, firewall solo red privada, con BOM")
sys.exit(1 if mal else 0)
