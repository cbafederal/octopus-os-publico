#!/usr/bin/env python3
"""IA falsa para las pruebas: hace de octo-cloud. Contesta la próxima respuesta de $GUION (JSON) y anota el pedido."""
import json, os, sys, time; time.sleep(float(os.environ.get("NUBE_LENTA", "0")))
if sys.argv[1:2] == ["hora"] and os.path.exists("/octopus/bin/octo-cloud.real"): os.execv("/octopus/bin/octo-cloud.real", ["octo-cloud"] + sys.argv[1:])   # la hora va por el verdadero
g = os.environ["GUION"]; q = json.load(open(g)); ped = sys.stdin.read()
open(g + ".pedidos", "a").write(ped + "\n=====\n")
if not q: print("La IA respondió con error 429: límite"); sys.exit(1)
r = q.pop(0); json.dump(q, open(g, "w"))
print("La IA respondió con error 429: límite" if r is None else r if isinstance(r, str) else json.dumps(r, ensure_ascii=False))
