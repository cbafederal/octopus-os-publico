#!/usr/bin/env python3
"""La pantalla de la IA mientras trabaja: avance, «Los hago» con «De a uno», Frenar y Seguir. Panel y agente de verdad, Chrome de verdad, IA de guion, octo-linux lento de mentira.
CAPTURAS=carpeta guarda fotos. Variables: OCTO_PANEL, OCTO_AGENT."""
import json, os, shutil, subprocess, sys, tempfile, time
from playwright.sync_api import sync_playwright
G, F, PU, T = "/tmp/gpant.json", "/tmp/fpant", 7174, "c" * 40; mal = 0; CAP = os.environ.get("CAPTURAS"); D = "/data/octopus" if os.path.isdir("/data/octopus") else "/run/octopus"
shutil.rmtree(F, ignore_errors=True); os.makedirs(F); W = tempfile.mkdtemp(); os.makedirs("/run/octopus/ia", exist_ok=True)
for x in ("trabajo.json", "trabajo.txt", "errores.jsonl"): os.path.exists(f"{D}/{x}") and os.unlink(f"{D}/{x}")
shutil.rmtree(D + "/biblioteca", ignore_errors=True); shutil.rmtree(D + "/recetas", ignore_errors=True); os.path.exists("/run/octopus/ia/eventos.jsonl") and os.unlink("/run/octopus/ia/eventos.jsonl")
for f in ("ui.css", "ui.js", "tabla.js", "logo.svg", "mascota.svg", "octo-vivo.js", "octo-fotos.js"): [shutil.copy(p + f, W) for p in ("banco/", "panel/www/") if os.path.exists(p + f)]
shutil.copy("banco/ui.html", W + "/ia.html"); open("/run/octopus/config.txt", "w").write("ia_clave=prueba\n"); open("/run/octopus/potencia", "w").write("alta")
open(F + "/octo-linux", "w").write('''#!/bin/sh
case "$1" in riesgo) case "$2" in ls*|lsusb|aplay*|impresora\\ buscar|impresora\\ lista) printf 'LIBRE\\tmira\\n'; exit 0;; *) printf 'CONFIRMAR\\tcambia el sistema\\ndeshacer\\tlo contrario\\n'; exit 2;; esac;;
ver) sleep ''' + os.environ.get("LENTO", "1.2") + '''; case "$2" in "impresora buscar") echo "Impresoras encontradas: 1"; echo "  Brother HL-2030 series — por cable USB — usb:04f9:0027:OCTO";; "impresora lista") echo "  Brother HL-2030 series — lista — Brother_HL_2030_series";; *) echo "bien: $2";; esac;;
aplicar) sleep 1.2; echo "Impresora lista: Brother HL-2030 series. Quedó como la predeterminada, en hoja A4.";; esac
'''); os.chmod(F + "/octo-linux", 0o755)
env = dict(os.environ, GUION=G, OCTO_CLOUD_BIN=os.path.abspath("tests/criollo/nube_falsa.py"), OCTO_AGENT_ESPERA="0", OCTO_IA_PUERTO="9", OCTO_PANEL_TOKEN=T, OCTO_PANEL_PUERTO=str(PU), OCTO_PANEL_WWW=W, OCTO_AGENT_BIN=os.environ["OCTO_AGENT"],
           OCTO_LINUX_BIN=F + "/octo-linux", OCTO_RECETAS=os.path.abspath("alpine/recetas.json"))
def ok(t, c, d=""):
    global mal
    mal += not c; print(("OK   " if c else "MAL  ") + t + ("" if c else "\n" + str(d)[:1500]), flush=True)
def guion(*g): json.dump(list(g), open(G, "w"))
P = lambda e, *ps: dict(entendi=e, pasos=[dict(accion=a, dato=d) for a, d in ps]); V, C = "linux_ver", "linux_cambiar"
p = subprocess.Popen([os.environ["OCTO_PANEL"]], env=env)
try:
    time.sleep(1)
    with sync_playwright() as pw:
        b = pw.chromium.launch(**({"executable_path": os.environ["CHROME"]} if "CHROME" in os.environ else {})); pg = b.new_page(viewport=dict(width=1366, height=768)); err = []; pg.on("pageerror", lambda e: err.append(str(e)))
        foto = lambda n: CAP and pg.screenshot(path=f"{CAP}/{n}.png")
        pg.goto(f"http://127.0.0.1:{PU}/ia.html#t={T}"); pg.wait_for_selector("#progs .vacio", state="attached")
        def pedir(t): pg.fill("#texto", t); pg.press("#texto", "Enter")
        guion(); pedir("instalame la impresora"); pg.wait_for_selector(".pregunta .acciones", timeout=20000); foto("1-permiso"); ok("la impresora: un solo permiso con el comando", "impresora instalar auto" in pg.inner_text(".pregunta"))
        pg.click(".pregunta >> text=Sí"); pg.wait_for_selector("#ventosas i.si", timeout=20000); time.sleep(.6); foto("2-trabajando"); ok("se ve el avance mientras trabaja", "hecho" in pg.inner_text("#cuenta") and pg.is_visible("#frenar"))
        pg.wait_for_selector("text=Ya podés imprimir", timeout=20000); time.sleep(.5); foto("3-lista"); ok("termina y se esconde el avance", not pg.is_visible("#trabajo"))
        guion(P("Reviso el sonido", (V, "aplay -l"), (V, "ls /dev"), (V, "ls /sys"), (C, "modprobe snd_a"), (C, "alsactl init")), dict(cumplido=True, respuesta="Listo, ya suena."))
        pedir("arreglame el sonido"); pg.wait_for_selector("#ventosas i.si", timeout=20000); pg.click("#frenar"); pg.wait_for_selector("text=Frené acá", timeout=20000); time.sleep(1); foto("4-frenado"); ok("Frenar para después del paso", "Frené acá" in pg.inner_text("#feed"))
        pg.reload(); pg.wait_for_selector("#aMedias", timeout=20000); foto("5-a-medias"); ok("al volver ofrece seguir el trabajo", "arreglame el sonido" in pg.inner_text("#aMedias"))
        pg.click("#aMedias >> text=Seguir"); pg.wait_for_selector(".pregunta:last-child .acciones >> text=De a uno", timeout=20000); foto("6-varios"); ok("varios cambios: un permiso, o de a uno", "modprobe snd_a" in pg.inner_text(".pregunta:last-child") and "alsactl init" in pg.inner_text(".pregunta:last-child"))
        pg.click(".pregunta:last-child >> text=Sí"); pg.wait_for_selector("text=ya suena", timeout=20000); ok("sigue hasta terminar", True)
        pg.set_viewport_size(dict(width=390, height=780)); time.sleep(.3); foto("7-angosta"); ok("entra en una ventana angosta", pg.evaluate("document.documentElement.scrollWidth") <= 390, pg.evaluate("[...document.querySelectorAll('body *')].filter(e=>e.getBoundingClientRect().right>391).map(e=>e.tagName+'#'+e.id+'.'+e.className+' '+Math.round(e.getBoundingClientRect().right)).slice(0,12).join('\\n')")); ok("sin errores en la página", not err, err); b.close()
finally: p.terminate(); os.unlink("/run/octopus/potencia")
print("TODO BIEN" if not mal else f"{mal} FALLAS"); sys.exit(bool(mal))
