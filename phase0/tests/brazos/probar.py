"""Prueba de los brazos con pendrives de mentira (archivos montados), un Kiwix y un Hugging Face locales que se cortan a propósito. Root. Uso: probar.py OCTO-ZIM"""
import hashlib, http.server, json, os, re, shutil, subprocess, sys, tempfile, threading, time
A = os.path.dirname(os.path.abspath(__file__)); F = os.path.join(A, "..", ".."); T = tempfile.mkdtemp(); W = T + "/web"; RUN = T + "/run"; os.makedirs(RUN); mal = 0; cortes = {"n": 0}
def ok(q, si):
    global mal; print(("ok   " if si else "MAL  ") + q, flush=True); mal += not si
Z = open(F + "/biblioteca/python-es.zim", "rb").read()
def poner(r, b): os.makedirs(os.path.dirname(W + "/" + r), exist_ok=True); open(W + "/" + r, "wb").write(b)
sys.path.insert(0, F + "/common"); import octo_brazos as O
CHICO = ("wikipedia/wikipedia_es_medicine_maxi", "stack_exchange/es.stackoverflow.com_mul_all", "wiktionary/wiktionary_es_all")          # las que publica el Kiwix de mentira; las demás no contestan
for r in CHICO:
    for f in ("2025-01", "2026-10"): poner(f"zim/{r}_{f}.zim", Z); poner(f"zim/{r}_{f}.zim.sha256", (hashlib.sha256(Z).hexdigest() + "  x\n").encode())
poner("zim/wiktionary/wiktionary_es_all_2026-10.zim.sha256", b"0" * 64 + b"  x\n")                 # huella que no coincide
g = os.urandom(3 << 20); poner("hf/chico.gguf", g)
open(T + "/cerebros.txt", "w").write("".join(f"{i}\t3\t{r}\tx\t{a}\t{hashlib.sha256(g).hexdigest()}\thttp://127.0.0.1:8931/hf/chico.gguf\tpara probar\n" for i, r, a in (("chico", 1000, "c.gguf"), ("coder-chico", 1000, "k.gguf"), ("grande", 900000, "m.gguf"), ("mini", 500, "n.gguf"))))
class S(http.server.BaseHTTPRequestHandler):
    def log_message(s, *a): pass
    def do_GET(s):
        p = W + s.path
        if os.path.isdir(p): b = "".join(f'<a href="{n}">{n}</a>\n' for n in os.listdir(p)).encode(); d = 0
        elif os.path.exists(p): b = open(p, "rb").read(); d = int((re.match(r"bytes=(\d+)-", s.headers.get("Range", "")) or [0, 0])[1])
        else: s.send_error(404); return
        s.send_response(206 if d else 200); s.send_header("Content-Length", str(len(b) - d)); s.end_headers(); b = b[d:]
        if len(b) > 2 << 20 and cortes["n"] < 4: cortes["n"] += 1; b = b[: 1500000 + cortes["n"]]          # se corta en el medio
        s.wfile.write(b)
http.server.ThreadingHTTPServer.handle_error = lambda *a: None; srv = http.server.ThreadingHTTPServer(("127.0.0.1", 8931), S); threading.Thread(target=srv.serve_forever, daemon=True).start()
P = [T + f"/{n}" for n in ("uno", "dos", "tres")]
for p, m in zip(P, (60, 300, 60)): subprocess.run(f"truncate -s {m}M {p}; mkfs.ext4 -q -m 0 {p}", shell=True, check=True)
subprocess.run(f"mkdir {T}/m; mount -o loop {P[0]} {T}/m; echo hola > {T}/m/foto.txt; umount {T}/m; dd if=/dev/zero of={P[2]} bs=1k count=8 conv=notrunc 2>/dev/null", shell=True, check=True)
# el catálogo real pesa GB: acá las mismas partes, con el peso de los archivos de prueba, y sin las bibliotecas (van a PyPI de verdad)
open(T + "/br.py", "w").write(f"""import sys; sys.path.insert(0, {F + '/common'!r}); import octo_brazos as O, os
for n, (a, b, its) in list(O.BRAZOS.items()): O.BRAZOS[n] = (a, b, [dict(i, mb=6) if i['tipo'] == 'base' else i for i in its if i['tipo'] in ('cerebro', 'copia') or i.get('ruta') in {CHICO!r}])
real = O.Brazos.lugar
def lugar(s, it):
    l = [x for x in s.mios() if (x['id'] != 'uno' or it['tipo'] != 'cerebro')]; return next(iter(l), None)
O.Brazos.lugar = lugar; O.Brazos.minimo = lambda s: 0; O.Brazos().servicio()
""")
E = dict(os.environ, OCTO_RUN=RUN, OCTO_KIWIX_RAIZ="http://127.0.0.1:8931/zim/", OCTO_CEREBROS=T + "/cerebros.txt", OCTO_PARTE_MB="2", OCTO_BRAZOS_PRUEBA=":".join(P), OCTO_ZIM=os.path.abspath(sys.argv[1]), OCTO_BRAZOS=RUN + "/brazos")
# el reparto, con los pesos de verdad
b = O.Brazos(); ram = [4000]; O.ram_mb = lambda: ram[0]; O.CEREBROS = F + "/infer/cerebros.txt"; O.donde = lambda a: False
def reparto(m, *gb):
    ram[0] = m; b.__init__(); b.discos = [dict(id=f"p{i}", serie=f"p{i}", nombre=f"P{i}", estado="brazo", libre_mb=int(g * 1000)) for i, g in enumerate(gb)]; r = []
    for _, _, it in sorted(b.items, key=lambda t: (O.orden(t[0], t[2]), t[1])):
        x = b.lugar(it)
        if x: x["libre_mb"] -= O.peso(it); r.append(O.clave(it))
    return r, sum(O.peso(i) for _, _, i in b.items)
r, tot = reparto(4000, 7.4); ok(f"8 GB: entra lo esencial ({len(r)} partes)", r[:6] == ["copia", "chico", "python", "wikipedia/wikipedia_es_medicine_maxi", "stack_exchange/es.stackoverflow.com_mul_all", "coder-chico"])
ok(f"4 GB de RAM: todo pesa {tot / 1000:.1f} GB, sin los cerebros grandes", tot < 26000 and "grande" not in r and "mini" not in r); r, _ = reparto(4000, 29.5); ok("uno de 32 GB lleva todos los brazos", len(r) == len(b.items))
ok(f"lo mínimo para que un pendrive sirva: {b.minimo()} MB", 150 < b.minimo() < 1000); r, _ = reparto(16000, 14.5, 29); ok("16 GB de RAM: dos pendrives, todo repartido", len(r) == len(b.items) and "grande" in r)
# con un lugar elegido se escribe solo ahí
O.lugar_guardado = lambda: dict(serie="p1"); ram[0] = 4000; b.__init__(); b.discos = [dict(id=f"p{i}", serie=f"p{i}", nombre=f"P{i}", estado="brazo", libre_mb=g) for i, g in enumerate((60000, 2000))]
falta = [(n, it) for n, _, it in sorted(b.items, key=lambda t: (O.orden(t[0], t[2]), t[1]))]; dd = [b.lugar(it) for _, it in falta]; ok("elegido uno, no escribe en el otro aunque tenga más lugar", any(dd) and None in dd and all(x is None or x["id"] == "p1" for x in dd))
v = b.entra(b.discos[0], falta), b.entra(b.discos[1], falta); ok(f"dice cuánto entra: {v[0]['entra_mb']} de {v[0]['todo_mb']} MB, y en el chico {v[1]['entra_mb']}", v[0]["entra_mb"] == v[0]["todo_mb"] and v[0]["esencial"] and 0 < v[1]["entra_mb"] < 2000 and not v[1]["esencial"])
RV = O.RUN; O.RUN = T + "/lleno"; O.AVISO = O.RUN + "/brazos-aviso"; O.BASE = O.RUN + "/b"; os.makedirs(O.BASE); O.lugar_guardado = lambda: dict(serie="p1", nombre="P1"); b.discos[1]["libre_mb"] = 60; e = b.estado()
ok("si se llena, lo dice, en la barra también, y no sigue solo en el otro: " + e["paso"]["titulo"], e["paso"]["tipo"] == "lugar" and "Se llenó «P1»" in open(O.AVISO).read() and b.proximo() is None); O.RUN = RV
p = subprocess.Popen([sys.executable, T + "/br.py"], env=E)
est = lambda: json.load(open(RUN + "/brazos.json"))
def pedir(**k): f = f"{RUN}/brazos-pedidos/{time.time()}"; open(RUN + "/p.n", "w").write(json.dumps(k)); os.rename(RUN + "/p.n", f)
def hasta(q, fn, s=60):
    for _ in range(s * 2):
        time.sleep(.5)
        try:
            if fn(est()): ok(q, True); return
        except (OSError, ValueError, KeyError): pass
    ok(q, False); print(json.dumps(est(), ensure_ascii=False)[:1800])
b = lambda e, n: e["brazos"][n - 1]; B = RUN + "/brazos/"; D = lambda e: {x["id"]: x for x in e["pendrives"]}; ro = lambda d: bool(os.statvfs(B + d).f_flag & os.ST_RDONLY)
try:
    hasta("ve los pendrives y pregunta dónde", lambda e: e["paso"]["tipo"] == "cargar" and [x["estado"] for x in e["pendrives"]] == ["libre", "libre", "no"]); ok("avisa en la barra que le falta", os.path.exists(RUN + "/brazos-falta"))
    ok("el que no tiene formato conocido no se toca", "no lo toco" in est()["pendrives"][2]["aviso"]); ok("sin permiso, está montado solo para leer", ro("uno") and not os.path.exists(B + "uno/OCTOPUS"))
    pedir(accion="no", disco="uno"); hasta("«ahora no»: no insiste y se va el punto", lambda e: not os.path.exists(RUN + "/brazos-falta"))
    def habla(f): return subprocess.run([sys.executable, F + "/common/octo_brazos.py", "hablar", f], env=E, capture_output=True, text=True).stdout.strip()
    h = habla("donde guardas los brazos"); ok("hablando: dice los lugares, lo libre y lo que ocupa", h.startswith("DECIR") and "Pendrive uno" in h and "ocupa" in h); h = habla("guarda los brazos en el pendrive"); ok("hablando: con dos pendrives no adivina", h.startswith("DECIR") and "más de uno" in h)
    h = habla("guarda los brazos en el disco de windows"); ok("hablando: si no hay Windows, lo dice", "No veo ese lugar" in h); h = habla("carga los brazos en el pendrive dos"); ok("hablando: pide el sí antes de tocar nada", h.startswith("PREGUNTA\tdos\t") and not os.path.exists(B + "dos/OCTOPUS"))
    h = subprocess.run([sys.executable, F + "/common/octo_brazos.py", "elegir", "dos"], env=E, capture_output=True, text=True).stdout; ok("con el sí, lo elige: " + h.strip()[:60], "van a «Pendrive dos»" in h); ok("queda anotado", json.load(open(RUN + "/brazos-lugar.json"))["nombre"] == "Pendrive dos"); hasta("carga solo varios brazos en el mismo pendrive, con cortes en el medio", lambda e: b(e, 1)["estado"] == b(e, 2)["estado"] == b(e, 6)["estado"] == b(e, 8)["estado"] == "listo", 90); ok("hubo cortes de verdad", cortes["n"] >= 3)
    fs = sorted(x for x in os.listdir(B + "dos/OCTOPUS/enciclopedia") if "medicine" in x); ok("en FAT32 quedó en tramos y con índice: " + " ".join(x[-10:] for x in fs), sum(".zima" in x and "indice" not in x for x in fs) == 3 and not any("parcial" in x or "2025-01" in x for x in fs))
    ok("los tramos juntos son el original", b"".join(open(B + "dos/OCTOPUS/enciclopedia/" + x, "rb").read() for x in fs if "indice" not in x) == Z)
    hasta("una base dañada se tira, avisa, y las demás quedan", lambda e: b(e, 7)["estado"] == "error" and "dañado" in b(e, 7)["aviso"]); hasta("al terminar queda para leer nada más", lambda e: ro("dos"))
    r = subprocess.run([sys.executable, F + "/common/octo_saber.py", "buscar", T + "/nada", "despliegues de lista"], env=dict(E, OCTO_ENCICLOPEDIAS="/nada"), capture_output=True, text=True); ok("OCTOPUS busca en el brazo y dice de dónde sale", "Despliegues" in r.stdout and "(de " in r.stdout)
    e = est(); c = {x["id"]: x for x in e["cerebros"]}; ok("sabe qué cerebro entra en esta máquina", c["chico"]["entra"] and c["chico"]["esta"] and not c["grande"]["entra"]); ok("avisó a octo-infer", os.path.exists(RUN + "/ia-cambiar"))
    open(RUN + "/brazos-usados", "w").write("2 6"); hasta("brillan los que usó de verdad", lambda e: [x["n"] for x in e["brazos"] if x["usando"]] == [2, 6])
    pedir(accion="cargar", disco="uno"); hasta("se suma el segundo pendrive", lambda e: D(e)["uno"]["estado"] == "brazo"); ok("la foto del dueño sigue", open(B + "uno/foto.txt").read() == "hola\n")
    pedir(accion="sacar", disco="dos"); hasta("se puede sacar", lambda e: D(e)["dos"]["estado"] == "sacar" and not os.path.ismount(B + "dos")); ok("octo-infer sabe que no lo use", os.path.exists(RUN + "/brazos-no/dos"))
    os.rename(P[1], P[1] + "x"); time.sleep(5); os.rename(P[1] + "x", P[1]); pedir(accion="cargar", disco="dos"); hasta("al volver a enchufarlo lo reconoce solo", lambda e: D(e)["dos"]["estado"] == "brazo" and b(e, 1)["estado"] == "listo")
    hasta("lo saca con el botón: no es un aviso", lambda e: not os.path.exists(RUN + "/brazos-aviso") or not open(RUN + "/brazos-aviso").read())
    os.rename(P[1], P[1] + "x"); hasta("lo sacan de golpe: avisa en la pantalla y en la barra", lambda e: e["paso"]["tipo"] == "saco" and "Pendrive dos" in e["paso"]["titulo"] and "Se desconectó" in open(RUN + "/brazos-aviso").read()); os.rename(P[1] + "x", P[1]); hasta("vuelve: se va el aviso y sigue solo", lambda e: e["paso"]["tipo"] != "saco" and D(e)["dos"]["estado"] == "brazo" and not open(RUN + "/brazos-aviso").read())
    pedir(accion="cargar", disco="../x"); pedir(accion="cargar", disco="tres"); pedir(accion="borrar", disco="uno"); time.sleep(3); ok("un pedido raro no hace nada", D(est())["tres"]["estado"] == "no" and p.poll() is None)
finally:
    p.terminate(); p.wait(); subprocess.run(f"umount {B}* 2>/dev/null; losetup -D", shell=True); shutil.rmtree(T, ignore_errors=True)
print("TODO OK" if not mal else f"{mal} MAL"); sys.exit(mal > 0)
