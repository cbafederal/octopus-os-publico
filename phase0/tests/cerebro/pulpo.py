#!/usr/bin/env python3
"""Función 27: OCTO cambia de forma con lo que pasa de verdad. Chrome + octo-panel + octo-agent reales; el motor y octo-linux son de guion (los de prueba.py). Con CAPTURAS=carpeta deja fotos."""
import json, os, shutil, subprocess, sys, time
from playwright.sync_api import sync_playwright
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../..")); T = "/tmp/p19"; mal = 0; D = "/run/octopus"; K = "c" * 40; PU = 7175; CAP = os.environ.get("CAPTURAS")
shutil.rmtree(T, ignore_errors=True); os.makedirs(T + "/www"); os.makedirs(D, exist_ok=True); [shutil.rmtree(f"{D}/{x}", ignore_errors=True) for x in ("ia", "agente", "recetas", "biblioteca")]
for x in ("trabajo.json", "trabajo.txt", "hp.txt", "ia-local.txt", "octo.txt"): os.path.exists(f"{D}/{x}") and os.unlink(f"{D}/{x}")
for a, b in (("ui.html", "ia.html"), ("ui.css",) * 2, ("ui.js",) * 2, ("octo-vivo.js",) * 2, ("octo-fotos.js",) * 2, ("tabla.js",) * 2, ("logo.svg",) * 2): shutil.copy("banco/" + a, T + "/www/" + b)
def ok(t, c, d=""):
    global mal; mal += not c; print(("OK   " if c else "MAL  ") + t + ("" if c else "\n" + str(d)[-900:]), flush=True)
ok("los dibujos salen de la lámina y están al día", subprocess.run(["python3", "alpine/escritorio/arte/armar-octo.py", "--comprobar"]).returncode == 0)
open(T + "/octo-linux", "w").write('''#!/usr/bin/env python3
import os, sys, time
s, c = sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else ""
if s == "riesgo": v = c.startswith(("ls", "impresora buscar", "impresora lista")); print(("LIBRE" if v else "CONFIRMAR") + "\\tm"); print("deshacer\\tx"); sys.exit(0 if v else 2)
time.sleep(1.6); print("hecho " + c); sys.exit(c == "modprobe malo")
'''); os.chmod(T + "/octo-linux", 0o755); G = T + "/g.json"
env = dict(os.environ, GUION=G, OCTO_CLOUD_BIN=os.path.abspath("tests/criollo/nube_falsa.py"), OCTO_AGENT_ESPERA="0", OCTO_IA_PUERTO="9", OCTO_LINUX_BIN=T + "/octo-linux", OCTO_RECETAS=os.path.abspath("alpine/recetas.json"), OCTO_PANEL_TOKEN=K, OCTO_PANEL_PUERTO=str(PU), OCTO_PANEL_WWW=T + "/www", OCTO_AGENT_BIN=os.environ["OCTO_AGENT"])
cfg = lambda c: open(D + "/config.txt", "w").write("ia_clave=x\n" if c else ""); P = lambda e, *ps: dict(entendi=e, pasos=[dict(accion=a, dato=d) for a, d in ps]); SI = dict(cumplido=True, respuesta="Quedó andando.")
cfg(0); open(D + "/potencia", "w").write("media"); pn = subprocess.Popen([os.environ["OCTO_PANEL"]], env=env); time.sleep(.7)
try:
    with sync_playwright() as pw:
        b = pw.chromium.launch(executable_path=shutil.which("google-chrome") or shutil.which("chromium"), args=["--no-sandbox"]); p = b.new_page(viewport=dict(width=1100, height=760)); err = []; p.on("pageerror", lambda e: err.append(str(e))); p.on("console", lambda m: m.type == "error" and err.append(m.text))
        def foto(n): CAP and (time.sleep(.6), p.screenshot(path=f"{CAP}/{n}.png"))
        pose = lambda: p.evaluate("OC.nombre")
        def hasta(c, seg=12):                      # la CSP de la página no deja usar wait_for_function
            f = time.time() + seg
            while time.time() < f:
                if p.evaluate(c): return True
                time.sleep(.05)
            return False
        espera = lambda x, seg=12: hasta(f"OC.nombre==='{x}'", seg)
        def pedir(t, *g): json.dump(list(g), open(G, "w")); p.fill("#texto", t); p.click("#enviar")
        p.goto(f"http://127.0.0.1:{PU}/ia.html#t={K}"); ok("sin ninguna IA, duerme", espera("duerme"), pose()); foto("1-duerme")
        open(D + "/ia-local.txt", "w").write("estado=cargando\nnivel=2\nmodelo=chico.gguf\nmotivo=leyendo\ncompacto=1\n"); p.reload(); ok("mientras carga el cerebro, piensa y el cartel lo dice", espera("piensa") and "Despertando" in p.inner_text("#cerebro") and not p.query_selector("#sinIA"), p.inner_text("#cerebro")); os.unlink(D + "/ia-local.txt")
        cfg(1); p.reload(); ok("con IA y sin nada que hacer, tranquilo", espera("quieto"), pose()); foto("2-quieto")
        pedir("arreglame el sonido", P("Reviso y arreglo.", ("linux_ver", "ls /dev/a"), ("linux_ver", "ls /dev/b"), ("linux_ver", "impresora buscar"), ("linux_cambiar", "modprobe malo"), ("linux_cambiar", "modprobe bueno")), dict(cumplido=False, respuesta="Falta."), P("otra", ("linux_cambiar", "modprobe bueno")), SI)
        ok("trabaja con un brazo por paso", hasta("OC.nombre==='trabaja'&&OC.o.pasos===5"), p.evaluate("OC.o.pasos")); hasta("OC.o.activos>=1"); foto("3-trabaja"); ok("cada paso hecho prende un brazo", p.evaluate("OC.o.activos") >= 1)
        ok("se estira cuando busca", espera("busca"), pose()); foto("4-busca"); ok("se pone alerta para pedir permiso", espera("alerta") and "Necesito tu permiso" in open(D + "/octo.txt").read(), pose()); foto("5-alerta")
        ok("al panel lateral no le llega ningún comando ni lo que pediste", "modprobe" not in open(D + "/octo.txt").read() and "sonido" not in open(D + "/octo.txt").read())
        p.get_by_role("button", name="Sí", exact=True).click(); ok("suelta tinta cuando algo falla", espera("tinta"), pose()); foto("6-tinta"); time.sleep(3)
        if p.query_selector(".pregunta .acciones"): p.get_by_role("button", name="Sí", exact=True).last.click()
        m0 = p.evaluate("OC.o.manchas||0"); ok("cuando aprende la receta, forma nueva y una mancha más", espera("aprende", 20) and p.evaluate("OC.o.manchas") == m0 + 1, (pose(), m0, p.evaluate("OC.o.manchas"))); foto("7-aprende")
        ok("y vuelve a descansar", espera("quieto", 12), pose()); p.reload(); espera("quieto"); time.sleep(1); ok("las manchas son lo aprendido de verdad: siguen después de recargar", p.evaluate("OC.o.manchas") == len(os.listdir(D + "/recetas")) == 1, p.evaluate("OC.o.manchas"))
        ok("tamaño según la RAM de esta máquina", p.evaluate("OC.o.talla") == (.8 if os.sysconf("SC_PHYS_PAGES") * 4096 / 2**20 < 5000 else 1.1 if os.sysconf("SC_PHYS_PAGES") * 4096 / 2**20 >= 12000 else 1), p.evaluate("OC.o.talla"))
        p.evaluate("saludo=false;adaptar({ram:3800,cerebro:'IA local',local:{},programas:[],aprendido:0,potencia:'liviana',acento:'#ff9a4d'})"); ok("en un equipo de 4 GB entra achatado por la rendija y queda más chico", pose() == "rendija" and p.evaluate("OC.o.talla") == .8, pose()); foto("8-rendija")
        n = p.evaluate("()=>new Promise(r=>{let n=0;const m=new MutationObserver(l=>n+=l.filter(x=>x.attributeName==='x').length);m.observe(OC.v,{attributes:true,subtree:true});setTimeout(()=>{m.disconnect();r(n)},1200)})"); ok("en máquinas livianas no mueve los tentáculos (el ojo sí)", n == 0, n)
        p.evaluate("OC.ajustar({modo:'alta'});OC.pose('quieto')"); time.sleep(.8); n = p.evaluate("()=>new Promise(r=>{let n=0;const m=new MutationObserver(l=>n+=l.filter(x=>x.attributeName==='x').length);m.observe(OC.v,{attributes:true,subtree:true});setTimeout(()=>{m.disconnect();r(n)},1200)})"); ok("en las potentes mueve los tentáculos", n > 6, n); p.evaluate("clearTimeout(OC.tO);OC.mirar(1,0);OC.parpadear()"); ok("el ojo mira para otro lado y parpadea", "translate" in p.evaluate("OC.g.pupila.style.transform") and "translateY" in p.evaluate("OC.g.parpado.style.transform"))
        ok("un lector de pantalla sabe qué hace", "OCTO" in p.get_attribute("#octo svg, #octoGrande svg", "aria-label")); p.set_viewport_size(dict(width=390, height=800)); foto("9-celular"); ok("nada se sale de la pantalla en 390 px", p.evaluate("document.documentElement.scrollWidth<=innerWidth")); ok("sin errores en la página", not err, err); b.close()
finally: pn.kill(); [os.path.exists(f"{D}/{x}") and os.unlink(f"{D}/{x}") for x in ("ia-local.txt", "potencia", "octo.txt")]; shutil.rmtree(D + "/recetas", ignore_errors=True)
print("TODO BIEN" if not mal else f"{mal} FALLAS"); sys.exit(bool(mal))
