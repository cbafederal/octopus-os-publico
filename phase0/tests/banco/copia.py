# Prueba de exportar/importar la IA (pendrive, disco, nube). Uso: python3 copia.py RUTA/octo-banco.py
import importlib.util, json, os, sys, tempfile, zipfile
T = tempfile.mkdtemp(); A, B = os.path.join(T, "A"), os.path.join(T, "B")
def cargar(d):
    os.environ["OCTO_BANCO_DIR"] = d
    sp = importlib.util.spec_from_file_location("b" + os.path.basename(d), sys.argv[1]); m = importlib.util.module_from_spec(sp); sp.loader.exec_module(m)
    m.preparar(); return m
mal = 0
def chk(c, t):
    global mal; print(("ok   " if c else "MAL  ") + t); mal += not c
a = cargar(A)
os.makedirs(a.ruta("biblioteca", "sumar_iva")); open(a.ruta("biblioteca", "sumar_iva", "programa.py"), "w").write("print(1)\n")
open(a.ruta("recuerdos.txt"), "w").write("me gusta el mate\n"); open(a.ruta("octopus.txt"), "a").write("ia_clave=gsk_secreta\n")
arch, n = a.exportar(os.path.join(T, "pendrive"))
z = zipfile.ZipFile(arch); nombres = z.namelist()
chk("octopus/biblioteca/sumar_iva/programa.py" in nombres and "octopus/recuerdos.txt" in nombres, "la copia lleva programas y recuerdos")
chk(not any("octopus.txt" in x for x in nombres) and b"gsk_secreta" not in open(arch, "rb").read(), "sin la clave salvo que se pida")
b = cargar(B); open(b.ruta("recuerdos.txt"), "w").write("viejo\n")
rc, o = b.importar(arch)
chk(rc == 0 and open(b.ruta("recuerdos.txt")).read() == "me gusta el mate\n" and os.path.exists(b.ruta("biblioteca", "sumar_iva", "programa.py")), "importa en otra PC")
chk(any(open(os.path.join(b.RAIZ, d, "recuerdos.txt")).read() == "viejo\n" for d in os.listdir(b.RAIZ) if d.startswith(".anterior-")), "lo de antes queda guardado aparte")
mal_zip = os.path.join(T, "mal.zip")
with zipfile.ZipFile(mal_zip, "w") as m:
    m.writestr("octopus/ia.manifest.json", json.dumps({"formato": "octopus.ia/1", "archivos": {"../../afuera.txt": "x"}}))
    m.writestr("octopus/../../afuera.txt", "x")
chk("sospechoso" in b.importar(mal_zip)[1] and not os.path.exists(os.path.join(T, "afuera.txt")), "rechaza una copia que quiere escribir afuera")
dan = os.path.join(T, "dan.zip")
with zipfile.ZipFile(arch) as zi, zipfile.ZipFile(dan, "w") as zo:
    for it in zi.namelist(): zo.writestr(it, b"cambiado" if it.endswith("recuerdos.txt") else zi.read(it))
chk("dañada" in b.importar(dan)[1], "rechaza una copia dañada")
arch2, _ = a.exportar(os.path.join(T, "nube"), con_clave=True)
chk("octopus/octopus.txt" in zipfile.ZipFile(arch2).namelist(), "con clave, si el dueño lo pide")
print("TODO OK (copias)" if not mal else "HAY FALLAS (copias)"); sys.exit(1 if mal else 0)
