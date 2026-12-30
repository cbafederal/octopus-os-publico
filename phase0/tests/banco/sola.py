# OCTOPUS se arregla solo: el pedido real del celular (Excel con «debe» y «haber») sin openpyxl y con funciones inventadas. Uso: python3 sola.py RUTA/octo-banco.py  (necesita PyPI)
import importlib.util, json, os, re, subprocess, sys, tempfile, venv, zipfile
B = os.path.abspath(sys.argv[1])
if "--adentro" not in sys.argv:
    v = tempfile.mkdtemp(); venv.create(v, with_pip=True)        # un Python pelado, como el del celular
    sys.exit(subprocess.run([v + "/bin/python", __file__, B, "--adentro"], env={**os.environ, "OCTO_BANCO_DIR": tempfile.mkdtemp()}).returncode)
sp = importlib.util.spec_from_file_location("b", B); m = importlib.util.module_from_spec(sp); sys.argv = [B]; sp.loader.exec_module(m)
for f in ("preparar", "iniciar_carpetas", "arrancar"):
    getattr(m, f, lambda: 0)()
os.makedirs(m.LIB, exist_ok=True); aq = os.path.dirname(B)
m.escribir(os.path.join(m.LIB, "octo_ar.py"), open(os.path.join(aq, "..", "py", "octo_ar.py"), encoding="utf-8").read()); m.escribir(os.path.join(m.LIB, "_jaula.py"), m.RUNNER)
sys._base_executable = sys.executable        # que la jaula corra con el Python pelado
mal = 0
def chk(c, t, d=""):
    global mal; mal += not c; print(("ok   " if c else "MAL  ") + t + ("" if c else "\n" + str(d)[:900]))
P = '''from octo_ar import entrada, plata, numero, fecha, si_no
from decimal import Decimal
from openpyxl import Workbook
d = entrada()
wb = Workbook(); ws = wb.active; ws.title = "Cuenta Corriente"
ws.append(["Debe", "Haber"]); wb.save("cuenta_corriente.xlsx")
print("Archivo cuenta_corriente.xlsx creado")'''
os.environ["PIP_NO_INDEX"] = "1"; rc, o = m.jaula_python(P, "{}")
chk(rc and "biblioteca estándar" in o and "openpyxl" in o and "^^^" not in o, "sin internet: se lo dice a la IA para que lo haga de otra forma, sin rayitas", o)
del os.environ["PIP_NO_INDEX"]; m._NO_PUDE.clear(); ev = []; m.OYENTE = lambda t, d: ev.append(d.get("texto", ""))
rc, o = m.jaula_python(P, "{}", entregar=True, caps=[])
chk(not rc and "creado" in o, "le falta openpyxl: la consigue y sigue en el mismo intento", o)
chk(any("Me falta una pieza" in e for e in ev), "y lo cuenta en la pantalla", ev)
x = os.path.join(m.PROGRAMAS, "cuenta_corriente.xlsx"); t = "".join(z.read(n).decode() for z in [zipfile.ZipFile(x)] for n in z.namelist() if n.endswith(".xml")) if os.path.exists(x) else ""
chk("Debe" in t and "Haber" in t, "el Excel queda en Programas con sus dos columnas", t)
rc, o = m.jaula_python("from docx import Document\nd = Document(); d.add_paragraph('hola'); d.save('a.docx'); print('listo')", "{}"); chk(not rc, "otra pieza después (Word, con lxml): convive con la primera", o)
rc, o = m.jaula_python(P, "{}"); chk(not rc, "y openpyxl sigue andando", o)
rc, o = m.jaula_python("from octo_ar import fecha\nprint(fecha('1/2/2026'))", "{}"); chk(rc and "octo_ar no tiene «fecha»" in o and "leer_fecha" in o, "usar una función inventada: el error dice cuáles hay", o)
n = len(ev); rc, o = m.jaula_python("import paquete_inventado_xyz", "{}"); chk(rc and len(ev) == n and "paquete_inventado" in o, "un nombre desconocido no se baja nunca", o)
sys.exit(1 if mal else 0)
