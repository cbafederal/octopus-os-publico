# Código que se rechaza sin correr (lista única de octo-agent.c) e input() bloqueado en octo_ar. Uso: python3 vetado.py RUTA/octo-banco.py
import importlib.util, os, subprocess, sys, tempfile
os.environ["OCTO_BANCO_DIR"] = tempfile.mkdtemp()
sp = importlib.util.spec_from_file_location("bv", sys.argv[1]); m = importlib.util.module_from_spec(sp); sp.loader.exec_module(m)
mal = 0
def chk(c, t):
    global mal; print(("ok   " if c else "MAL  ") + t); mal += not c
m.BRAIN = m.Cerebro()
chk(len(m.BRAIN.vetado) >= 6, "la lista se lee de octo-agent.c")
for cod, t in [('x = input("Número: ")', "input()"), ("r = eval(d['cuenta'])", "eval"), ("exec(codigo)", "exec"),
               ("import sys\nn = sys.argv[1]", "sys.argv"), ("v = float(d['precio'])", "float sobre el dato del dueño"),
               ('print("\\033[92mOK")', "colores ANSI \\033"), ('print("\\x1b[1m")', "colores ANSI \\x1b")]:
    chk(m.codigo_vetado(cod), f"rechaza {t}")
for cod, t in [("from octo_ar import entrada\nd = entrada()\nprint(d['x'])", "programa normal"), ("# no uses input() acá\nprint(1)", "input() en un comentario"),
               ("def mi_input(x): return x", "nombre que contiene input("), ("df.eval('a+b')", "método .eval de otro objeto")]:
    chk(not m.codigo_vetado(cod), f"deja pasar {t}")
py = os.path.join(os.path.dirname(os.path.abspath(sys.argv[1])), "..", "py")
r = subprocess.run([sys.executable, "-I", "-c", "import sys; sys.path.insert(0, sys.argv[1]); import octo_ar; input('x')", py], capture_output=True, text=True, stdin=subprocess.DEVNULL)
chk(r.returncode != 0 and "entrada()" in r.stderr, "octo_ar bloquea input() aunque se cuele")
c = open(os.path.join(py, "..", "agent", "octo-agent.c"), encoding="utf-8").read()
chk("codigo_vetado(cod)" in c and "codigo_vetado(pp[q].codigo)" in c, "octo-agent usa la misma lista (programa y partes)")
sys.exit(1 if mal else 0)
