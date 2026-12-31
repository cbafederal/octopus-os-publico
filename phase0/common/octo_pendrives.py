"""Pendrives de OCTOPUS: verlos en Archivos, sacarlos y vaciarlos. Lo usa octo_brazos.py (root). Autor: Nicolás Bergese.
Vaciar borra un pendrive entero: lo decide siempre el dueño con el botón de la pantalla Brazos, nunca la IA. Solo aparatos USB que se declaran extraíbles;
nunca el disco interno, un disco externo, el pendrive de arranque ni uno en uso. La «huella» ata el botón a ESE pendrive: si lo cambiaste por otro, no hace nada."""
import grp, hashlib, mmap, os, pwd, re, struct, subprocess, time

SYS = os.environ.get("OCTO_SYS_BLOCK", "/sys/block"); MEDIA = os.environ.get("OCTO_MEDIA", "/media"); MB = 1 << 20
class Mal(Exception): pass
def leer(p):
    try:
        with open(p, encoding="utf-8", errors="replace") as f: return f.read().strip()
    except OSError: return ""
def limpio(): return {k: v for k, v in os.environ.items() if not k.startswith(("PYTHON", "LD_"))}
def corre(*a, **k): return subprocess.run(a, capture_output=True, text=True, env=limpio(), **k)
def tam(d): return int(leer(f"{SYS}/{d}/size") or 0) * 512
def nombre(d): return " ".join((leer(f"{SYS}/{d}/device/vendor") + " " + leer(f"{SYS}/{d}/device/model")).split())[:40] or "Pendrive"
def padre(x):
    """sdb1 -> sdb"""
    return re.sub(r"(?<=[a-z])\d+$", "", x)
def particiones(d): return sorted(x for x in (os.listdir(f"{SYS}/{d}") if os.path.isdir(f"{SYS}/{d}") else []) if x.startswith(d) and os.path.isdir(f"{SYS}/{d}/{x}"))
def serie_usb(d):
    p = os.path.realpath(f"{SYS}/{d}/device")
    while len(p) > 8:
        if os.path.exists(p + "/idVendor"): return ":".join(leer(p + "/" + k) for k in ("idVendor", "idProduct", "serial")) + "@" + os.path.basename(p)
        p = os.path.dirname(p)
    return ""
def huella(d):
    """Qué pendrive es, en 16 letras: marca, número de serie USB, puerto, tamaño y cómo empieza."""
    try:
        with open("/dev/" + d, "rb") as f: b = f.read(4096)
    except OSError: return ""
    return hashlib.sha256("|".join((d, nombre(d), serie_usb(d), str(tam(d)))).encode() + b).hexdigest()[:16]
def montajes(d):
    """[(dispositivo, carpeta)] de ese pendrive, en el orden en que hay que cerrarlos."""
    ps = {"/dev/" + x for x in particiones(d) + [d]}; r = []
    for l in leer("/proc/mounts").splitlines():
        k = l.split()
        if k[0] in ps: r.append((k[0], k[1].replace("\\040", " ")))
    return r[::-1]
def por_que_no(d, arranque, propias):
    """Por qué ese aparato no se puede vaciar, o nada. Ante la duda, no. propias: carpetas de OCTOPUS que se pueden cerrar."""
    b = f"{SYS}/{d}"
    if not re.fullmatch(r"sd[a-z]{1,2}", d) or not os.path.exists(b): return "Ese pendrive ya no está."
    if "/usb" not in os.path.realpath(b): return "Es un disco de adentro de la computadora: nunca lo vacío."
    if not arranque: return "No estoy seguro de cuál es el pendrive con el que arrancaste, así que no vacío ninguno."
    if d == arranque: return "Es el pendrive con el que arrancó OCTOPUS."
    if leer(b + "/removable") != "1": return "Es un disco externo, no un pendrive. No lo vacío: puede tener tus copias."
    if leer(b + "/ro") == "1": return "Está protegido contra escritura."
    if tam(d) < 200 * MB: return "Es muy chico o no contesta."
    if any(os.listdir(p) for x in particiones(d) + [""] if os.path.isdir(p := f"{b}/{x}/holders")): return "Otro programa lo está usando."
    if any(leer("/proc/swaps").count("/dev/" + x + " ") for x in particiones(d) + [d]): return "El sistema lo está usando."
    if any(not m.startswith(tuple(propias)) for _, m in montajes(d)): return "El sistema lo está usando."
    return ""

# ---------- vaciar ----------
def lugares(n, t=MB):
    """Dónde se prueba: parejo hasta el final, y pares separados por potencias de dos. Los pendrives falsos dan la vuelta en una potencia de dos (escriben encima de lo primero) o pierden lo que está más allá de lo que tienen."""
    s = {t, n - 2 * t} | {n * i // 16 for i in range(1, 16)}; k = 64 * MB
    while k < n - 2 * t: s |= {k, k + t}; k *= 2
    return sorted({x // t * t for x in s if t <= x <= n - t})
def probar(escribir, leer_en, n, avance=lambda a, b: None, t=MB):
    """Escribe un bloque distinto en cada lugar y después los lee todos: ¿está cada uno como se escribió?"""
    sal = os.urandom(16); ls = lugares(n, t); bloque = lambda p: hashlib.sha256(sal + struct.pack("<Q", p)).digest() * (t // 32)
    try:
        for i, p in enumerate(ls): escribir(p, bloque(p)); avance(i + 1, 2 * len(ls))
        for i, p in enumerate(ls):
            if leer_en(p, t) != bloque(p): return False
            avance(len(ls) + i + 1, 2 * len(ls))
    except OSError: return False
    return True
def directo(fd):
    """Escribe y lee sin pasar por la memoria de la PC: si no, contestaría la memoria y no el pendrive."""
    m = mmap.mmap(-1, MB)
    def esc(p, b): m[:] = b; assert os.pwritev(fd, [m], p) == MB
    def lee(p, t): m[:] = b"\0" * MB; os.preadv(fd, [m], p); return m[:]
    return esc, lee
def vaciar(d, h, arranque, propias, cerrar, paso=lambda t: None):
    """Borra TODO el pendrive y lo deja con una sola partición. Primero comprueba que guarde lo que dice. Devuelve el nombre de la partición nueva."""
    v = por_que_no(d, arranque, propias)
    if v: raise Mal(v)
    if not h or huella(d) != h: raise Mal("Ese pendrive cambió desde que lo elegiste. No borré nada: mirá la pantalla y elegí de nuevo.")
    paso("Lo cierro para trabajar")
    if not cerrar(): raise Mal("El pendrive está en uso. Cerrá lo que tengas abierto de ahí y probá de nuevo. No borré nada.")
    n = tam(d); dev = "/dev/" + d
    try: fd = os.open(dev, os.O_RDWR | os.O_EXCL | os.O_DIRECT | os.O_SYNC)      # O_EXCL: si algo lo tiene montado, el kernel no deja
    except OSError as e: raise Mal("Está protegido contra escritura. No borré nada." if e.errno == 30 else "El pendrive está en uso. No borré nada.")
    try:
        esc, lee = directo(fd); paso("Compruebo que guarde lo que dice")
        if not probar(esc, lee, n, lambda a, b: paso(f"Compruebo que guarde lo que dice: {100 * a // b} %")):
            raise Mal(f"Este pendrive no sirve: dice {n / 1e9:.0f} GB, pero pierde parte de lo que se le guarda. Está roto o es falso (dice más de lo que tiene). Lo que tenía ya no está; no guardes nada importante ahí.")
        z = b"\0" * MB
        for p in (0, MB, n - 2 * MB, n - MB): esc(p // MB * MB, z)                # tablas viejas, la del comienzo y la copia del final
        r = n % MB
        if r: os.set_blocking(fd, True); m = mmap.mmap(-1, 4096); [os.pwritev(fd, [m], p) for p in range(n - r, n - 4095, 4096)]
        os.fsync(fd)
    finally: os.close(fd)
    paso("Lo formateo"); grande = n > 32 * 10**9 and any(os.path.exists(p + "/mkfs.exfat") for p in ("/usr/sbin", "/sbin", "/usr/bin"))      # hasta 32 GB, FAT32: lo lee cualquier aparato. Más grande, exFAT: acepta archivos de más de 4 GB
    r = corre("sfdisk", "-q", "--wipe", "always", dev, input=f"label: dos\nstart=2048, type={'7' if grande else 'c'}\n")
    if r.returncode: raise Mal("No pude armar la partición: " + (r.stderr.strip().splitlines() or ["sfdisk no dijo por qué"])[-1][:120])
    p1 = d + "1"
    for _ in range(40):
        if os.path.exists("/dev/" + p1) and os.path.isdir(f"{SYS}/{d}/{p1}"): break
        time.sleep(.25)
    else: raise Mal("Armé la partición pero el sistema no la ve. Sacá el pendrive, enchufalo de nuevo y probá otra vez.")
    r = corre("mkfs.exfat", "-L", "PENDRIVE", "/dev/" + p1) if grande else corre("mkfs.vfat", "-F", "32", "-n", "PENDRIVE", "/dev/" + p1)
    if r.returncode: raise Mal("No lo pude formatear: " + (r.stderr.strip().splitlines() or ["sin detalle"])[-1][:120])
    paso("Reviso que haya quedado bien"); os.sync(); r = corre("fsck.exfat", "-n", "/dev/" + p1) if grande else corre("fsck.vfat", "-n", "/dev/" + p1)
    if r.returncode: raise Mal("Quedó formateado, pero la revisión encontró un problema. No confíes en este pendrive.")
    return p1

# ---------- verlo en Archivos ----------
def dueno():
    try: return pwd.getpwnam("persona").pw_uid, grp.getgrnam("persona").gr_gid
    except KeyError: return 0, 0
def carpeta(x, usadas=()):
    n = re.sub(r"[^\w .-]", "", x["nombre"]).strip(" .") or "Pendrive"; n = n if n not in usadas else f"{n} ({x['id']})"; return f"{MEDIA}/{n}"
def esta(m): return any(l.split()[1].replace("\\040", " ") == m for l in leer("/proc/mounts").splitlines())
OP = "nosuid,nodev,noexec,noatime"
def prestar(dev, tipo, base, m):
    """Un pendrive común queda abierto para el dueño: se ve en Archivos y puede guardar. Lo que se copia baja al pendrive enseguida, no al rato."""
    u, g = dueno(); o = f"{OP},uid={u},gid={g},fmask=0133,dmask=0022," + {"vfat": "utf8,shortname=mixed,flush", "exfat": "iocharset=utf8"}[tipo]
    os.makedirs(base, 0o755, exist_ok=True); os.makedirs(m, 0o755, exist_ok=True)
    if corre("mount", "-t", tipo, "-o", o, dev, base).returncode: return False
    return not corre("mount", "--bind", base, m).returncode
def mostrar(base, m):
    """Un brazo se ve en Archivos, pero solo para mirar: ahí escribe OCTOPUS."""
    os.makedirs(m, 0o755, exist_ok=True)
    return not corre("mount", "--bind", base, m).returncode and not corre("mount", "-o", f"remount,bind,ro,{OP}", m).returncode
def mostrar_ntfs(dev, m):
    u, g = dueno(); os.makedirs(m, 0o755, exist_ok=True); corre("modprobe", "-q", "ntfs3")
    return not corre("mount", "-t", "ntfs3", "-o", f"{OP},ro,uid={u},gid={g},iocharset=utf8", dev, m).returncode
def quitar(m, fuerza=False):
    """fuerza: ya lo sacaron de golpe."""
    if esta(m) and corre("umount", *(["-l"] if fuerza else []), m).returncode: return False
    try: os.rmdir(m)
    except OSError: pass
    return True
def contenido(m, otro=""):
    """Lo que tiene, para que el dueño lo reconozca antes de borrarlo."""
    if otro: return otro
    try: l = sorted(n for n in os.listdir(m) if not n.startswith((".", "$")) and n not in ("System Volume Information", "FOUND.000"))
    except OSError: return ""
    return "Está vacío" if not l else "Tiene: " + ", ".join(l[:6]) + (f" y {len(l) - 6} más" if len(l) > 6 else "")
