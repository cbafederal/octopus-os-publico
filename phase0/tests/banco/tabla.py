#!/usr/bin/env python3
"""Casillero tabla en la ventana de un programa: cargar, pegar desde Excel, Enter, quitar y mandar. Uso: tests/banco/tabla.py [CAPTURA.png]"""
import json, os, sys
from playwright.sync_api import sync_playwright
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../.."); mal = 0; pedidos = []
def ok(t, c, d=""):
    global mal; mal += not c; print(("OK   " if c else "MAL  ") + t + ("" if c else "\n  " + str(d)[:500]))
V = dict(titulo="Presupuesto", icono="🧾", texto_boton="Calcular", campos=[dict(id="cliente", tipo="texto", etiqueta="Cliente", ejemplo="Juan"), dict(id="items", tipo="tabla", etiqueta="Productos", obligatorio=True, ejemplo="Cable USB | 1.500 | 10 // Ficha | 800 | 4",
    columnas=[dict(id="p", tipo="texto", etiqueta="Producto"), dict(id="precio", tipo="plata", etiqueta="Precio"), dict(id="c", tipo="numero", etiqueta="Cantidad")])])
def servir(r):
    u = r.request.url.replace("http://127.0.0.1:7070", "").split("?")[0]
    if u == "/api/programas":
        if r.request.method == "POST": pedidos.append(json.loads(r.request.post_data)); return r.fulfill(json=dict(ok=True, texto="Cable USB: $ 15.000,00\nFicha: $ 3.200,00\nTotal: $ 18.200,00"))
        return r.fulfill(json=dict(programas=[dict(id="presupuesto", descripcion="Arma un presupuesto con varios productos", ventana=V)]))
    for d in ("panel/www", "banco"):
        f = os.path.join(R, d, u.lstrip("/"))
        if os.path.isfile(f): return r.fulfill(status=200, content_type={"html": "text/html", "css": "text/css", "js": "text/javascript"}[f.split(".")[-1]], body=open(f, "rb").read())
    r.fulfill(status=404, body="")
with sync_playwright() as pw:
    n = pw.chromium.launch(executable_path=os.environ.get("CHROME") or None); p = n.new_page(viewport=dict(width=980, height=640)); err = []; p.on("pageerror", lambda e: err.append(str(e))); p.route("**/*", servir)
    p.goto("http://127.0.0.1:7070/programa.html#p=presupuesto&t=x"); p.wait_for_selector(".tabla"); ok("empieza con 3 filas y el ejemplo de guía", p.locator(".tabla tbody tr").count() == 3 and p.locator(".tabla input").first.get_attribute("placeholder") == "Cable USB")
    p.click("form>button"); ok("sin filas, avisa y no manda nada", "por lo menos una fila" in p.inner_text("#salida") and not pedidos)
    p.locator(".tabla input").first.click(); p.evaluate("""()=>{const d=new DataTransfer();d.setData("text","Cable USB\\t1.500\\t10\\nFicha | doble\\t800\\t4\\nA\\t1\\t1\\nB;x\\t2\\t2\\n");document.activeElement.dispatchEvent(new ClipboardEvent("paste",{clipboardData:d,bubbles:true,cancelable:true}))}""")
    ok("pegar desde Excel llena las celdas y agrega filas", p.locator(".tabla tbody tr").count() == 4); p.locator(".tabla td.quitar button").nth(2).click()
    p.locator(".tabla tbody tr").last.locator("input").last.press("Enter"); ok("Enter en la última fila agrega otra", p.locator(".tabla tbody tr").count() == 4)
    p.fill("[name=cliente]", "Nico"); p.click("form>button"); p.wait_for_function("document.querySelector('#salida').textContent.includes('Total')")
    ok("manda las filas en orden, sin separadores tramposos", pedidos[-1]["datos"] == dict(cliente="Nico", items="Cable USB | 1.500 | 10 // Ficha , doble | 800 | 4 // B,x | 2 | 2"), pedidos[-1])
    if len(sys.argv) > 1: p.screenshot(path=sys.argv[1], full_page=True)
    ok("sin errores", not err, err); n.close()
sys.exit(mal > 0)
