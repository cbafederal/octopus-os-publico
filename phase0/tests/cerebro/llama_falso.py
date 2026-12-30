#!/usr/bin/env python3
"""llama-server de mentira: contesta lo que diga $GUION_LOCAL y dice la velocidad de $VELOCIDAD (JSON: parte del nombre del modelo → [lee, escribe]). «no_carga» en el nombre = se cierra solo; con placa y «grande» = no entra."""
import json, os, sys, time
from http.server import BaseHTTPRequestHandler, HTTPServer
a = sys.argv
if "--list-devices" in a: print("Available devices:\n  Vulkan0: NVIDIA GeForce RTX 3050 (NVK AD107) (6144 MiB, 5900 MiB free)"); sys.exit()
v = lambda k: a[a.index(k) + 1] if k in a else ""
m = os.path.basename(v("-m")); open("/tmp/c19/args.log", "a").write(" ".join(a[1:]) + "\n")
if "no_carga" in m or ("placa_no" in m and v("-dev") != "none"): sys.exit(1)
vel = next((x for k, x in json.loads(os.environ.get("VELOCIDAD", "{}")).items() if k in m), [90, 12]); G = os.environ.get("GUION_LOCAL", "/tmp/c19/local.json")
class H(BaseHTTPRequestHandler):
    def r(s, o, c=200): b = json.dumps(o).encode(); s.send_response(c); s.send_header("Content-Length", str(len(b))); s.end_headers(); s.wfile.write(b)
    def do_GET(s): s.r({"status": "ok"})
    def do_POST(s):
        c = s.rfile.read(int(s.headers["Content-Length"])).decode()
        if s.path.startswith("/slots"):
            d = v("--slot-save-path"); f = d + json.loads(c)["filename"]
            if "save" in s.path: open(f, "w").write("x")
            return s.r({}, 200 if os.path.exists(f) else 400)
        open("/tmp/c19/local.log", "a").write(c + "\n"); q = json.load(open(G)) if os.path.exists(G) else []
        x = q.pop(0) if q and "contame en dos renglones" not in c else "ok"
        if x != "ok": json.dump(q, open(G, "w"))
        s.r({"choices": [{"message": {"content": x if isinstance(x, str) else json.dumps(x)}}], "timings": {"prompt_per_second": vel[0], "predicted_per_second": vel[1]}})
    def log_message(s, *a): pass
class S(HTTPServer): allow_reuse_address = True
S(("127.0.0.1", int(v("--port"))), H).serve_forever()
