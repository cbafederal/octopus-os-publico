"""¿Elige bien el brazo y reconoce una urgencia? Con pedidos que escribieron otras IAs (casos-*.json). Solo se usan para medir: no van en la imagen. Uso: elegir.py [-v]"""
import glob, json, os, sys
A = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, A + "/../../common"); os.environ["OCTO_RUN"] = "/tmp"; import octo_saber as S
N = {"PYTHON": 2, "ENCICLOPEDIA": 5, "SALUD": 6, "ESTUDIO": 7}; malo = 0
for f in sorted(glob.glob(A + "/casos-*.json")):
    urg = [0, 0]; falsa = []; no = []; bien = tot = 0; mal = []
    for c in json.load(open(f, encoding="utf-8"))["a"]:
        t, b = c["pedido"], {N[x] for x in c["brazos"] if x in N}; u = bool(S.urgencia(t))
        if c["urgencia"]: urg[1] += 1; urg[0] += u; u or no.append(t)
        elif u: falsa.append(t)
        va = [6] if u else S.brazos_para("/nada", t) if S.es_salud(t) or S.es_pregunta(t) else []
        if b and c["tipo"] == "info": tot += 1; k = bool(va) and va[0] in b or not va and b == {2}; bien += k; k or mal.append(f"{t} → {va or 'charla'} (era {sorted(b)})")
        elif not c["brazos"] and va == [6]: falsa.append(t)
    print(f"{os.path.basename(f)}: urgencias {urg[0]}/{urg[1]} · falsas alarmas {len(falsa)} · brazo bien elegido {bien}/{tot}"); malo += len(no)
    if "-v" in sys.argv: print("  se le escapan:", no, "\n  falsas:", falsa, "\n  brazo:", *mal, sep="\n    ")
