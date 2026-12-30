#!/usr/bin/env python3
"""Sitio de modelos de mentira que corta la bajada. Uso: sitio.py ARCHIVO  (imprime el puerto)"""
import http.server, sys
D = open(sys.argv[1], "rb").read(); cortes = {}
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(s, *a): pass
    def do_GET(s):
        p = s.path; r = s.headers.get("Range"); d = int(r[6:-1]) if r else 0
        if p.startswith("/zim/"):                                              # Kiwix de mentira
            t = "".join(f'<a href="{x}">{x}</a>' for x in ("wikipedia_es_top_mini_2026-07.zim", "wikipedia_es_top_mini_2026-10.zim", "wikipedia_es_top_nopic_2026-10.zim")) if p == "/zim/" else __import__("hashlib").sha256(D).hexdigest() + "  x" if p.endswith(".sha256") else None
            if t is None and "2026-10" in p: p = "/cdn"
            else: b = (t or "").encode(); s.send_response(200 if t else 404); s.send_header("Content-Length", str(len(b))); s.end_headers(); s.wfile.write(b); return
        if p == "/nada": s.send_response(404); s.send_header("Content-Length", "0"); s.end_headers(); return
        if p == "/corta": s.send_response(302); s.send_header("Location", "/cdn"); s.send_header("Content-Length", "0"); s.end_headers(); return
        if p == "/sigue" and d != len(D) // 2: s.send_error(500, "empezo de nuevo"); return
        if p == "/sinrango": d, r = 0, None
        b = (D[:-1] + b"x" if p == "/trucho" else D)[d:]; s.send_response(206 if r else 200); s.send_header("Content-Length", str(len(b)))
        if r: s.send_header("Content-Range", f"bytes {d}-{len(D)-1}/{len(D)}")
        s.end_headers()
        if p == "/cdn" and cortes.setdefault(p, 0) < 3: cortes[p] += 1; s.wfile.write(b[:len(b) // 3]); s.wfile.flush(); s.connection.close(); s.close_connection = True; return
        s.wfile.write(b)
h = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H); print(h.server_port, flush=True); h.serve_forever()
