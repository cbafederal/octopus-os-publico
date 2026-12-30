# Capturas de la pantalla del banco (necesita playwright + Chrome). Uso: python3 capturas.py PUERTO CARPETA
import sys, time
from playwright.sync_api import sync_playwright
U, D = "http://127.0.0.1:%s/" % sys.argv[1], sys.argv[2]
with sync_playwright() as p:
    for nom, w, hh in (("pc", 1280, 800), ("cel", 390, 844)):
        b = p.chromium.launch(executable_path="/usr/bin/google-chrome", args=["--no-sandbox"])
        pg = b.new_page(viewport={"width": w, "height": hh}); pg.goto(U); time.sleep(0.8)
        pg.screenshot(path=f"{D}/{nom}-1-inicio.png")
        if nom == "pc":
            pg.fill("#texto", "cuánta memoria tengo"); pg.keyboard.press("Enter")
            pg.wait_for_selector(".ia", timeout=30000); time.sleep(1.5)
            pg.fill("#texto", "hacé algo para sumar iva"); pg.keyboard.press("Enter")
            pg.wait_for_selector("pre.codigo.cursor:not([hidden])", timeout=30000); time.sleep(0.6)
            pg.screenshot(path=f"{D}/{nom}-2-escribiendo.png")
            pg.wait_for_selector(".pregunta", timeout=60000); time.sleep(0.5)
            pg.screenshot(path=f"{D}/{nom}-3-permiso.png", full_page=True)
            pg.click(".pregunta button.prim"); pg.wait_for_function("!document.body.classList.contains('trabajando')", timeout=30000)
        pg.click("#abrirProgs"); time.sleep(0.8)
        pg.screenshot(path=f"{D}/{nom}-4-programas.png")
        b.close()
