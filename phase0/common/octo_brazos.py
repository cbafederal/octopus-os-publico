"""octo_brazos: los ocho brazos de OCTOPUS. Cada pendrive del hub es un brazo con un oficio: guarda cerebros, bases y bibliotecas de Python para usarlos sin internet. (0.23)
  octo_brazos.py servicio          mira qué pendrives hay, los monta y baja lo que falta (root; lo levanta arranque.sh)
  octo_brazos.py estado            lo mismo que ve la pantalla (JSON)
  octo_brazos.py hablar FRASE      lo que se pide en la charla (octo-agent): "DECIR<tab>texto" o "PREGUNTA<tab>dato<tab>texto"
  octo_brazos.py elegir DATO       el dueño contestó que sí a esa pregunta
El dueño elige el lugar (el disco, un pendrive o el disco con Windows) viendo el espacio libre y lo que ocupa la descarga, y queda anotado en LUGAR. Se baja lo esencial primero, y lo que entra. Si se llena o desaparece, se avisa: no se sigue solo en otro lado. octo-panel deja el pedido en PEDIDOS.
Ninguna IA puede elegir el lugar: "hablar" no usa cerebro y siempre termina en un sí del dueño. octo-agent solo puede pedir que un brazo baje antes. La lista de lo que baja es fija y se ve entera en la pantalla.
Disco con Windows (NTFS): solo la carpeta OCTOPUS, con el sí del dueño y dejando lugar libre. Con BitLocker, hibernado, con «Inicio rápido» o mal cerrado no se escribe nada y se dice por qué (ntfs_mal).
Entre bajada y bajada los pendrives quedan montados para leer nada más. Nunca formatea ni borra lo que ya tenía el pendrive: todo lo suyo va en la carpeta OCTOPUS. Verde = bajó entero y la huella coincide.
Un pendrive guarda, no es RAM: las bases se consultan desde ahí; los cerebros se copian a la memoria (octo-infer elige cuál entra). Autor: Nicolás Bergese."""
import datetime, fcntl, glob, hashlib, json, os, re, shutil, struct, subprocess, sys, threading, time, urllib.error, urllib.request, zipfile
AQUI = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, AQUI); import octo_pendrives as PD
RUN = os.environ.get("OCTO_RUN", "/run/octopus"); BASE = RUN + "/brazos"; ESTADO = RUN + "/brazos.json"; PEDIDOS = RUN + "/brazos-pedidos"; BAJANDO = RUN + "/bajando"; NO = BASE + "-no"; ZIM = os.environ.get("OCTO_ZIM", "/octopus/bin/octo-zim")
KIWIX = os.environ.get("OCTO_KIWIX_RAIZ", "https://download.kiwix.org/zim/"); CEREBROS = os.environ.get("OCTO_CEREBROS", "/usr/share/octopus/cerebros.txt"); PARTE = int(os.environ.get("OCTO_PARTE_MB", "3900")) << 20
z = lambda ruta, nombre, mb: dict(tipo="base", ruta=ruta, nombre=nombre, mb=mb)
c = lambda i, nombre: dict(tipo="cerebro", id=i, nombre=nombre)
BRAZOS = {
 1: ("Pensar", "Charlar, entender y planificar", [c("chico", "Cerebro chico"), c("mediano", "Cerebro mediano"), c("mini", "Cerebro mini")]),
 2: ("Python", "Programar sin internet", [dict(tipo="python", nombre="Bibliotecas de Python", mb=250), z("stack_exchange/es.stackoverflow.com_mul_all", "Stack Overflow en español", 1400), c("coder-chico", "Cerebro chico para programar"), c("grande", "Cerebro grande para programar")]),
 3: ("Ver", "Entender fotos y capturas", []),
 4: ("Escuchar", "Pasar tu voz a texto", []),
 5: ("Enciclopedia", "Wikipedia completa en español", [z("wikipedia/wikipedia_es_all_nopic", "Wikipedia sin fotos", 13298)]),
 6: ("Salud", "Salud y emergencias", [z("wikipedia/wikipedia_es_medicine_maxi", "Wikipedia Médica", 469), z("zimit/medlineplus.gov_es_all", "MedlinePlus", 1767), z("zimit/ready.gov_es_all", "Guías de emergencia", 2066)]),
 7: ("Estudio", "Diccionario, libros y materias", [z("wiktionary/wiktionary_es_all", "Wikcionario", 997), z("wikipedia/wikipedia_es_history_maxi", "Historia", 688), z("wikisource/wikisource_es_all_maxi", "Wikisource", 512), z("wikipedia/wikipedia_es_mathematics_maxi", "Matemática", 335), z("wikipedia/wikipedia_es_geography_maxi", "Geografía", 316), z("wikibooks/wikibooks_es_all_maxi", "Wikilibros", 281), z("vikidia/vikidia_es_all_maxi", "Vikidia", 134)]),
 8: ("Lo tuyo", "Copia de tus programas y tu memoria", [dict(tipo="copia", nombre="Copia de lo tuyo", mb=50)]),
}
# de a grupos, para que si uno falla los demás queden. Todas con ruedas ya armadas de PyPI; sus huellas las comprueba octo_biblio
PYTHON = {"datos y cuentas": "numpy pandas scipy sympy matplotlib scikit-learn statsmodels seaborn", "imágenes": "opencv-python-headless scikit-image imageio", "web y servicios": "flask fastapi uvicorn httpx aiohttp websockets jinja2", "bases de datos y archivos": "sqlalchemy pymysql psycopg2-binary pyyaml tabulate markdown xlsxwriter ifcopenshell python-docx python-pptx pdfplumber reportlab",
          "pantallas y gráficos": "rich textual typer plotly pygame", "redes y seguridad": "scapy dnspython paramiko cryptography pycryptodome psutil", "aparatos": "pyserial pyusb", "planos y 3D": "ezdxf trimesh shapely networkx", "utilidades": "qrcode python-barcode python-dateutil pydantic tqdm feedparser pytest ipython black"}
ESENCIAL = [(8, "copia"), (1, "chico"), (2, "python"), (6, "medicine"), (2, "stackoverflow"), (2, "coder-chico"), (1, "mini")]      # en este orden; después, lo demás
clave = lambda it: it.get("id") or it.get("ruta") or it["tipo"]
def orden(n, it): return next((k for k, (b, t) in enumerate(ESENCIAL) if b == n and (clave(it) == t or it["tipo"] == "base" and t in clave(it))), 50 + {1: 0, 6: 1, 2: 2, 5: 3, 7: 4}.get(n, 5))
def sirve(it):
    """Los cerebros que esta máquina no puede usar no se bajan."""
    if it["tipo"] != "cerebro": return True
    e = lambda i: (k := cerebro(i)) and ram_mb() >= k[0]["ram"]
    return bool(e(it["id"])) and {"mini": lambda: not e("chico"), "coder-chico": lambda: not e("grande"), "mediano": lambda: "avx2" in linea("/proc/cpuinfo")}.get(it["id"], lambda: True)()
class Frenado(Exception): pass
class Mal(Exception): pass

def leer(p, d=None):
    try:
        with open(p, encoding="utf-8") as f: return json.load(f)
    except (OSError, ValueError): return d
def escribir(p, o):
    with open(p + ".n", "w", encoding="utf-8") as f: json.dump(o, f, ensure_ascii=False); f.flush(); os.fsync(f.fileno())
    os.replace(p + ".n", p)
def linea(p):
    try:
        with open(p, encoding="utf-8", errors="replace") as f: return f.read().strip()
    except OSError: return ""
def cerebro(i):
    r = []
    for l in linea(CEREBROS).splitlines():
        k = l.split("\t")
        if len(k) > 7 and k[0] == i: r.append(dict(mb=int(k[1]), ram=int(k[2]), archivo=os.path.basename(k[4]), sha=k[5], url=k[6]))
    return r
def para_que(i): return next((l.split("\t")[7] for l in linea(CEREBROS).splitlines() if l.startswith(i + "\t")), "")
def donde(a): return any(os.path.exists(f"{d}/{a}") for d in ["/data/modelos", "/mnt/medio/modelos", "/octopus/modelos", RUN + "/modelos"] + glob.glob(BASE + "/*/OCTOPUS/cerebros"))
def ram_mb(): m = re.search(r"MemTotal:\s*(\d+)", linea("/proc/meminfo")); return int(m[1]) // 1024 if m else 0
def gb(mb): return f"{mb} MB" if mb < 1000 else f"{mb / 1000:.1f} GB".replace(".", ",")
def peso(it): return sum(x["mb"] for x in cerebro(it["id"])) if it["tipo"] == "cerebro" else it["mb"]

# ---------- los lugares ----------
WIN = RUN + "/brazos-windows"; MIRA = RUN + "/brazos-mira"; AVISO = RUN + "/brazos-aviso"
def datos(): return "/data/octopus" if os.path.isdir("/data/octopus") else RUN
def lugar_guardado(): return leer(datos() + "/brazos-lugar.json") or {}
def instalado(): return os.path.exists(RUN + "/instalado")
def serie(dev):
    """El número propio de la partición: sirve para reconocerla mañana aunque cambie de sdb a sdc."""
    try:
        with open(dev, "rb") as f: b = f.read(512); f.seek(1024); e = f.read(1024)
    except OSError: return ""
    if b[3:11] == b"EXFAT   ": return b[100:104].hex()
    if b[82:87] == b"FAT32": return b[67:71].hex()
    if b[54:57] == b"FAT": return b[39:43].hex()
    if b[3:7] == b"NTFS": return b[72:80].hex()
    if e[56:58] == b"\x53\xef": return e[104:120].hex()
    return ""
def ntfs_mal(dev, carpeta=""):
    """Por qué no se puede escribir en esa partición de Windows, o nada. Lee el disco directo: no lo abre ni lo cambia. Ante cualquier duda, no."""
    try:
        with open(dev, "rb") as f:
            b = f.read(512)
            if b[3:11] == b"-FVE-FS-": return "Está cifrado con BitLocker. No puedo escribir ahí sin romper nada: usá un pendrive, o sacale BitLocker desde Windows."
            if b[3:11] != b"NTFS    ": return "No reconozco el formato de ese disco."
            sec = struct.unpack("<H", b[11:13])[0]; cl = sec * (b[13] if b[13] < 128 else 1 << 256 - b[13]); t = struct.unpack("b", b[64:65])[0]; t = cl * t if t > 0 else 1 << -t; mft = struct.unpack("<Q", b[48:56])[0] * cl
            def atributo(n, tipo):
                f.seek(mft + n * t); r = bytearray(f.read(t)); u, k = struct.unpack("<HH", r[4:8])
                if r[:4] != b"FILE" or sec != 512 or k != t // 512 + 1: raise ValueError
                for i in range(1, k):
                    if r[i * 512 - 2:i * 512] != r[u:u + 2]: raise ValueError
                    r[i * 512 - 2:i * 512] = r[u + 2 * i:u + 2 * i + 2]
                o = struct.unpack("<H", r[20:22])[0]
                while o + 8 <= t:
                    ti, la = struct.unpack("<II", r[o:o + 8])
                    if ti == 0xffffffff or not la: break
                    if ti == tipo: return bytes(r[o:o + la])
                    o += la
                raise ValueError
            v = atributo(3, 0x70); o = struct.unpack("<H", v[20:22])[0]
            if struct.unpack("<H", v[o + 10:o + 12])[0] & 0xc001: return "Tiene pendiente una revisión. Prendé Windows, dejá que revise el disco y apagalo bien."
            a = atributo(2, 0x80); x = a[struct.unpack("<H", a[32:34])[0]:]; n1, n2 = x[0] & 15, x[0] >> 4      # dónde empieza $LogFile
            if not a[8] or not n1 or not n2: raise ValueError
            f.seek(int.from_bytes(x[1 + n1:1 + n1 + n2], "little", signed=True) * cl); g = f.read(8192); mejor = None
            for q in (g[:4096], g[4096:]):
                if q[:4] != b"RSTR": continue
                h = q[struct.unpack("<H", q[24:26])[0]:]; lsn, _, _, uso, fl = struct.unpack("<QHHHH", h[:16])
                if mejor is None or lsn > mejor[0]: mejor = (lsn, uso == 0xffff or bool(fl & 2))
            limpio = mejor[1] if mejor else g[:4] in (b"\xff\xff\xff\xff", b"CHKD")
    except (OSError, ValueError, struct.error, IndexError): return "No pude comprobar que Windows lo haya dejado bien cerrado, así que no lo toco."
    if carpeta:
        for n in os.listdir(carpeta):
            if n.lower() == "hiberfil.sys":
                try:
                    with open(f"{carpeta}/{n}", "rb") as f: h = f.read(4).lower()
                except OSError: h = b"hibr"
                if h == b"hibr": return "Windows no está apagado del todo: quedó hibernado o con «Inicio rápido». Si escribo ahora puede perder archivos. Prendé Windows, sacá «Inicio rápido» (Panel de control → Opciones de energía → Elegir el comportamiento de los botones) y apagalo."
    return "" if limpio else "Windows no cerró bien ese disco: quedó hibernado, con «Inicio rápido» o se apagó de golpe. Prendé Windows, sacá «Inicio rápido» y apagalo desde Inicio → Apagar."
def discos_windows():
    """Particiones NTFS (o BitLocker) de los discos internos, de 20 GB para arriba."""
    r = []; mini = int(os.environ.get("OCTO_WIN_MIN", "20000"))
    for x in sorted(os.listdir("/sys/class/block")):
        b = "/sys/class/block/" + x
        if not re.match(r"(sd|vd|nvme|mmcblk)", x) or not os.path.exists(b + "/partition") or "/usb" in os.path.realpath(b): continue
        mb = int(linea(b + "/size") or 0) >> 11
        if mb < mini: continue
        try:
            with open("/dev/" + x, "rb") as f: s = f.read(512)
        except OSError: continue
        if s[3:11] in (b"NTFS    ", b"-FVE-FS-"): r.append(dict(id=x, dev="/dev/" + x, nombre="Disco con Windows", mb=mb, windows=True, formato="ntfs", cifrado=s[3:11] != b"NTFS    "))
    for i, x in enumerate(r):
        if len(r) > 1: x["nombre"] += f" ({gb(x['mb'])})"
    return r
def reserva(total): return max(10000, total // 10)                             # lo que siempre queda libre para Windows
TW = threading.RLock()                                                          # un solo hilo por vez abre y cierra el disco con Windows
def de_a_uno(f):
    def g(*a):
        with TW: return f(*a)
    return g
def solo_lectura(dev, poner=None):
    """Mira o cambia la traba de escritura del propio kernel (BLKROGET y BLKROSET)."""
    with open(dev, "rb") as f:
        if poner is None: return struct.unpack("i", fcntl.ioctl(f, 0x125E, b"\0" * 4))[0]
        fcntl.ioctl(f, 0x125D, struct.pack("i", poner))
NTFS = "nosuid,nodev,noexec,noatime,uid=0,gid=0,fmask=0022,dmask=0022,iocharset=utf8"
def mt(*a): return subprocess.run(["mount", *a], capture_output=True).returncode == 0
@de_a_uno
def mirar_windows(x):
    """Lugar libre y si se puede usar. Lo abre un momento, solo para leer y con la escritura trabada."""
    if x["cifrado"]: return dict(libre_mb=0, aviso=ntfs_mal(x["dev"]))
    d = f"{WIN}/{x['id']}"
    if os.path.ismount(d): u = shutil.disk_usage(d); return dict(libre_mb=max(0, (u.free >> 20) - reserva(u.total >> 20)), aviso="", tiene=os.path.exists(d + "/OCTOPUS/brazo.json"))
    os.makedirs(WIN, 0o700, exist_ok=True); os.makedirs(d, 0o700, exist_ok=True); subprocess.run(["modprobe", "-q", "ntfs3"]); era = solo_lectura(x["dev"]); solo_lectura(x["dev"], 1)
    try:
        if not mt("-t", "ntfs3", "-o", NTFS + ",ro", x["dev"], d): return dict(libre_mb=0, aviso="No lo pude abrir. Prendé Windows y revisá ese disco.")
        try: u = shutil.disk_usage(d); return dict(libre_mb=max(0, (u.free >> 20) - reserva(u.total >> 20)), aviso=ntfs_mal(x["dev"], d), tiene=os.path.exists(d + "/OCTOPUS/brazo.json"))
        finally: desmontar(d)
    finally:
        if not era: solo_lectura(x["dev"], 0)
@de_a_uno
def montar_windows(x, escribir):
    """La partición entera queda en una carpeta que solo ve root; los brazos ven solamente OCTOPUS."""
    d, v, bus = f"{WIN}/{x['id']}", f"{BASE}/{x['id']}", f"{RUN}/archivos/discos/{x['id']}"
    if os.path.ismount(v + "/OCTOPUS") and (not escribir or not os.statvfs(d).f_flag & os.ST_RDONLY): return v
    prestado = os.path.ismount(bus)                                            # el buscador de archivos lo tiene abierto para leer: se le devuelve igual
    if escribir:
        if any(y["cifrado"] is False and linea_hiber(y) for y in discos_windows() if y["id"] != x["id"]): raise Mal("Windows no está apagado del todo (hibernado o con «Inicio rápido»). Prendelo, sacá «Inicio rápido» y apagalo.")
        i = mirar_windows(x) if not os.path.ismount(d) else dict(aviso=ntfs_mal(x["dev"], d))
        if i["aviso"]: raise Mal(i["aviso"])
    if not cerrar_windows(x["id"]) or prestado and not desmontar(bus): raise Mal("Ese disco está en uso. Cerrá los archivos que tengas abiertos de ahí y probá de nuevo.")
    os.makedirs(WIN, 0o700, exist_ok=True); os.makedirs(d, 0o700, exist_ok=True); subprocess.run(["modprobe", "-q", "ntfs3"]); solo_lectura(x["dev"], 0 if escribir else 1)
    if not mt("-t", "ntfs3", "-o", NTFS + ("" if escribir else ",ro"), x["dev"], d): solo_lectura(x["dev"], 1); raise Mal("No lo pude abrir para guardar. Prendé Windows, revisá ese disco y apagalo bien.")
    if prestado: mt("--bind", d, bus) and mt("-o", "remount,bind,ro,nosuid,nodev,noexec", bus)
    if escribir: os.makedirs(d + "/OCTOPUS", exist_ok=True)
    if not os.path.isdir(d + "/OCTOPUS"): cerrar_windows(x["id"]); raise Mal("Ya no está la carpeta OCTOPUS en ese disco.")
    os.makedirs(v, 0o755, exist_ok=True)
    if not mt("-t", "tmpfs", "-o", "size=64k,mode=755,nosuid,nodev,noexec", "tmpfs", v): raise Mal("No pude preparar la carpeta.")
    os.makedirs(v + "/OCTOPUS")
    if not mt("--bind", d + "/OCTOPUS", v + "/OCTOPUS"): raise Mal("No pude abrir la carpeta OCTOPUS.")
    return v
def linea_hiber(y):
    """Otro disco de Windows sin cerrar quiere decir que Windows está suspendido: tampoco se escribe en este."""
    return "BitLocker" not in (m := mirar_windows(y)["aviso"]) and ("hibernado" in m)
@de_a_uno
def cerrar_windows(i):
    v, d = f"{BASE}/{i}", f"{WIN}/{i}"; os.sync(); bus = f"{RUN}/archivos/discos/{i}"
    if os.path.ismount(v + "/OCTOPUS") and not desmontar(v + "/OCTOPUS"): return False
    if os.path.ismount(v): desmontar(v)
    if os.path.ismount(d) and os.path.ismount(bus) and not desmontar(bus): return False
    return not os.path.ismount(d) or desmontar(d)
def montados():
    r = {}
    for l in linea("/proc/mounts").splitlines(): k = l.split(); r.setdefault(k[0], k[1].replace("\\040", " "))
    return r
def pendrives():
    """Particiones de discos USB que no sean el de arranque ni el de OCTODATA. Con "aviso", uno que no se toca y por qué."""
    if os.environ.get("OCTO_BRAZOS_PRUEBA"): return [dict(id=os.path.basename(p), dev=p, nombre="Pendrive " + os.path.basename(p), mb=os.path.getsize(p) >> 20 if os.path.isfile(p) else int(linea("/sys/block/" + os.path.basename(p) + "/size") or 0) >> 11) for p in os.environ["OCTO_BRAZOS_PRUEBA"].split(":") if os.path.exists(p)]
    m, r, propio = montados(), [], arranque()
    for d in sorted(os.listdir("/sys/block")):
        b = "/sys/block/" + d
        if not d.startswith("sd") or "/usb" not in os.path.realpath(b): continue
        ps = sorted(x for x in os.listdir(b) if x.startswith(d) and os.path.isdir(f"{b}/{x}"))
        if d == propio or any(m.get("/dev/" + x, "").startswith(("/data", "/mnt/medio", "/octopus")) or m.get("/dev/" + x) == "/" for x in ps + [d]): continue
        nom = " ".join((linea(b + "/device/vendor") + " " + linea(b + "/device/model")).split()) or "Pendrive"
        cand = [(int(linea(f"{b}/{x}/size") or 0), x) for x in ps] or [(int(linea(b + "/size") or 0), d)]
        t, x = max(cand)
        if not t: continue                                                         # lector de tarjetas vacío
        p = dict(id=x, dev="/dev/" + x, nombre=nom[:40], mb=t >> 11)
        if es_octopus(d, ps): p.update(mb=int(linea(b + "/size") or 0) >> 11, aviso="Es otro pendrive de OCTOPUS, no el que arrancó. No lo toco para no borrar lo que tenga.")
        elif t >> 11 < 200: p["aviso"] = "Es muy chico: con uno de 8 GB ya entra lo esencial."
        r.append(p)
    return r
def arranque():
    """El disco del que arrancó OCTOPUS (sda), o nada. Lo anota el initramfs; /mnt/medio se ve como un loop."""
    return os.path.basename(linea(os.environ.get("OCTO_MEDIO_DEV", "/mnt/medio.dev")))
def es_octopus(d, ps):
    try:
        with open("/dev/" + d, "rb") as f: f.seek(32768 + 40); iso = f.read(11) == b"OCTOPUS_X64"
    except OSError: iso = False
    return iso or any(tipo_fs("/dev/" + y)[1].startswith("OCTO") for y in ps or [d])
def tipo_fs(dev):
    """(formato, etiqueta) mirando el comienzo de la partición."""
    try:
        with open(dev, "rb") as f: s = f.read(512); f.seek(1024); e = f.read(1024)
    except OSError: return "", ""
    if s[3:11] == b"EXFAT   ": return "exfat", ""
    if s[82:87] == b"FAT32": return "vfat", s[71:82].decode("latin1").strip()
    if s[54:57] == b"FAT": return "vfat", s[43:54].decode("latin1").strip()
    if s[3:7] == b"NTFS": return "ntfs", ""
    if e[56:58] == b"\x53\xef": return "ext", e[120:136].rstrip(b"\0").decode("latin1")
    return "", ""
def montar(p, escribir=False):
    """Uno que todavía no es un brazo se abre solo para leer: así se puede sacar sin avisar."""
    d = f"{BASE}/{p['id']}"
    if os.path.ismount(d):
        if not escribir or not os.statvfs(d).f_flag & os.ST_RDONLY: return d
        subprocess.run(["mount", "-o", "remount,rw", d], capture_output=True)
        if not os.statvfs(d).f_flag & os.ST_RDONLY: return d
        if not desmontar(d): raise Mal("El pendrive está ocupado. Cerrá lo que tengas abierto de ahí y probá de nuevo.")
    f = tipo_fs(p["dev"])[0]
    if f == "ext" and os.environ.get("OCTO_BRAZOS_PRUEBA"): f = "ext4"       # solo en tests/brazos: ahí no hay vfat
    elif f not in ("vfat", "exfat"): raise Mal("Tiene un formato que no uso, así que no lo toco. Si es un pendrive que podés vaciar, formatealo en exFAT desde Windows (eso borra lo que tenga).")
    os.makedirs(d, 0o755, exist_ok=True); o = "nosuid,nodev,noexec,noatime" + {"vfat": ",uid=0,gid=0,fmask=0022,dmask=0022,utf8,shortname=mixed", "exfat": ",uid=0,gid=0,fmask=0022,dmask=0022,iocharset=utf8"}.get(f, "") + ("" if escribir else ",ro")
    if subprocess.run(["mount", "-t", f, "-o", o + (",loop" if os.path.isfile(p["dev"]) else ""), p["dev"], d], capture_output=True).returncode: raise Mal("No lo pude abrir. Probá sacarlo con seguridad en Windows y enchufarlo de nuevo.")
    if escribir and os.statvfs(d).f_flag & os.ST_RDONLY: raise Mal("El pendrive está protegido contra escritura.")
    return d
def desmontar(d): os.sync(); return subprocess.run(["umount", d], capture_output=True).returncode == 0

# ---------- bajar ----------
class Tramos:
    """Un archivo grande en tramos (.zimaa, .zimab…): en FAT32 no entran archivos de más de 4 GB. En exFAT va entero. Lo lee igual la enciclopedia."""
    def __init__(s, fin, partir): s.fin, s.partir = fin, partir
    def nom(s, i): return s.fin + (chr(97 + i // 26) + chr(97 + i % 26) if s.partir else "")
    def hechos(s, suf=".parcial"):
        if not s.partir: return [s.fin + suf] if os.path.exists(s.fin + suf) else []
        r, i = [], 0
        while os.path.exists(s.nom(i) + suf): r.append(s.nom(i) + suf); i += 1
        return r
    def van(s): return sum(os.path.getsize(p) for p in s.hechos())
    def escribir(s, desde, b):
        while b:
            i = desde // PARTE if s.partir else 0; hueco = PARTE - desde % PARTE if s.partir else len(b)
            with open(s.nom(i) + ".parcial", "ab") as f: f.write(b[:hueco])
            desde += min(hueco, len(b)); b = b[hueco:]
    def listo(s): return os.path.exists(s.nom(0))
    def huella(s, avance):
        h, n = hashlib.sha256(), 0
        for p in s.hechos():
            with open(p, "rb") as f:
                for b in iter(lambda: f.read(1 << 20), b""): h.update(b); n += len(b); avance(n)
        return h.hexdigest()
    def cerrar(s):
        for p in s.hechos()[::-1]: os.replace(p, p[:-8])                    # el primero al final: recién ahí cuenta como listo
    def tirar(s):
        for p in s.hechos(): os.unlink(p)
def abrir(u, desde=0):
    import ssl
    ca = next((x for x in ("/etc/ssl/certs/ca-certificates.crt", "/etc/ssl/cert.pem") if os.path.exists(x)), None)
    if not u.startswith("https://") and not os.environ.get("OCTO_KIWIX_RAIZ"): raise Mal("La dirección no es segura.")
    return urllib.request.urlopen(urllib.request.Request(u, headers={"User-Agent": "OCTOPUS-OS", **({"Range": f"bytes={desde}-"} if desde else {})}), timeout=60, context=ssl.create_default_context(cafile=ca) if u.startswith("https") else None)
def ultima(ruta):
    car, pre = ruta.rsplit("/", 1)
    with abrir(KIWIX + car + "/") as r: h = r.read(20 << 20).decode("utf-8", "replace")
    n = sorted(set(re.findall(r"(?<![\w.-])" + re.escape(pre) + r"_\d{4}-\d{2}\.zim(?=[\"'<])", h)))
    if not n: raise Mal("No lo encontré en la página de Kiwix.")
    with abrir(KIWIX + car + "/" + n[-1] + ".sha256") as r: s = re.match(r"\s*([0-9a-f]{64})\b", r.read(500).decode("ascii", "replace"))
    if not s: raise Mal("Kiwix no me dio la huella: no lo bajo.")
    return n[-1], s[1], KIWIX + car + "/" + n[-1]
def bajar(url, sha, fin, partir, avance, seguir, esperas=(2, 5, 10, 30, 60, 60)):
    t = Tramos(fin, partir); fallas = 0
    if t.listo(): return
    while True:
        van = t.van()
        try:
            with abrir(url, van) as r:
                if van and r.status != 206: t.tirar(); van = 0
                tot = van + int(r.headers.get("Content-Length") or 0)
                if shutil.disk_usage(os.path.dirname(fin)).free < tot - van + (50 << 20): raise Mal(f"No entra: hacen falta {(tot - van) / 1e9:.1f} GB libres en este pendrive.".replace(".", ",", 1))
                while b := r.read(1 << 20): t.escribir(van, b); van += len(b); fallas = 0; avance("bajando", van, tot); seguir()
            if van < tot: raise OSError("se cortó")
        except urllib.error.HTTPError as e:
            if e.code != 416: raise Mal(f"La página respondió {e.code}. Pruebo más tarde; lo bajado queda.")
        except OSError as e:
            if getattr(e, "errno", 0) == 28: raise Mal("Se llenó ese lugar mientras bajaba. Lo bajado queda: elegí otro o hacé espacio.")
            if not os.path.isdir(os.path.dirname(fin)) or getattr(e, "errno", 0) in (5, 30): raise Mal("Se desconectó el pendrive. Enchufalo de nuevo y sigo desde ahí.")
            if fallas >= len(esperas): raise Mal("Se cortó internet. Lo bajado queda: sigo solo cuando vuelva.")
            for _ in range(esperas[fallas]): seguir(); time.sleep(1)
            fallas += 1; continue
        if t.huella(lambda n: (avance("comprobando", n, van), seguir())) != sha: t.tirar(); raise Mal("Vino dañado (la huella no coincide): lo borré y lo bajo de nuevo.")
        t.cerrar(); os.sync(); return

class Brazos:
    def __init__(s):
        s.discos, s.pausa, s.avisos, s.act, s.sacados, s.vel, s.cambio = [], False, {}, None, set(), 0.0, threading.Event(); s.tr = threading.RLock(); s.red = None; s.perdido = None; s.vistos = {}; s.preparando = False; s.duda = ""; s.fallo = (0, ""); s.primero = 0; s.no = set(); s.media = {}; s.vaciando = None; s.hecho = (0, "", ""); s.lista_barra = None; s.conocidos = None
        s.items = [(n, i, it) for n, (_, _, its) in BRAZOS.items() for i, it in enumerate(its) if sirve(it)]
    # ----- qué hay en cada pendrive -----
    def mirar(s):
        ahora, l, m = pendrives(), [], montados()
        ins = instalado(); propio = next((k for k, v in m.items() if v == "/data"), None) or ("disco" if ins else None)      # el lugar libre de donde vive OCTOPUS también sirve. Instalado, /data es una carpeta del disco, no un montaje
        if propio:
            os.path.lexists(BASE + "/octodata") or os.symlink("/data", BASE + "/octodata"); fs = next((x.split()[2] for x in linea("/proc/mounts").splitlines() if x.split()[1] == "/data"), "ext4")
            u = shutil.disk_usage("/data"); queda = 3000 if ins else 1000; libre = max(0, (u.free >> 20) - queda); suyo = os.path.exists("/data/OCTOPUS/brazo.json")      # siempre queda aire para el sistema
            o = dict(id="octodata", dev=propio, nombre="El disco de esta PC" if ins else "El pendrive de OCTOPUS", mb=u.total >> 20, libre_mb=libre, formato=fs, estado="brazo" if suyo else "libre", serie="octodata")
            if not suyo and libre < s.minimo(): o.update(estado="no", aviso=f"Le quedan {gb(u.free >> 20)} libres: no alcanza sin llenarlo.")
            l.append(o)
        elif arranque().startswith(("sd", "mmcblk")):
            e = linea(RUN + "/persist.txt").split(" ")[0]; o = dict(id="octodata", dev="", nombre="El pendrive de OCTOPUS", mb=int(linea(f"/sys/block/{arranque()}/size") or 0) >> 11, libre_mb=0, estado="no", serie="octodata")
            if s.preparando: o["aviso"] = "Lo estoy preparando: puede tardar un par de minutos. No lo saques."
            elif e == "estado=limpio": o["aviso"] = "Arrancaste en limpio: ahí no toco nada. Reiniciá para usarlo."
            elif e in ("estado=solo_lectura", "estado=error_montaje"): o["aviso"] = "Está fallando y quedó solo para leer. Usá otro."
            else: o.update(preparar=2 if s.duda else 1, aviso="Falta prepararlo para guardar." if not s.duda else f"Al final ya hay una partición de {s.duda} MB que no terminó o no reconozco. Para usarlo hay que borrarla, con lo que tenga.")
            l.append(o)
        g = lugar_guardado(); abierta = os.path.exists(MIRA) and time.time() - os.path.getmtime(MIRA) < 30
        for x in discos_windows():                                              # se miran solo con la pantalla abierta, o si el dueño ya lo había elegido
            x["serie"] = serie(x["dev"]); suyo = x["serie"] and x["serie"] in g.get("windows", [])
            if suyo and x["id"] not in s.sacados and not x["cifrado"]:
                try:
                    montar_windows(x, False)
                    if not os.path.exists(f"{BASE}/{x['id']}/OCTOPUS/brazo.json"): raise Mal("")
                    u = shutil.disk_usage(f"{WIN}/{x['id']}"); x.update(estado="brazo", libre_mb=max(0, (u.free >> 20) - reserva(u.total >> 20))); l.append(x); continue
                except (Mal, OSError): cerrar_windows(x["id"])
            if x["serie"] not in s.vistos and not x["cifrado"]:
                if not abierta: continue
                try: s.vistos[x["serie"]] = mirar_windows(x)
                except OSError: s.vistos[x["serie"]] = dict(libre_mb=0, aviso="No lo pude abrir.")
            i = mirar_windows(x) if x["cifrado"] else s.vistos[x["serie"]]; x.update(libre_mb=i["libre_mb"], estado="no" if i["aviso"] else "libre", aviso=i["aviso"] or None)
            if x["estado"] == "libre" and x["libre_mb"] < s.minimo(): x.update(estado="no", aviso="No tiene lugar de sobra: siempre le dejo espacio libre a Windows.")
            l.append(x)
        for x in ahora:
            if s.vaciando and PD.padre(x["id"]) == s.vaciando["d"]: l.append(dict(x, estado="vaciando", aviso=s.vaciando["paso"] + ". No lo saques.")); continue
            x["serie"] = serie(x["dev"])
            if x["id"] in s.sacados: l.append(dict(x, estado="sacar")); continue
            if x.get("aviso"): l.append(s.de_afuera(dict(x, estado="no"), "Otro OCTOPUS, con todo lo que tenga guardado" if "OCTOPUS" in x["aviso"] else "")); continue
            x.update(estado="libre", formato=tipo_fs(x["dev"])[0])
            try: d = montar(x); x["libre_mb"] = shutil.disk_usage(d).free >> 20; x["estado"] = "brazo" if os.path.exists(d + "/OCTOPUS/brazo.json") else "libre"
            except Mal as e: x["estado"] = "no"; x["aviso"] = str(e)
            except OSError: continue
            s.de_afuera(x)
            pide = s.minimo()
            if x["estado"] == "libre" and x["libre_mb"] < pide: x.update(estado="no", aviso=f"Le quedan {gb(x['libre_mb'])} libres y la parte más chica que me falta pide {gb(pide)}.")
            l.append(x)
        for i in [i for i in s.media if i not in {x["id"] for x in ahora}]: PD.quitar(s.media.pop(i), True)      # lo sacaron de golpe
        s.barra([x for x in l if x["id"] in {y["id"] for y in ahora}])
        vivos = {x["id"] for x in ahora} | {x["id"] for x in l if x.get("windows")}; s.sacados &= vivos; s.no &= vivos | {"octodata"}
        for n in os.listdir(NO) if os.path.isdir(NO) else []:
            if n not in vivos: os.unlink(f"{NO}/{n}")
        for d in os.listdir(BASE):
            if d not in vivos and d != "octodata" and not os.path.ismount(f"{WIN}/{d}"): subprocess.run(["umount", "-l", f"{BASE}/{d}"], capture_output=True); shutil.rmtree(f"{BASE}/{d}", ignore_errors=True) if not os.path.ismount(f"{BASE}/{d}") else None; s.cambio.set()
        antes = {x["id"] for x in s.discos if x["estado"] == "brazo"}
        for x in s.discos:                                                     # lo sacaron sin avisar: se dice, no se sigue en otro lado
            if x["estado"] == "brazo" and x["id"] != "octodata" and x["id"] not in {y["id"] for y in l}:      # vaciarlo a propósito no pasa por acá: sigue en la lista
                 s.perdido = dict(nombre=x["nombre"], serie=x.get("serie"))
        if s.perdido and any(x.get("serie") == s.perdido["serie"] and x["estado"] != "no" for x in l): s.perdido = None
        with s.tr: s.discos = l
        if {x["id"] for x in l if x["estado"] == "brazo"} != antes: open(RUN + "/ia-cambiar", "w").close(); s.cambio.set()      # octo-infer vuelve a mirar qué cerebros hay
    # ----- los pendrives, para el dueño -----
    def propias(s): return [BASE + "/", PD.MEDIA + "/", RUN + "/archivos/"]
    def raiz(s): return arranque() or ("interno" if instalado() else "")
    def de_afuera(s, x, otro=""):
        """Se ve en Archivos (uno común, para leer y guardar; un brazo o uno de Windows, solo para mirar), y se dice qué tiene y si se puede vaciar."""
        if os.environ.get("OCTO_BRAZOS_PRUEBA"): return x
        i, d, m = x["id"], f"{BASE}/{x['id']}", s.media.get(x["id"]); f = x.get("formato")
        if not m and not otro:
            c = PD.carpeta(x, [os.path.basename(v) for v in s.media.values()]); si = False
            if f in ("vfat", "exfat") and x["estado"] == "brazo": si = PD.mostrar(d, c)
            elif f in ("vfat", "exfat") and os.path.ismount(d) and desmontar(d):
                si = PD.prestar(x["dev"], f, d, c)
                if not si: PD.quitar(c); montar(x)
            elif f == "ntfs": si = PD.mostrar_ntfs(x["dev"], c)
            if si: s.media[i] = m = c
            else: PD.quitar(c)
        if m and f == "exfat" and x["estado"] != "brazo": subprocess.run(["sync", "-f", m], capture_output=True)      # exFAT no tiene «flush»: lo copiado baja enseguida
        e = PD.padre(i); x.update(ruta=m or "", contenido=PD.contenido(m or d, otro), no_vacia=PD.por_que_no(e, s.raiz(), s.propias())); x["huella"] = "" if x["no_vacia"] else PD.huella(e)
        return x
    def devolver(s, x):
        """Deja de estar abierto para el dueño: para usarlo de brazo, sacarlo o vaciarlo."""
        m = s.media.get(x["id"])
        if m and not PD.quitar(m): return False
        s.media.pop(x["id"], None); return True
    def barra(s, l):
        """La lista para la barra del escritorio (octo-pendrive), y el aviso cuando aparece uno nuevo."""
        t = "".join("\t".join([x["id"], x["nombre"], gb(x["mb"]), x["estado"], x.get("ruta") or ""]) + "\n" for x in l); ids = {x["id"] for x in l}
        nuevo = next((i for i in ids if s.conocidos is not None and i not in s.conocidos), None); s.conocidos = ids
        if t == s.lista_barra: return
        s.lista_barra = t
        try:
            for f, v in ((RUN + "/pendrives.txt", t), (RUN + "/pendrive-nuevo", nuevo)):
                if v is None: continue
                with open(f + ".n", "w", encoding="utf-8") as o: o.write(v)
                os.chmod(f + ".n", 0o644); os.replace(f + ".n", f)
        except OSError: return
        subprocess.run(["pkill", "-RTMIN+11", "-x", "waybar"], capture_output=True)
    def vaciar(s, x, h):
        """En un hilo: comprueba, borra y formatea. El sí ya lo dio el dueño en la pantalla, y la huella dice a cuál."""
        v, d = s.vaciando, PD.padre(x["id"])
        def cerrar():
            os.makedirs(NO, exist_ok=True); open(f"{NO}/{x['id']}", "w").close()      # que el buscador lo suelte
            for _ in range(30):
                if s.act and s.act["disco"] == x["id"]: s.act["frenar"] = True
                elif s.devolver(x):
                    for _, m in PD.montajes(d): subprocess.run(["umount", m], capture_output=True)
                    if not PD.montajes(d): return True
                time.sleep(.5)
            return False
        try:
            PD.vaciar(d, h, s.raiz(), s.propias(), cerrar, lambda t: v.update(paso=t)); g = lugar_guardado()
            if g.get("serie") and g.get("serie") == x.get("serie"): escribir(datos() + "/brazos-lugar.json", dict(windows=g.get("windows", [])))
            s.hecho = (time.time(), f"«{x['nombre']}» quedó vacío", "Está formateado y comprobado. Podés usarlo para los brazos o para tus cosas: se ve en Archivos.")
        except PD.Mal as e: s.fallo = (time.time(), str(e))
        except OSError: s.fallo = (time.time(), "El pendrive dejó de contestar. ¿Se desconectó?")
        except Exception as e: s.fallo = (time.time(), "Algo salió mal y no lo terminé. Sacá el pendrive y probá de nuevo."); print(type(e).__name__, e, file=sys.stderr, flush=True)
        finally:
            try: os.unlink(f"{NO}/{x['id']}")
            except OSError: pass
            s.vaciando = None; s.cambio.set()
    def minimo(s):
        """Lo que tiene que haber libre para guardar aunque sea una parte de lo que falta (la misma cuenta que lugar)."""
        return int(min([peso(it) * 1.03 + 151 for _, _, it in s.items if it["tipo"] != "copia" and not s.listo(it)] or [0]))
    def mios(s): return [x for x in s.discos if x["estado"] == "brazo"]
    def elegido(s): e = lugar_guardado().get("serie"); return next((x for x in s.discos if x.get("serie") == e), None) if e else None
    def donde_va(s):
        """Dónde se escribe: solo en el lugar elegido. Sin uno elegido (los de antes de la 0.25.3), en los que ya eran brazos."""
        return [x for x in s.mios() if x.get("serie") == e] if (e := lugar_guardado().get("serie")) else s.mios()
    def entra(s, x, falta):
        """Cuánto ocupa lo que falta y cuánto de eso entra en ese lugar, en el orden en que se baja."""
        libre = x.get("libre_mb") or 0; todo = va = 0; esencial = True
        for n, it in falta:
            p = peso(it); todo += p
            if libre > p * 1.03 + 150: libre -= p; va += p
            elif orden(n, it) < 50: esencial = False
        return dict(todo_mb=todo, entra_mb=va, esencial=esencial)
    def elegir(s, x):
        g = lugar_guardado(); w = g.get("windows", [])
        if x.get("windows") and x["serie"] not in w: w = w + [x["serie"]]
        escribir(datos() + "/brazos-lugar.json", dict(serie=x["serie"], nombre=x["nombre"], windows=w)); s.perdido = None
    def carpeta(s, x, it): return f"{BASE}/{x['id']}/OCTOPUS/" + {"cerebro": "cerebros", "base": "enciclopedia", "python": "python", "copia": "copias"}[it["tipo"]]
    def nombres(s, it): return [a["archivo"] for a in cerebro(it["id"])] if it["tipo"] == "cerebro" else [it["ruta"].rsplit("/", 1)[1] + "_"] if it["tipo"] == "base" else []
    def en(s, x, it):
        d = s.carpeta(x, it)
        if it["tipo"] == "cerebro": return all(os.path.exists(f"{d}/{a}") for a in s.nombres(it))
        if it["tipo"] == "base": pre = s.nombres(it)[0]; return os.path.isdir(d) and any(re.fullmatch(re.escape(pre) + r"\d{4}-\d{2}\.zim(aa)?", a) and os.path.exists(f"{d}/{a}.indice") for a in os.listdir(d))
        if it["tipo"] == "python": return bool(leer(d + "/completo.json"))
        return (leer(d + "/ultima.json") or {}).get("dia") == datetime.date.today().isoformat()
    def a_medias(s, x, it):
        d = s.carpeta(x, it); return sum(os.path.getsize(f"{d}/{a}") for a in os.listdir(d) if any(a.startswith(p) for p in s.nombres(it))) if os.path.isdir(d) else 0
    def listo(s, it): return it["tipo"] == "cerebro" and all(map(donde, s.nombres(it))) or any(s.en(x, it) for x in s.mios())
    def lugar(s, it):
        """El lugar para esta parte: donde ya había empezado, o el que tiene menos lugar de los que alcanzan."""
        l = [(s.a_medias(x, it), x) for x in s.donde_va()]; l = [(v, x) for v, x in l if x.get("libre_mb", 0) + (v >> 20) > peso(it) * 1.03 + 150]
        return min(l, key=lambda t: (-t[0], t[1]["libre_mb"]))[1] if l else None
    # ----- trabajar -----
    def aire(s):
        """Con muy poca RAM libre, espera: así el escritorio no se ahoga mientras baja (sobre todo desde el pendrive con 4 GB)."""
        for _ in range(60):
            m = re.search(r"MemAvailable:\s*(\d+)", linea("/proc/meminfo"))
            if not m or int(m[1]) > 180000 or s.pausa: return
            s.seguir(); time.sleep(1)
    def seguir(s):
        if s.pausa or s.act and (s.act.get("frenar") or not any(x["id"] == s.act["disco"] for x in s.mios())): raise Frenado
    def avance(s, que, van, tot):
        a = s.act; t = time.time(); a.update(que=que, van=van, tot=tot or a["tot"]); v = a.setdefault("v", [t, van])
        if t - v[0] >= 5: s.vel = (van - v[1]) / (t - v[0]) if que == "bajando" and van >= v[1] else 0.0; a["v"] = [t, van]
    def hacer(s, x, it):
        d = s.carpeta(x, it); os.makedirs(d, exist_ok=True)
        if it["tipo"] == "cerebro":
            hecho = 0; todo = sum(a["mb"] for a in cerebro(it["id"])) << 20
            for a in cerebro(it["id"]): bajar(a["url"], a["sha"], f"{d}/{a['archivo']}", False, lambda q, v, t, h=hecho: s.avance(q, h + v, todo), s.seguir); hecho += a["mb"] << 20
        elif it["tipo"] == "base":
            pre = s.nombres(it)[0][:-1]; ya = sorted(a for a in os.listdir(d) if re.fullmatch(re.escape(pre) + r"_\d{4}-\d{2}\.zim(aa)?", a))
            if ya: nom = re.sub("aa$", "", ya[-1])
            else: nom, sha, url = ultima(it["ruta"]); bajar(url, sha, f"{d}/{nom}", x["formato"] in ("vfat", "ext") and it["mb"] > PARTE >> 20, s.avance, s.seguir)
            s.act["que"] = "ordenando"; f = next(p for p in (f"{d}/{nom}", f"{d}/{nom}aa") if os.path.exists(p)); r = subprocess.run([ZIM, "indice", f], capture_output=True, text=True)
            if r.returncode: raise Mal("Bajó bien, pero no pude armar el índice: " + r.stderr.strip()[-120:])
            for a in os.listdir(d):
                if re.fullmatch(re.escape(pre) + r"_\d{4}-\d{2}\.zim\w*(\.parcial|\.indice)?", a) and not a.startswith(nom): os.unlink(f"{d}/{a}")      # la edición anterior
        elif it["tipo"] == "python": s.python(d)
        else: s.copia(d)
    def python(s, d):
        import octo_biblio as B
        os.makedirs(d + "/ruedas", exist_ok=True); cat = leer(d + "/catalogo.json", {}); mal = []; nombres = [n for g in PYTHON.values() for n in g.split()]
        for i, n in enumerate(nombres):
            s.seguir(); s.avance("bajando", i, len(nombres)); s.act["detalle"] = f"{n}, {i + 1} de {len(nombres)}"
            try:
                for k, r in B.resolver([n], usar_locales=False).items():
                    f = f"{d}/ruedas/{r['archivo']}"
                    if not os.path.exists(f) or hashlib.sha256(open(f, "rb").read()).hexdigest() != r["sha256"]:
                        b = B.traer(r["url"], B.TOPE); s.seguir()
                        if hashlib.sha256(b).hexdigest() != r["sha256"]: raise B.Mal("la huella no coincide")
                        with open(f + ".parcial", "wb") as o: o.write(b)
                        os.replace(f + ".parcial", f)
                    with zipfile.ZipFile(f) as zf: r["modulos"] = B.modulos(zf)
                    r["pedida"] = k == B.canonicalize_name(n) or cat.get(k, {}).get("pedida", False); cat[k] = r
                escribir(d + "/catalogo.json", cat)
            except B.Mal as e:
                if "llegar a PyPI" in str(e): raise Mal("No llego a PyPI, el depósito de Python. Sigo solo cuando vuelva internet.")
                mal.append(f"{n} ({e})")
        usadas = {r["archivo"] for r in cat.values()}
        for a in os.listdir(d + "/ruedas"):
            if a not in usadas: os.unlink(f"{d}/ruedas/{a}")
        if not cat: raise Mal("No pude bajar ninguna biblioteca.")
        escribir(d + "/completo.json", dict(dia=datetime.date.today().isoformat(), cuantas=len(cat), no_salieron=mal)); os.sync()
    def copia(s, d):
        """Programas, recetas, notas y memoria. Las claves (Groq, HP, Wi-Fi) no van: el pendrive se puede perder."""
        o = "/data/octopus" if os.path.isdir("/data/octopus") else RUN; hoy = datetime.date.today().isoformat(); f = f"{d}/octopus-{hoy}.zip"; n = 0
        with zipfile.ZipFile(f + ".n", "w", zipfile.ZIP_DEFLATED) as zf:
            for q in ("biblioteca", "recetas", "memoria.txt", "notas.txt", "historial.txt", "charla_ia.txt", "aspecto.txt", "practica.json"):
                p = os.path.join(o, q); l = [p] if os.path.isfile(p) else [os.path.join(a, b) for a, _, fs in os.walk(p) for b in fs]
                for a in l:
                    if not os.path.islink(a): zf.write(a, os.path.relpath(a, o)); n += 1
        with zipfile.ZipFile(f + ".n") as zf:
            if zf.testzip(): raise Mal("La copia salió dañada.")
        os.replace(f + ".n", f); l = sorted(a for a in os.listdir(d) if re.fullmatch(r"octopus-\d{4}-\d\d-\d\d\.zip", a))
        for a in l[:-7]: os.unlink(f"{d}/{a}")
        escribir(d + "/ultima.json", dict(dia=hoy, archivos=n)); os.sync()
    def proximo(s):
        for n, i, it in sorted(s.items, key=lambda t: (t[0] != s.primero, orden(t[0], t[2]), t[1])):
            if time.time() >= s.avisos.get((n, i), (0, ""))[0] and not s.listo(it) and (x := s.lugar(it)): return x, n, i, it
    def obrero(s):
        while True:
            t = None if s.pausa or s.bateria() else s.proximo()
            if not t: s.act = None; s.luz(False); s.cambio.wait(20); s.cambio.clear(); continue
            x, n, i, it = t; k = (n, i); s.act = dict(disco=x["id"], brazo=n, item=i, que="buscando", van=0, tot=peso(it) << 20); s.vel = 0.0; s.luz(it["tipo"] != "copia"); no = lambda e, seg: s.avisos.__setitem__(k, (time.time() + seg, e))
            try: s.aire(); s.abrir(x, True); s.hacer(x, it); s.avisos.pop(k, None); it["tipo"] == "cerebro" and open(RUN + "/ia-cambiar", "w").close(); s.red = True
            except Frenado: pass
            except Mal as e: no(str(e), 300)
            except urllib.error.HTTPError as e: no(f"La página respondió {e.code}. Pruebo más tarde.", 1800)
            except urllib.error.URLError: s.red = False; no("No hay internet. Sigo solo cuando vuelva.", 60)
            except OSError as e: no("Se llenó ese lugar. Elegí otro o hacé espacio." if e.errno == 28 else "No pude escribir ahí. ¿Está protegido o se desconectó?", 60)
            except Exception as e: no("Algo salió mal con esta parte; pruebo más tarde.", 1800); print(type(e).__name__, e, file=sys.stderr, flush=True)
            s.act = None
            try: s.abrir(x, False)
            except (Mal, OSError): pass
    def abrir(s, x, escribir):
        """Para escribir solo mientras baja; después vuelve a quedar para leer nada más."""
        if x["id"] == "octodata": return
        d = f"{BASE}/{x['id']}"
        if x.get("windows"): montar_windows(x, escribir) if escribir else s.cerrar_escritura(x); return
        if escribir: montar(x, True)
        elif os.path.ismount(d) and x["id"] not in s.sacados: os.sync(); subprocess.run(["mount", "-o", "remount,ro", d], capture_output=True)
    @de_a_uno
    def cerrar_escritura(s, x):
        """Windows: al terminar de bajar se cierra del todo y se vuelve a abrir solo para leer, con la escritura trabada."""
        if x["id"] in s.sacados: return
        for _ in range(20):
            if cerrar_windows(x["id"]): break
            time.sleep(.5)
        else: subprocess.run(["mount", "-o", "remount,ro", f"{WIN}/{x['id']}"], capture_output=True); return
        solo_lectura(x["dev"], 1); montar_windows(x, False)
    def preparar(s, terminar):
        """El pendrive del que arrancó OCTOPUS: lo mismo que «Sin guardar» en la barra. Lo pide el dueño con el botón."""
        try:
            f = RUN + "/guardar-duda.txt"; r = subprocess.run(["/octopus/bin/octo-equipo", "guardado", "terminar" if terminar else "crear"], capture_output=True, text=True, env={k: v for k, v in os.environ.items() if not k.startswith("PYTHON")}); s.duda = linea(f)
            if r.returncode and not s.duda: s.fallo = (time.time(), r.stdout.strip()[-300:] or "No pude prepararlo.")
        except OSError: s.fallo = (time.time(), "No pude prepararlo.")
        finally: s.preparando = False; s.cambio.set()
    def luz(s, si):
        try: open(BAJANDO, "w").close() if si else os.path.exists(BAJANDO) and os.unlink(BAJANDO)
        except OSError: pass
    def bateria(s):
        for b in ("BAT0", "BAT1"):
            p = "/sys/class/power_supply/" + b
            if linea(p + "/status") == "Discharging" and int(linea(p + "/capacity") or 100) < 25: return True
        return False
    # ----- lo que pide el dueño en la pantalla -----
    def pedido(s, p):
        a = p.get("accion"); x = next((x for x in s.discos if x["id"] == p.get("disco")), None); n = p.get("brazo"); act = s.act
        if n in BRAZOS and BRAZOS[n][2]:                                           # este brazo antes que los demás
            s.primero = n; s.avisos = {k: v for k, v in s.avisos.items() if k[0] != n}
            if act and act["brazo"] != n and s.items and not all(s.listo(it) for m, _, it in s.items if m == n): act["frenar"] = True
        if a == "pausar": s.pausa = True
        elif a == "seguir": s.pausa = False; s.avisos.clear()
        elif a in ("cargar", "windows") and x and x["estado"] in ("libre", "brazo"):
            if x.get("windows") and a != "windows": raise Mal("Para usar el disco con Windows hace falta tu sí en la pantalla.")
            if act and act["disco"] != x["id"]: act["frenar"] = True
            if x["estado"] == "libre":
                if x["id"] in s.media and not (s.devolver(x) and (not os.path.ismount(f"{BASE}/{x['id']}") or desmontar(f"{BASE}/{x['id']}"))): raise Mal("El pendrive está en uso. Cerrá lo que tengas abierto de ahí y probá de nuevo.")
                s.abrir(x, True); d = f"{BASE}/{x['id']}/OCTOPUS"; os.makedirs(d, exist_ok=True); escribir(d + "/brazo.json", dict(octopus=1, desde=datetime.date.today().isoformat()))
            s.elegir(x); s.pausa = False; s.avisos.clear(); s.avisar(True); s.mirar()
        elif a in ("preparar", "preparar-terminar") and not s.preparando and x and x.get("preparar") == (2 if a[8:] else 1): s.preparando = True; threading.Thread(target=s.preparar, args=(bool(a[8:]),), daemon=True).start(); s.mirar()
        elif a == "vaciar" and x and not s.vaciando and x["id"] != "octodata" and not x.get("windows"):
            v = PD.por_que_no(PD.padre(x["id"]), s.raiz(), s.propias())
            if v: raise Mal(v)
            s.vaciando = dict(d=PD.padre(x["id"]), nombre=x["nombre"], paso="Empiezo"); s.hecho = (0, "", ""); s.fallo = (0, ""); threading.Thread(target=s.vaciar, args=(x, str(p.get("id"))), daemon=True).start(); s.mirar()
        elif a == "entendido": s.perdido = None
        elif a == "no": s.avisar(False)
        elif a == "avisar": s.avisar(True)
        elif a == "cerebro" and re.fullmatch(r"auto|[a-z][a-z-]{1,20}", str(p.get("id"))): subprocess.run(["/octopus/bin/octo-cerebro", "usar", p["id"]], capture_output=True, env={k: v for k, v in os.environ.items() if not k.startswith("PYTHON")})
        elif a == "sacar" and x and x["id"] != "octodata":
            os.makedirs(NO, exist_ok=True); open(f"{NO}/{x['id']}", "w").close(); s.sacados.add(x["id"]); s.mirar(); s.cambio.set(); d = f"{BASE}/{x['id']}"
            for _ in range(40):
                if x.get("windows"):
                    if cerrar_windows(x["id"]): g = lugar_guardado(); escribir(datos() + "/brazos-lugar.json", {**g, "windows": [w for w in g.get("windows", []) if w != x["serie"]]} if g.get("serie") != x["serie"] else dict(windows=[w for w in g.get("windows", []) if w != x["serie"]])); solo_lectura(x["dev"], 1); s.sacados.discard(x["id"]); os.unlink(f"{NO}/{x['id']}"); s.vistos.pop(x["serie"], None); s.mirar(); break
                elif s.devolver(x) and (not os.path.ismount(d) or desmontar(d)): break
                time.sleep(.5)
            else: s.sacados.discard(x["id"]); os.unlink(f"{NO}/{x['id']}"); raise Mal("El pendrive todavía está en uso. Probá de nuevo en un rato.")
        s.cambio.set()
    def callado(s): return ("/data/octopus" if os.path.isdir("/data/octopus") else RUN) + "/brazos-callado"
    def avisar(s, si):
        f = s.callado()
        try: os.path.exists(f) and os.unlink(f) if si else open(f, "w").close()
        except OSError: pass
    # ----- lo que ve la pantalla -----
    def estado(s):
        with s.tr: ds = [dict(x) for x in s.discos]
        falta = [(n, it) for n, _, it in sorted(s.items, key=lambda t: (orden(t[0], t[2]), t[1])) if not s.listo(it)]
        for x in ds: x.update(s.entra(x, falta) if x["estado"] in ("libre", "brazo") else {}, elegido=bool(x.get("serie")) and x.get("serie") == lugar_guardado().get("serie"))
        eleg = lugar_guardado(); a, bs = dict(s.act or {}), []; falta_mb = 0; ram = ram_mb(); sin_lugar = 0; hay = bool(s.donde_va()); esencial = True
        us = linea(RUN + "/brazos-usados").split(); usando = [int(x) for x in us if x.isdigit()] if us and time.time() - os.path.getmtime(RUN + "/brazos-usados") < 30 else []
        for n, (nom, para, its) in BRAZOS.items():
            b = dict(n=n, nombre=nom, para=para, total_mb=0, hecho_mb=0, partes=[], aviso="", usando=n in usando)
            for i, it in enumerate(its):
                m = peso(it); q = dict(nombre=it["nombre"], mb=m, pct=0)
                if (n, i, it) not in s.items: b["partes"].append(dict(q, estado="no_va", nota="Es para una máquina con más memoria" if it.get("id") in ("grande", "mediano") else "En esta máquina no hace falta")); continue
                act = a.get("brazo") == n and a.get("item") == i; e, h = "falta", 0
                if s.listo(it): e, h = "listo", m
                elif act: e = a["que"]; h = m if e in ("comprobando", "ordenando") else min(m, int(m * a["van"] / a["tot"])) if a.get("tot") else 0
                elif (n, i) in s.avisos and time.time() < s.avisos[(n, i)][0]: e = "error"; b["aviso"] = s.avisos[(n, i)][1]
                elif hay and not s.lugar(it): e = "sin_lugar"; sin_lugar += m
                if e != "listo" and orden(n, it) < 50 and it["tipo"] != "copia": esencial = False
                if act and a.get("detalle"): q["detalle"] = a["detalle"]
                b["partes"].append(dict(q, estado=e, pct=int(100 * h / m) if m else 0)); b["total_mb"] += m; b["hecho_mb"] += h
            es = [p["estado"] for p in b["partes"] if p["estado"] != "no_va"]; corre = any(e in ("bajando", "comprobando", "buscando", "ordenando") for e in es)
            b["estado"] = "pronto" if not its else "listo" if es and all(e == "listo" for e in es) else "bajando" if corre else "error" if "error" in es else "vacio" if not b["hecho_mb"] else "parcial"
            b["pct"] = min(99, int(100 * b["hecho_mb"] / b["total_mb"])) if b["estado"] != "listo" and b["total_mb"] else 100 if b["estado"] == "listo" else 0
            falta_mb += sum(p["mb"] * (100 - p["pct"]) // 100 for p in b["partes"] if p["estado"] not in ("listo", "no_va", "sin_lugar")); bs.append(b)
        libres = [x for x in ds if x["estado"] == "libre"]; van = [b for b in bs if b["estado"] != "pronto"]; listos = [b for b in van if b["estado"] == "listo"]; faltan = [b for b in van if b["estado"] != "listo"]
        resta = int(falta_mb * 1048576 / s.vel) if s.vel > 20000 else 0; bate = s.bateria(); prox = min(faltan, key=lambda b: min([orden(b["n"], it) for m, _, it in s.items if m == b["n"] and it["tipo"] != "copia" and not s.listo(it)] or [99])) if faltan else None
        hora = lambda t: f"{t // 3600} h {t % 3600 // 60} min" if t >= 3600 else f"{max(1, t // 60)} min"; cab = f"Tengo {len(listos)} de {len(van)} brazos cargados"
        if time.time() - s.fallo[0] < 25: q = ("error", "No pude hacer eso", s.fallo[1])
        elif (v := s.vaciando): q = ("preparando", f"Estoy vaciando «{v['nombre']}»", v["paso"] + ". No lo saques.")
        elif time.time() - s.hecho[0] < 25: q = ("hecho", s.hecho[1], s.hecho[2])
        elif s.preparando: q = ("preparando", "Estoy preparando el pendrive", "Puede tardar un par de minutos. No lo saques.")
        elif s.perdido: q = ("saco", f"Se desconectó «{s.perdido['nombre']}»", "Volvé a enchufarlo y sigo desde donde quedó; no se pierde lo que ya bajó. Mientras tanto no tengo lo que guardaba ahí. La próxima, tocá «Sacar» antes.")
        elif not faltan: q = ("listo", "Tengo toda la energía", "Ya puedo trabajar sin internet.")
        elif eleg.get("serie") and not s.elegido(): q = ("saco", f"No encuentro «{eleg.get('nombre', 'el lugar que elegiste')}»", "Es el lugar que elegiste para los brazos. Enchufalo y sigo desde donde quedó, o elegí otro.")
        elif not hay and any(x["estado"] == "libre" for x in ds): q = ("cargar", "¿Dónde guardo mis brazos?", "Elegí el lugar. Bajo primero lo esencial y sigo solo con lo que entre. No borro nada de lo que tengas ahí.")
        elif not hay: q = ("enchufar", f"Me falta energía en {prox['nombre']}", "Enchufá un pendrive y elegilo. Con uno de 8 GB va lo esencial; con uno de 64 GB, todo.")
        elif s.pausa: q = ("pausa", "Está en pausa", "Tocá Seguir y continúo desde donde quedó.")
        elif falta_mb and bate: q = ("enchufar", "Enchufame al cargador", "Queda poca batería. Frené la descarga para que no se corte en el medio.")
        elif falta_mb and s.red is False: q = ("red", "Conectame a internet", "Hace falta solo para bajar. Después funciono sin internet.")
        elif falta_mb: q = ("dejar", "Estoy cargando energía", s.ahora(a) + ("Faltan unos " + hora(resta) + ". " if resta else "") + "Podés usar la computadora mientras tanto. Si se corta, sigo solo.")
        else: q = ("lugar", f"Se llenó «{eleg.get('nombre', 'el lugar de los brazos')}»", f"Lo que falta ocupa {gb(sin_lugar)}. Lo que ya bajó funciona igual. Para seguir, elegí otro lugar o enchufá un pendrive.")
        aviso = q[1] if (q[0] == "lugar" or q[0] == "saco" and s.perdido) and not os.path.exists(s.callado()) else ""      # lo muestra la barra del escritorio
        if linea(AVISO) != aviso:
            try:
                with open(AVISO, "w", encoding="utf-8") as f: f.write(aviso)
            except OSError: pass
        f = RUN + "/brazos-falta"; punto = not esencial and not (hay and falta_mb) and not os.path.exists(s.callado())
        try: open(f, "w").close() if punto else os.path.exists(f) and os.unlink(f)
        except OSError: pass
        ids = list(dict.fromkeys(l.split("\t")[0] for l in linea(CEREBROS).splitlines() if l and l[0] != "#")); fijo = linea("/data/octopus/cerebro-elegido.txt") or linea(RUN + "/cerebro-elegido.txt")
        u = dict(l.split("=", 1) for l in linea(RUN + "/ia-local.txt").splitlines() if "=" in l); m = re.search(r"MemAvailable:\s*(\d+)", linea("/proc/meminfo")); vr = int(u.get("vram_mb") or 0); cs = []
        for i in ids:
            k = cerebro(i); cs.append(dict(id=i, mb=sum(a["mb"] for a in k), ram_mb=k[0]["ram"], para=para_que(i), entra=ram >= k[0]["ram"] or i == "grande" and vr >= 5500, esta=all(donde(a["archivo"]) for a in k), en_uso=u.get("modelo") == k[0]["archivo"], fijo=fijo == k[0]["archivo"]))
        return dict(paso=dict(tipo=q[0], titulo=q[1], texto=q[2], disco=libres[0]["id"] if libres else ""), cabeza=cab, proximo=prox["n"] if prox else 0, pausa=s.pausa, falta_mb=falta_mb, brazos=bs, cerebros=cs, pendrives=[{k: x.get(k) for k in ("id", "nombre", "mb", "libre_mb", "estado", "aviso", "windows", "preparar", "elegido", "todo_mb", "entra_mb", "esencial", "contenido", "huella", "no_vacia", "ruta")} for x in ds], guarda=os.path.isdir("/data/octopus"),
                    memoria=dict(total_mb=ram, libre_mb=int(m[1]) // 1024 if m else 0, cerebro=u.get("modelo", ""), estado=u.get("estado", "")))
    def ahora(s, a):
        """Qué está bajando en este momento, con lo que lleva: así se nota aunque el porcentaje todavía no se mueva."""
        if not a.get("brazo"): return ""
        it = BRAZOS[a["brazo"]][2][a["item"]]; q = {"comprobando": "Compruebo", "ordenando": "Ordeno"}.get(a["que"], "Ahora bajo"); mb = lambda b: gb(int(b) >> 20)
        return f"{q}: {it['nombre']} (" + (a["detalle"] if a.get("detalle") else f"{mb(a['van'])} de {mb(a['tot'])}" + (f", a {s.vel / 1e6:.1f} MB por segundo".replace(".", ",") if s.vel > 20000 else "") if a.get("van") else "empezando") + "). "
    def servicio(s):
        os.makedirs(BASE, 0o755, exist_ok=True); os.makedirs(PEDIDOS, 0o700, exist_ok=True); threading.Thread(target=s.obrero, daemon=True).start(); t = 0.0
        while True:
            for f in sorted(os.listdir(PEDIDOS)):
                p = leer(f"{PEDIDOS}/{f}"); os.unlink(f"{PEDIDOS}/{f}")
                if isinstance(p, dict) and not f.endswith(".n"):
                    try: s.pedido(p)
                    except (OSError, Mal) as e: s.fallo = (time.time(), str(e) if isinstance(e, Mal) else "No pude escribir en el pendrive.")
                t = 0
            if time.time() - t > 3: t = time.time(); s.mirar()
            escribir(ESTADO, s.estado()); time.sleep(1)

# ---------- hablando ----------
def frase_lugar(x):
    a = f"{x['nombre']}: {gb(x['libre_mb'] or 0)} libres"
    if x["estado"] == "no": return f"{x['nombre']}: {x['aviso']}"
    t = "lo que falta entra entero" if x["entra_mb"] == x["todo_mb"] else f"entran {gb(x['entra_mb'])} de {gb(x['todo_mb'])}" + (", lo esencial incluido" if x["esencial"] else "") if x["entra_mb"] else "no entra nada más"
    return a + (", " + t if x["todo_mb"] else "") + (". Es el que uso ahora" if x["elegido"] else "")
def hablar(t):
    """La frase ya viene sin acentos y en minúscula. Sin cerebro: palabras fijas, y todo termina en una pregunta al dueño."""
    open(MIRA, "w").close(); e = None
    for _ in range(12):                                                         # el servicio tarda unos segundos en mirar el disco con Windows
        time.sleep(1 if not os.environ.get("OCTO_BRAZOS_PRUEBA") else .1); e = leer(ESTADO)
        if e and time.time() - os.path.getmtime(ESTADO) < 10 and _ > 4: break
    if not e: return "DECIR\tTodavía estoy mirando los lugares: probá de nuevo en medio minuto."
    l = e["pendrives"]; win, pen, dis = re.search(r"windows", t), re.search(r"pendrive|pen drive|\busb\b", t), re.search(r"\bdisco\b", t); falta = max([x.get("todo_mb") or 0 for x in l] + [0]); lista = "\n".join("· " + frase_lugar(x) for x in l)
    if not falta and not any(x["estado"] in ("libre", "brazo") for x in l): falta = e["falta_mb"]
    if not (win or pen or dis) or re.search(r"\bdonde\b|que lugar|cuanto (lugar|espacio|ocupa|pesa)", t): return "DECIR\t" + (f"Lo que me falta bajar ocupa {gb(falta)}. " if falta else "Ya tengo todo bajado. ") + (f"Lugares:\n{lista}\nDecime, por ejemplo, «guardá los brazos en el pendrive»." if l else "No veo ningún lugar para guardarlos: enchufá un pendrive.")
    c = [x for x in l if (x.get("windows") if win else not x.get("windows") and x["nombre"] == "El disco de esta PC" if dis and not pen else not x.get("windows") and x["nombre"] != "El disco de esta PC")]
    if dis and not win and not pen and not c: c = [x for x in l if x.get("windows")]
    if not c: return "DECIR\tNo veo ese lugar." + (f" Los que hay:\n{lista}" if l else " Enchufá un pendrive y probá de nuevo.")
    si = [x for x in c if x["estado"] in ("libre", "brazo")]
    if len(si) > 1 and pen: si = [x for x in si if x["nombre"].lower() in t] or [x for x in si if x["id"] != "octodata"] or si
    if not si: return "DECIR\tAhí no puedo:\n" + "\n".join("· " + frase_lugar(x) for x in c) + ("\nEn la pantalla Brazos hay un botón para prepararlo." if any(x.get("preparar") for x in c) else "")
    if len(si) > 1: return "DECIR\tHay más de uno y no quiero equivocarme:\n" + "\n".join("· " + frase_lugar(x) for x in si) + "\nAbrí Brazos y tocá «Usar este» en el que quieras."
    x = si[0]
    if x["elegido"]: return "DECIR\tYa los guardo ahí. " + frase_lugar(x) + "."
    return f"PREGUNTA\t{x['id']}\tGuardo los brazos en «{x['nombre']}». {frase_lugar(x).split(": ", 1)[1].capitalize()}." + (" Creo una sola carpeta, OCTOPUS, y no toco nada más de Windows." if x.get("windows") else " No borro nada de lo que tengas ahí.") + " ¿Lo hago?"
def pendrive(t):
    """«sacá el pendrive», «abrí el pendrive», «formateá este pendrive», «¿qué pendrives hay?». La frase viene sin acentos y en minúscula."""
    open(MIRA, "w").close(); e = leer(ESTADO)
    if not e: return "DECIR\tTodavía estoy mirando los pendrives: probá de nuevo en medio minuto."
    l = [x for x in e["pendrives"] if x["id"] != "octodata" and not x.get("windows")]; c = [x for x in l if x["nombre"].lower() in t] or l; lista = "\n".join(f"· {x['nombre']}, {gb(x['mb'])}" + (f". {x['contenido']}" if x.get("contenido") else "") + (". Ya lo podés sacar" if x["estado"] == "sacar" else "") for x in l)
    if not l: return "DECIR\tNo veo ningún pendrive, aparte del que usa OCTOPUS. Enchufalo y esperá unos segundos."
    if re.search(r"formate|vacia|borr|limpi", t): return "BRAZOS\tVaciar un pendrive borra todo lo que tiene, y eso lo decidís vos: te abro Brazos y ahí, en el pendrive, tocás «Vaciarlo». Antes de borrar te muestro cuál es y qué tiene.\n" + lista
    if re.search(r"\b(abri|abrir|abrime|mostra|mostrame|ver)\b", t) and len(c) == 1: return f"ABRIR\t{c[0]['ruta']}\tTe abro «{c[0]['nombre']}»." if c[0].get("ruta") else f"DECIR\tNo puedo abrir «{c[0]['nombre']}»: {c[0].get('aviso') or 'no reconozco su formato.'}"
    if re.search(r"\b(saca|sacar|sacame|expulsa|expulsar|desconecta|desmonta|quita|quitar|retira|retirar)", t):
        c = [x for x in c if x["estado"] != "sacar"]
        if not c: return "DECIR\tYa lo podés sacar."
        if len(c) > 1: return "DECIR\tHay más de uno. Decime cuál, con su nombre:\n" + lista
        x = c[0]; os.makedirs(PEDIDOS, 0o700, exist_ok=True); escribir(f"{RUN}/brazos-hablado", dict(accion="sacar", disco=x["id"])); os.replace(f"{RUN}/brazos-hablado", f"{PEDIDOS}/{int(time.time())}-dueno")
        for _ in range(50):
            time.sleep(.5); e = leer(ESTADO) or e
            if e["paso"]["tipo"] == "error": return "DECIR\tNo pude: " + e["paso"]["texto"]
            if any(y["id"] == x["id"] and y["estado"] == "sacar" for y in e["pendrives"]): return f"DECIR\tListo: ya podés sacar «{x['nombre']}»."
        return "DECIR\tTodavía está en uso. Cerrá lo que tengas abierto de ese pendrive y pedímelo de nuevo."
    return "DECIR\tLo que tenés enchufado:\n" + lista
def elegir(i):
    e = leer(ESTADO) or {}; x = next((x for x in e.get("pendrives", []) if x["id"] == i and x["estado"] in ("libre", "brazo")), None)
    if not x: return "Ese lugar ya no está disponible. No hice nada."
    os.makedirs(PEDIDOS, 0o700, exist_ok=True); escribir(f"{RUN}/brazos-hablado", dict(accion="windows" if x.get("windows") else "cargar", disco=i)); os.replace(f"{RUN}/brazos-hablado", f"{PEDIDOS}/{int(time.time())}-dueno")
    for _ in range(40):
        time.sleep(.5); e = leer(ESTADO) or e
        if e["paso"]["tipo"] == "error": return "No pude: " + e["paso"]["texto"]
        if any(y["id"] == i and y.get("elegido") for y in e["pendrives"]): return f"Listo: los brazos van a «{x['nombre']}»" + (" y lo voy a recordar." if e.get("guarda") else ". Lo recuerdo hasta que apagues, porque todavía no estoy guardando.") + (" Ya empecé a bajar: se ve en Brazos." if e["falta_mb"] else "")
    return "Dejé el pedido, pero todavía no terminó. Mirá la pantalla Brazos."

if __name__ == "__main__":
    if sys.argv[1:] == ["servicio"]:
        os.makedirs(RUN, 0o755, exist_ok=True); tr = open(RUN + "/brazos.lock", "w")
        try: fcntl.flock(tr, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError: sys.exit(0)
        Brazos().servicio()
    elif sys.argv[1:2] == ["hablar"] and len(sys.argv) == 3: print(hablar(sys.argv[2]))
    elif sys.argv[1:2] == ["pendrive"] and len(sys.argv) == 3: print(pendrive(sys.argv[2]))
    elif sys.argv[1:2] == ["elegir"] and len(sys.argv) == 3: print(elegir(sys.argv[2]))
    elif sys.argv[1:] == ["estado"]: print(linea(ESTADO) or "{}")
    else: print(__doc__); sys.exit(2)
