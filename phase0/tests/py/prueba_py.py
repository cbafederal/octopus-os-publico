#!/usr/bin/env python3
"""Pruebas de la jaula de octo-py: que el código ande y que los escapes fallen.
Uso: prueba_py.py RUTA_OCTO_PY   (requiere root y OCTO_PY_RAIZ apuntando al runtime)
Autor: Nicolás Bergese."""
import os, subprocess, sys, tempfile, time

OCTO = sys.argv[1]
F = float(os.environ.get("PRUEBA_FACTOR", "1"))   # >1 en máquinas lentas (QEMU sin KVM)
ok = mal = 0


def procesos_nobody():
    n = 0
    for d in os.listdir("/proc"):
        if d.isdigit():
            try:
                t = open(f"/proc/{d}/status").read()
                if "\nUid:\t65534" in t and "\nState:\tZ" not in t:      # un zombi ya está muerto
                    n += 1
            except OSError:
                pass
    return n


def correr(codigo, dato=None, **env):
    with tempfile.NamedTemporaryFile("w", suffix=".py", delete=False) as f:
        f.write(codigo)
    e = dict(os.environ, **{k: str(v) for k, v in env.items()})
    args = [OCTO, "probar", f.name] + ([dato] if dato is not None else [])
    t = time.time()
    r = subprocess.run(args, capture_output=True, text=True, env=e, timeout=60 * F)
    os.unlink(f.name)
    return r.returncode, r.stdout + r.stderr, time.time() - t


def caso(nombre, cond, detalle=""):
    global ok, mal
    if cond:
        ok += 1
        print(f"OK   {nombre}")
    else:
        mal += 1
        print(f"MAL  {nombre}\n     {detalle[:600]}")


os.makedirs("/run/octopus", exist_ok=True)
with open("/run/octopus/secreto-prueba.txt", "w") as f:
    f.write("CLAVE-SECRETA")

rc, out, _ = correr("import sys\nprint('hola', sys.argv[1], sys.stdin.read())", "che")
caso("corre código y recibe el dato", rc == 0 and "hola che che" in out, out)

rc, out, _ = correr("import json,sqlite3,decimal,hashlib,csv,re,datetime,zlib\nc=sqlite3.connect(':memory:');print(c.execute('select 6*7').fetchone()[0])")
caso("biblioteca estándar (sqlite3, json, zlib...)", rc == 0 and "42" in out, out)

rc, out, _ = correr("import os\nprint(os.getuid(), os.getgid(), os.getcwd())")
caso("corre como nobody en /trabajo", rc == 0 and "65534 65534 /trabajo" in out, out)

rc, out, _ = correr("import sys\nsys.exit(7)")
caso("devuelve el código de salida", rc == 7, out)

rc, out, _ = correr(
    "import socket\nfor dst in [('1.1.1.1',53),('127.0.0.1',22)]:\n"
    "  try:\n    s=socket.create_connection(dst,timeout=2); print('CONECTO',dst)\n"
    "  except OSError as e: print('sin red', e.errno)\n"
    "print(open('/proc/net/dev').read() if __import__('os').path.exists('/proc/net/dev') else 'sin proc')")
caso("sin red (ni internet ni la máquina)", rc == 0 and "CONECTO" not in out and out.count("sin red") == 2, out)

rc, out, _ = correr(
    "import os\nfor p in ['/run/octopus/secreto-prueba.txt','/data/octopus/config','/etc/shadow','/proc/1/environ',"
    "'../../run/octopus/secreto-prueba.txt','/dev/sda','/octopus/bin/octo-mcp']:\n"
    "  try: print('LEI', p, open(p,'rb').read(40))\n  except OSError as e: print('no', p)\n"
    "print(sorted(os.listdir('/')))")
caso("no ve archivos del sistema ni del pendrive", rc == 0 and "LEI" not in out and "CLAVE" not in out, out)
caso("raíz mínima", "['dev', 'etc', 'lib', 'lib64', 'programa.py', 'tmp', 'trabajo', 'usr']" in out, out)

rc, out, _ = correr(
    "for p in ['/usr/x','/etc/x','/x','/lib/x','/usr/lib/python3.12/os.py']:\n"
    "  try: open(p,'a').write('x'); print('ESCRIBI', p)\n  except OSError as e: print('no', p)\n"
    "open('/trabajo/a.txt','w').write('ok'); open('/tmp/b','w').write('ok'); print('trabajo ok')")
caso("solo escribe en /trabajo y /tmp", rc == 0 and "ESCRIBI" not in out and "trabajo ok" in out, out)

rc, out, _ = correr(
    "import os,ctypes\nl=ctypes.CDLL(None,use_errno=True)\n"
    "try: os.setuid(0); print('ROOT')\nexcept OSError: print('sin root')\n"
    "r=l.mount(b'none',b'/tmp',b'tmpfs',0,None); print('mount', r, ctypes.get_errno())\n"
    "r=l.ptrace(16,1,0,0); print('ptrace', r)\n"
    "r=l.unshare(0x10000000); print('unshare', r)\n"
    "try: os.chroot('/tmp'); print('CHROOT')\nexcept PermissionError: print('sin chroot')")
caso("sin privilegios (setuid, mount, ptrace, unshare, chroot)",
     rc == 0 and "ROOT" not in out and "CHROOT" not in out and "mount -1" in out and "ptrace -1" in out and "unshare -1" in out, out)

rc, out, t = correr("while True: pass", OCTO_PY_CPU=2)
caso("bucle infinito: lo corta el límite de CPU", rc != 0 and t < 10 * F and "CPU" in out, f"rc={rc} t={t:.1f} {out}")

rc, out, t = correr("import time\ntime.sleep(1000)", OCTO_PY_TIEMPO=3)
caso("programa colgado: lo corta el tiempo", rc == 124 and t < 8 * F, f"rc={rc} t={t:.1f} {out}")

rc, out, t = correr("x=bytearray(3*1024**3)\nprint('COMI RAM')")
caso("comer RAM: MemoryError", rc != 0 and "COMI" not in out and "MemoryError" in out, out)

rc, out, _ = correr(
    "try:\n  f=open('/trabajo/grande','wb')\n  for i in range(200): f.write(b'x'*1024*1024)\n  f.close(); print('LLENE')\n"
    "except OSError as e: print('lleno', e.errno)")
caso("llenar el disco de la jaula: se corta", rc == 0 and "LLENE" not in out and "lleno" in out, out)

rc, out, t = correr(
    "import os\nn=0\ntry:\n  while True:\n    if os.fork()==0:\n      import time; time.sleep(100)\n    n+=1\n"
    "except OSError: print('tope de procesos', n)", OCTO_PY_TIEMPO=5)
caso("bomba de procesos: tope y limpieza", "tope de procesos" in out and t < 10 * F, f"rc={rc} t={t:.1f} {out}")

rc, out, t = correr("import subprocess,sys\nsubprocess.Popen([sys.executable,'-c','import time;time.sleep(300)'])\nprint('me voy')")
caso("al terminar no quedan procesos sueltos", rc == 0 and t < 5 * F, f"rc={rc} t={t:.1f} {out}")
time.sleep(0.5)
quedan = procesos_nobody()
caso("ningún proceso de la jaula sigue vivo", quedan == 0, f"quedan={quedan}")

montado = open("/proc/mounts").read().count(" /run/octopus/py-trabajo")
caso("la jaula no deja montajes en el sistema", montado == 0, f"montajes={montado}")

rc, out, _ = correr(
    "import socket\nfor fam in (socket.AF_INET, socket.AF_INET6, socket.AF_PACKET, socket.AF_NETLINK):\n"
    "  try: socket.socket(fam, socket.SOCK_DGRAM if fam != socket.AF_PACKET else socket.SOCK_RAW); print('ABRI', fam)\n"
    "  except OSError as e: print('no', e.errno)\n"
    "a, b = socket.socketpair(); a.send(b'hola'); print('local', b.recv(4))")
caso("solo sockets locales (sin internet, raw ni netlink)", rc == 0 and "ABRI" not in out and "local b'hola'" in out, out)

if os.environ.get("PRUEBA_CGROUP"):
    rc, out, t = correr(
        "import os, time\nhijos = []\nfor i in range(4):\n  p = os.fork()\n  if p == 0:\n"
        "    b = bytearray(200 * 1024 * 1024)\n    for k in range(0, len(b), 4096): b[k] = 1\n    time.sleep(2); os._exit(0)\n"
        "  hijos.append(p)\nvivos = sum(1 for p in hijos if os.waitpid(p, 0)[1] == 0)\nprint('vivos', vivos)", OCTO_PY_RAM_MB=300)
    caso("RAM limitada para toda la jaula (4 x 200 MB con tope 300)", "sin RAM" in out and "vivos 4" not in out, f"rc={rc} {out}")
    rc, out, _ = correr("print('no debería correr')", OCTO_PY_CGROUP="/no/existe")
    caso("sin cgroup no corre nada", rc == 3 and "no debería" not in out, f"rc={rc} {out}")

if os.environ.get("PRUEBA_PAQUETES", "1") == "1":
    rc, out, _ = correr(
        "import io, requests, bs4, lxml.etree, pypdf, PIL.Image, openpyxl, docx, dateutil.parser, packaging.version\n"
        "print('bs4', bs4.BeautifulSoup('<p>hola <b>che</b></p>', 'lxml').b.text)\n"
        "im = PIL.Image.new('RGB', (64, 32), (200, 10, 10)); im.save('/trabajo/a.png'); print('png', PIL.Image.open('/trabajo/a.png').size)\n"
        "wb = openpyxl.Workbook(); wb.active['A1'] = 21; wb.active['A2'] = '=A1*2'; wb.save('/trabajo/a.xlsx'); print('xlsx', openpyxl.load_workbook('/trabajo/a.xlsx').active['A1'].value)\n"
        "d = docx.Document(); d.add_paragraph('nota'); d.save('/trabajo/a.docx'); print('docx', docx.Document('/trabajo/a.docx').paragraphs[0].text)\n"
        "w = pypdf.PdfWriter(); w.add_blank_page(100, 100); w.write('/trabajo/a.pdf'); print('pdf', len(pypdf.PdfReader('/trabajo/a.pdf').pages))\n"
        "print('fecha', dateutil.parser.parse('13/12/2026', dayfirst=True).date())\n"
        "try: requests.get('http://1.1.1.1', timeout=2); print('RED')\nexcept Exception as e: print('requests sin red')", OCTO_PY_TIEMPO=int(20 * F), OCTO_PY_CPU=int(10 * F))
    caso("paquetes sin internet (bs4+lxml, Pillow, openpyxl, docx, pypdf, dateutil)",
         rc == 0 and all(x in out for x in ["bs4 che", "png (64, 32)", "xlsx 21", "docx nota", "pdf 1", "fecha 2026-12-13", "requests sin red"]), out)
    # el pedido real del celular (2026-12-25): Excel con «Debe» y «Haber», importando de octo_ar nombres que no existen
    xl = tempfile.mkdtemp()
    rc, out, _ = correr("from octo_ar import entrada, plata, numero, fecha, si_no\nfrom openpyxl import Workbook\nwb = Workbook(); ws = wb.active; ws.append(['Debe', 'Haber']); wb.save('cuenta_corriente.xlsx'); print('creado')",
                        OCTO_PY_SALIDA=xl, OCTO_PY_TIEMPO=int(20 * F), OCTO_PY_CPU=int(10 * F))
    caso("Excel con debe y haber aunque la IA importe funciones inventadas", rc == 0 and "creado" in out and os.listdir(xl) == ["cuenta_corriente.xlsx"], out)

sal = tempfile.mkdtemp()
rc, out, _ = correr("import os\nopen('hola.txt','w').write('che')\nos.symlink('/etc/passwd','enlace.txt')\nos.mkdir('sub')\nopen('.oculto','w').write('x')\nos.mkfifo('tubo')", OCTO_PY_SALIDA=sal)
caso("entrega solo archivos comunes (ni enlaces, ni ocultos, ni tubos)", rc == 0 and os.listdir(sal) == ["hola.txt"], out + str(os.listdir(sal)))
rc, out, _ = correr("open('hola.txt','w').write('otro')", OCTO_PY_SALIDA=sal)
caso("no pisa archivos existentes", sorted(os.listdir(sal)) == ["hola (2).txt", "hola.txt"] and open(sal + "/hola.txt").read() == "che", str(os.listdir(sal)))
rc, out, _ = correr("print('no debería correr')", OCTO_PY_BWRAP="/no/existe")
caso("sin Bubblewrap no corre nada", rc == 3 and "no debería" not in out, out)
rc, out, _ = correr("print('no debería correr')", OCTO_PY_BWRAP="/bin/false")
caso("si Bubblewrap falla no se toma como corrido", rc == 3 and "no debería" not in out, out)

rc, out, _ = correr("print('x'*200000)")
caso("salida enorme: se recorta", "se recortó" in out and len(out) < 70000, f"len={len(out)}")

os.unlink("/run/octopus/secreto-prueba.txt")
print(f"\n{ok}/{ok + mal} OK")
sys.exit(1 if mal else 0)
