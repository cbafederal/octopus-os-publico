# Ventana HTML propia por programa: reglas, generación con permiso y recuadro aislado que solo usa su programa.
# Uso: python3 ventana.py RUTA/octo-banco.py   (la parte con navegador usa playwright + Chrome si están)
import importlib.util, json, os, re, subprocess, sys, tempfile, time, urllib.request
T = tempfile.mkdtemp(); D = os.path.join(T, "OCTOPUS"); os.environ["OCTO_BANCO_DIR"] = D
B = os.path.abspath(sys.argv[1])
sp = importlib.util.spec_from_file_location("bven", B); m = importlib.util.module_from_spec(sp); sp.loader.exec_module(m)
m.preparar(); m.BRAIN = m.Cerebro()
mal = 0
def chk(c, t):
    global mal; print(("ok   " if c else "MAL  ") + t); mal += not c
BUENA = ('<!DOCTYPE html><html><head><style>body{background:#000;color:#3f3;font:24px monospace}</style></head><body><div id="lcd">0</div>'
         '<input id="n"><button id="b">=</button><pre id="out"></pre><script>document.getElementById("b").onclick=function(){'
         'octopus.usar([document.getElementById("n").value]).then(function(r){document.getElementById("out").textContent=(r.ok?"":"ERROR ")+r.salida})};'
         'try{fetch("x")}catch(e){}</script></body></html>').replace('try{fetch("x")}catch(e){}', "")
chk(m.interfaz_problema(BUENA) == "", "una ventana que solo usa octopus.usar pasa")
for pag, t in [(BUENA.replace("<style>", '<script src="https://cdn.x/y.js"></script><style>'), "script de internet"),
               (BUENA.replace("octopus.usar", "fetch"), "fetch"), (BUENA.replace("<style>", "<style>@import url(//f.x/a.css);"), "estilos de afuera"),
               (BUENA.replace("octopus.usar(", "calc("), "sin usar el programa"), (BUENA.replace("<body>", '<body><iframe src="/x"></iframe>'), "iframe")]:
    chk(m.interfaz_problema(pag) != "", f"rechaza: {t}")
cod = "from decimal import Decimal\nfrom octo_ar import entrada, plata\nd = entrada()\nprint('Total:', plata(d['neto'] * Decimal('1.21')))\n"
m.guardar_tentaculo("iva80: IVA estilo 80s", cod)
open(m.ruta("biblioteca", "iva80", "ventana.json"), "w").write(json.dumps({"titulo": "IVA 80s", "icono": "🧮", "campos": [
    {"id": "neto", "tipo": "plata", "etiqueta": "Neto", "ejemplo": "15.000", "obligatorio": True}]}))
class IAGuion:
    def __init__(self): self.r = [{"html": BUENA.replace("octopus.usar", "fetch"), "explicacion": "mala"}, {"html": BUENA, "explicacion": "Calculadora verde."}]; self.pedidos = []
    def paciente(self, sis, usr, *a): self.pedidos.append(usr); return self.r.pop(0)
    def nombre(self): return "IA de guion"
    def motivo(self): return ""
ia = IAGuion(); ag = m.Agente(ia, lambda txt: "si")
rc = ag.crear_interfaz("iva80", "calculadora de los 80 con visor verde")
chk(rc == 0 and os.path.exists(m.ruta("biblioteca", "iva80", "interfaz.html")), "la IA la corrige y se guarda con permiso")
chk("intenta usar la red" in ia.pedidos[1] and "neto (plata" in ia.pedidos[0], "la IA recibe los casilleros y el problema de su versión anterior")
chk("interfaz_guardada" in open(m.ruta("registro.log"), encoding="utf-8").read(), "queda en el registro")
# pantalla: servidor real
P = 17090; open(os.path.join(D, "config.txt"), "a").write(f"web_puerto={P}\n")
srv = subprocess.Popen([sys.executable, B, "--web", "--sin-navegador"], env=dict(os.environ), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
try:
    time.sleep(1.2); base = f"http://127.0.0.1:{P}"
    r = urllib.request.urlopen(base + "/app/iva80"); pag = r.read().decode()
    csp = r.headers.get("Content-Security-Policy", "")
    chk("sandbox allow-scripts" in csp and "default-src 'none'" in csp and "connect-src" not in csp, "la ventana va con CSP sandbox y sin red")
    chk("window.octopus" in pag, "se le agrega el puente octopus.usar")
    tok = re.search(r'data-token="([^"]+)"', urllib.request.urlopen(base + "/").read().decode()).group(1)
    q = urllib.request.Request(base + "/app/usar", json.dumps({"nombre": "iva80", "datos": ["15.000"]}).encode(), {"X-Octo-Token": tok, "Content-Type": "application/json"})
    chk("18.150,00" in json.loads(urllib.request.urlopen(q).read())["salida"], "la ventana corre su programa en la jaula")
    q = urllib.request.Request(base + "/app/usar", json.dumps({"nombre": "iva80", "datos": ["1"]}).encode(), {"Content-Type": "application/json"})
    try: urllib.request.urlopen(q); chk(False, "sin token no corre")
    except urllib.error.HTTPError as e: chk(e.code == 403, "sin token no corre")
    try:
        from playwright.sync_api import sync_playwright
    except ImportError:
        print("(saltada la prueba con navegador: falta playwright)")
    else:
        with sync_playwright() as pw:
            nav = pw.chromium.launch(channel="chrome") if os.path.exists("/usr/bin/google-chrome") else pw.chromium.launch()
            pg = nav.new_page(); pg.goto(base + "/"); pg.click("#abrirProgs"); pg.click("text=Ventana")
            fr = pg.frame_locator("#ventanaApp iframe"); fr.locator("#n").fill("15.000"); fr.locator("#b").click()
            fr.locator("#out").filter(has_text="18.150").wait_for(timeout=15000)
            chk(True, "en el navegador: la ventana aislada usa el programa y muestra el resultado")
            dentro = pg.frames[-1].evaluate("()=>{try{return String(parent.document.body.dataset.token)}catch(e){return 'bloqueado'}}")
            chk(dentro == "bloqueado", "desde la ventana no se puede leer la pantalla ni su token")
            nav.close()
finally:
    srv.kill()
sys.exit(1 if mal else 0)
