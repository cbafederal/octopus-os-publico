"""octo_biblio: bibliotecas de Python bajadas de PyPI para los programas del dueño. Lo corre octo-agent (root, FUERA de la jaula) con permiso.
Solo baja ruedas ya armadas (.whl) y comprueba su huella: nunca corre código de un paquete al instalarlo (nada de setup.py).
Quedan en DATOS/bibliotecas/ruedas (para usarlas sin internet) y se abren en SITIO, que la jaula ve de solo lectura.
  octo_biblio.py ver DATOS NOMBRE…            qué es cada una, versión, peso y qué más arrastra (JSON)
  octo_biblio.py bajar DATOS SITIO NOMBRE…    baja, comprueba y abre (JSON con los módulos para importar)
  octo_biblio.py abrir DATOS SITIO            rearma SITIO con lo guardado, sin internet (al arrancar)
  octo_biblio.py lista DATOS · quitar DATOS SITIO NOMBRE
Autor: Nicolás Bergese."""
import datetime, glob, hashlib, json, os, re, shutil, ssl, sys, urllib.request, zipfile
from packaging.requirements import Requirement
from packaging.tags import compatible_tags, cpython_tags
from packaging.utils import canonicalize_name, parse_wheel_filename
from packaging.version import Version
PYPI, TOPE, RT = os.environ.get("OCTO_PYPI", "https://pypi.org"), 150 << 20, os.path.join(os.path.dirname(os.__file__), "..", "python3", "dist-packages")
PLAT = [f"manylinux_2_{n}_x86_64" for n in range(28, 4, -1)] + ["manylinux2014_x86_64", "manylinux2010_x86_64", "manylinux1_x86_64", "linux_x86_64"]   # más nuevas suelen pedir SSE4: una PC vieja no
TAGS = list(cpython_tags((3, 12), platforms=PLAT)) + list(compatible_tags((3, 12), "cp312", PLAT)); ORDEN = {t: i for i, t in enumerate(TAGS)}
ENT = {"python_version": "3.12", "python_full_version": "3.12.0", "sys_platform": "linux", "platform_system": "Linux", "os_name": "posix", "platform_machine": "x86_64", "implementation_name": "cpython", "platform_python_implementation": "CPython", "extra": ""}
# Desde la 0.24.2 no viene en la imagen. Solo publica para manylinux_2_31, y la 0.8.5 en adelante pide SSSE3: la 0.8.4 anda en un procesador sin SSE4 (la probó tools/armar-paquetes.sh cuando venía adentro).
FIJAS = {"ifcopenshell": ("0.8.4", "manylinux_2_31_x86_64")}
class Mal(Exception): pass

def traer(url, tope):
    ca = next((c for c in ("/etc/ssl/certs/ca-certificates.crt", "/etc/ssl/cert.pem") if os.path.exists(c)), None)
    try:
        with urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "OCTOPUS-OS (octo_biblio)"}), timeout=60, context=ssl.create_default_context(cafile=ca) if url.startswith("https") else None) as r:
            b = r.read(tope + 1)
    except urllib.error.HTTPError as e:
        raise Mal("no existe en PyPI" if e.code == 404 else f"PyPI respondió {e.code}")
    except OSError as e: raise Mal(f"no pude llegar a PyPI ({getattr(e, 'reason', e)}). ¿Hay internet?")
    if len(b) > tope: raise Mal("es demasiado grande")
    return b

def de_fabrica():
    r = {}
    for d in os.listdir(RT) if os.path.isdir(RT) else []:
        m = re.match(r"(.+)-([^-]+)\.dist-info$", d)
        if m: r[canonicalize_name(m[1])] = m[2]
    return r

def elegir(nombre, spec):                       # la versión más nueva con una rueda que ande acá
    j = json.loads(traer(f"{PYPI}/pypi/{nombre}/json", 60 << 20)); mejor = None
    fija = FIJAS.get(nombre)
    for v, fs in j["releases"].items():
        if fija and v != fija[0]: continue
        try: ver = Version(v)
        except Exception: continue
        if ver.is_prerelease or (spec and ver not in spec): continue
        for f in fs:
            if f.get("yanked") or f["packagetype"] != "bdist_wheel": continue
            try: t = parse_wheel_filename(f["filename"])[3]
            except Exception: continue
            o = min((ORDEN[x] for x in t if x in ORDEN), default=0 if fija and any(x.interpreter in ("py312", "cp312") and x.platform == fija[1] for x in t) else None)
            if o is not None and (mejor is None or (ver, -o) > (mejor[0], -mejor[1])): mejor = (ver, o, f)
    if not mejor: raise Mal(f"«{nombre}» no tiene una versión lista para este sistema")
    prim = min((f["upload_time"] for fs in j["releases"].values() for f in fs), default="")
    return j["info"], mejor[0], mejor[2], prim, len(j["releases"])

def de_brazos():                                # lo que guardó el brazo Python (octo_brazos.py) en un pendrive: anda sin internet
    r = {}
    for c in glob.glob(os.environ.get("OCTO_BRAZOS", "/run/octopus/brazos") + "/*/OCTOPUS/python/catalogo.json"):
        try: j = json.load(open(c, encoding="utf-8"))
        except (OSError, ValueError): continue
        for n, x in j.items():
            p = os.path.join(os.path.dirname(c), "ruedas", os.path.basename(x["archivo"]))
            if os.path.exists(p): r[n] = dict(x, local=p)
    return r

def resolver(nombres, usar_locales=True):
    cerca = de_brazos() if usar_locales else {}
    fab, cola, listo = de_fabrica(), [Requirement(n) for n in nombres], {}
    while cola:
        q = cola.pop(0); n = canonicalize_name(q.name)
        if n in listo: continue
        if n in fab and (not q.specifier or q.specifier.contains(fab[n])): continue
        if len(listo) >= 40: raise Mal("arrastra demasiadas bibliotecas")
        if (x := cerca.get(n)) and (not q.specifier or q.specifier.contains(x["version"])): listo[n] = dict(x, pedida=len(listo) < len(nombres)); pide = x.get("pide", []); cola += pedidos(pide, q); continue
        info, ver, f, prim, cuantas = elegir(n, q.specifier)
        pide = info.get("requires_dist") or []
        if str(ver) != info["version"]: pide = json.loads(traer(f"{PYPI}/pypi/{n}/{ver}/json", 60 << 20))["info"].get("requires_dist") or []
        listo[n] = dict(nombre=info["name"], version=str(ver), para=(info.get("summary") or "")[:160], url=f["url"], sha256=f["digests"]["sha256"], archivo=f["filename"], peso=f["size"], desde=prim[:10], versiones=cuantas, pedida=not (len(listo) >= len(nombres)))
        listo[n]["pide"] = pide; cola += pedidos(pide, q)
    if sum(x["peso"] for x in listo.values()) > TOPE: raise Mal("pesa más de 150 MB con todo lo que arrastra")
    return listo

def pedidos(pide, q): return [r for r in map(Requirement, pide) if r.marker is None or any(r.marker.evaluate(dict(ENT, extra=e)) for e in (q.extras or {""}))]

def modulos(z):
    m = {p.split("/")[0].removesuffix(".py") for p in z.namelist() if p.endswith((".py", ".so")) and ".dist-info/" not in p and ".data/" not in p}
    return sorted(re.sub(r"\.(cpython|abi3).*", "", x) for x in m if re.fullmatch(r"[A-Za-z][A-Za-z0-9_]*", re.sub(r"\.(cpython|abi3).*", "", x)))

def abrir(datos, sitio):
    r = os.path.join(datos, "bibliotecas", "ruedas"); nuevo = sitio + ".nuevo"; shutil.rmtree(nuevo, ignore_errors=True); os.makedirs(nuevo, 0o755); cat = catalogo(datos)
    for n, x in cat.items():
        p = os.path.join(r, x["archivo"])
        if not os.path.exists(p) or hashlib.sha256(open(p, "rb").read()).hexdigest() != x["sha256"]: print(f"{n}: el archivo guardado está dañado, no la uso", file=sys.stderr); continue
        with zipfile.ZipFile(p) as z:
            if sum(i.file_size for i in z.infolist()) > 600 << 20: raise Mal("abierta ocupa demasiado")
            for i in z.infolist():
                d = os.path.normpath(i.filename)
                if d.startswith(("/", "..")) or i.is_dir(): continue
                q = d.split("/"); d = "/".join(q[2:]) if q[0].endswith(".data") and q[1:2] in (["purelib"], ["platlib"]) else None if q[0].endswith(".data") else d
                if not d or d.endswith(".pth"): continue            # un .pth corre código al arrancar Python
                os.makedirs(os.path.dirname(os.path.join(nuevo, d)) or nuevo, exist_ok=True)
                with z.open(i) as a, open(os.path.join(nuevo, d), "wb") as b: shutil.copyfileobj(a, b)
    for a, ds, fs in os.walk(nuevo):
        for x in ds: os.chmod(os.path.join(a, x), 0o755)
        for x in fs: os.chmod(os.path.join(a, x), 0o644)
    shutil.rmtree(sitio, ignore_errors=True); os.rename(nuevo, sitio)

def catalogo(datos):
    try: return json.load(open(os.path.join(datos, "bibliotecas", "bajadas.json"), encoding="utf-8"))
    except (OSError, ValueError): return {}

def guardar(datos, cat):
    p = os.path.join(datos, "bibliotecas", "bajadas.json"); open(p + ".n", "w", encoding="utf-8").write(json.dumps(cat, ensure_ascii=False, indent=1)); os.replace(p + ".n", p)

def main(a):
    que, datos = a[0], a[1]
    if que == "ver": print(json.dumps(list(resolver(a[2:]).values()), ensure_ascii=False))
    elif que == "bajar":
        r = os.path.join(datos, "bibliotecas", "ruedas"); os.makedirs(r, exist_ok=True); antes = catalogo(datos); cat = dict(antes); hoy = datetime.date.today().isoformat(); sal = []
        for n, x in resolver(a[3:]).items():
            de = x.pop("local", ""); b = open(de, "rb").read() if de else traer(x["url"], TOPE)
            if hashlib.sha256(b).hexdigest() != x["sha256"]: raise Mal(f"{x['nombre']}: lo que bajó no coincide con la huella de PyPI, lo tiré")
            open(os.path.join(r, x["archivo"]), "wb").write(b)
            with zipfile.ZipFile(os.path.join(r, x["archivo"])) as z: x["modulos"] = modulos(z)
            x["bajada"] = hoy; cat[n] = x; sal.append(x)
        guardar(datos, cat); abrir(datos, a[2]); print(json.dumps(sal, ensure_ascii=False))
    elif que == "abrir": abrir(datos, a[2])
    elif que == "lista": print(json.dumps(list(catalogo(datos).values()), ensure_ascii=False))
    elif que == "quitar":
        cat = catalogo(datos)
        for n in map(canonicalize_name, a[3:]):
            x = cat.pop(n, None)
            if x and os.path.exists(p := os.path.join(datos, "bibliotecas", "ruedas", x["archivo"])): os.unlink(p)
        guardar(datos, cat); abrir(datos, a[2])
    else: raise Mal("no sé hacer eso")

if __name__ == "__main__":
    try: main(sys.argv[1:])
    except Mal as e: print(e); sys.exit(1)
    except Exception as e: print(f"{type(e).__name__}: {e}"); sys.exit(1)
