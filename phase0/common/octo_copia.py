#!/usr/bin/env python3
"""octo_copia: llevar la IA de OCTOPUS a otro lado (formato octopus.ia/1, el mismo del banco de Windows).
   octo_copia.py exportar RAIZ DESTINO PROGRAMAS VERSION [clave]   deja octopus-ia-FECHA.zip en DESTINO e imprime la ruta
   octo_copia.py ver ZIP                                           comprueba las huellas y dice qué trae
   octo_copia.py importar RAIZ ZIP PROGRAMAS                       comprueba todo, aparta lo que había y recién ahí reemplaza
Lo corre octo-agent (root) con el Python de la jaula. Solo escribe en RAIZ y PROGRAMAS; nada de lo que trae el ZIP se ejecuta.
La clave de Groq y la de la HP no viajan, salvo pedido expreso. Autor: Nicolás Bergese."""
import hashlib, json, os, re, shutil, sys, zipfile
from datetime import datetime

# nombre en la copia (el del banco) -> nombre en OCTOPUS. Lo que no está acá se saltea y se avisa.
NOMBRES = {"notas.txt": "notas.txt", "recuerdos.txt": "memoria.txt", "charla_ia.txt": "charla_ia.txt", "forma_de_hablar.jsonl": "forma_de_hablar.jsonl"}
CARPETAS = ("biblioteca", "Programas", "aprendido")
AJENOS = {"registro.log": "el registro de la otra PC", "config.txt": "la configuración de la otra PC", "red": "los escaneos de la otra red", "cambios": "los puntos de retorno de la otra PC",
          "bibliotecas": "las bibliotecas de Windows (OCTOPUS trae las suyas)", "octopus.txt": "la clave"}
MAX_TOTAL, MAX_ARCHIVOS = 300 << 20, 5000
PARTE = re.compile(r"^(?! )(?!\.)[^\x00-\x1f\x7f/\\:]{1,120}$")
EN_BIBLIO = re.compile(r"^biblioteca/[a-z0-9_]{2,32}/([a-z_]+(\.anterior)?\.(py|json|html|manifest)|partes(\.anterior)?/[a-z][a-z0-9_]{0,30}\.py)$")


def falla(txt):
    print(txt)
    sys.exit(1)


def leer_copia(ruta):
    """Devuelve (manifiesto, {archivo: datos}). Rechaza TODO si algo es raro o no coincide con su huella."""
    try:
        z = zipfile.ZipFile(ruta)
        info = z.infolist()
        man = json.loads(z.read("octopus/ia.manifest.json").decode("utf-8")) if sum(i.file_size for i in info) <= MAX_TOTAL and len(info) <= MAX_ARCHIVOS else None
    except (OSError, zipfile.BadZipFile):
        falla("No puedo abrir ese archivo como ZIP.")
    except (KeyError, ValueError):
        falla("Ese ZIP no es una copia de la IA de OCTOPUS (falta ia.manifest.json).")
    if man is None:
        falla("La copia es demasiado grande. No importo nada.")
    if not isinstance(man, dict) or man.get("formato") != "octopus.ia/1" or not isinstance(man.get("archivos"), dict):
        falla(f"Formato desconocido: {man.get('formato') if isinstance(man, dict) else '?'}")
    datos = {}
    for rel, h in man["archivos"].items():
        base = rel.split("/")[0]
        if not all(PARTE.match(p) for p in rel.split("/")) or base not in {**NOMBRES, **AJENOS}.keys() | set(CARPETAS) or (base == "biblioteca" and "/partes" not in rel and rel.count("/") != 2):
            falla(f"Archivo sospechoso en la copia: {rel[:120]!r}. No importo nada.")
        try:
            b = z.read("octopus/" + rel)
        except KeyError:
            falla(f"A la copia le falta {rel}. No importo nada.")
        if hashlib.sha256(b).hexdigest() != h:
            falla(f"La copia está dañada ({rel} no coincide con su huella). No importo nada.")
        datos[rel] = b
    return man, datos


def resumen(man, datos):
    progs = sorted({r.split("/")[1] for r in datos if r.startswith("biblioteca/") and r.endswith("/programa.py")})
    caps = {}
    for p in progs:
        m = re.search(rb"^capacidades=(\S+)", datos.get(f"biblioteca/{p}/tentaculo.manifest", b""), re.M)
        if m:
            caps[p] = m.group(1).decode("ascii", "replace")
    t = f"Copia de {man.get('origen', '?')} ({man.get('fecha', '?')}): {len(progs)} programas"
    t += (": " + ", ".join(progs[:20])) if progs else ""
    if caps:
        t += "\nOjo, estos programas piden permisos que quedan aprobados si seguís: " + "; ".join(f"{p} ({c})" for p, c in caps.items())
    return t


def ver(ruta):
    man, datos = leer_copia(ruta)
    print(resumen(man, datos))


def exportar(raiz, destino, programas, version, con_clave):
    os.makedirs(destino, exist_ok=True)
    arch = os.path.join(destino, f"octopus-ia-{datetime.now():%Y%m%d-%H%M%S}.zip")
    man = {"formato": "octopus.ia/1", "origen": f"OCTOPUS {version}", "fecha": f"{datetime.now():%Y-%m-%d %H:%M}", "con_clave": con_clave, "archivos": {}}
    lista = [(n, os.path.join(raiz, r)) for n, r in NOMBRES.items()]
    for carpeta, d0 in (("biblioteca", os.path.join(raiz, "biblioteca")), ("Programas", programas), ("aprendido", os.path.join(raiz, "aprendido"))):
        for d, ds, fs in os.walk(d0):
            ds[:] = [x for x in ds if not x.startswith(".")]
            lista += [(carpeta + "/" + os.path.relpath(os.path.join(d, f), d0).replace(os.sep, "/"), os.path.join(d, f)) for f in fs if not f.startswith(".") and not f.endswith(".tmp")]
    total = 0
    with zipfile.ZipFile(arch + ".tmp", "w", zipfile.ZIP_DEFLATED) as z:
        def poner(rel, b):
            man["archivos"][rel] = hashlib.sha256(b).hexdigest()
            z.writestr("octopus/" + rel, b)
        for rel, p in lista:
            if not os.path.isfile(p) or os.path.islink(p) or not all(PARTE.match(x) for x in rel.split("/")):
                continue
            total += os.path.getsize(p)
            if total > MAX_TOTAL - (1 << 20) or len(man["archivos"]) > MAX_ARCHIVOS - 10:
                z.close(); os.unlink(arch + ".tmp"); falla("Hay demasiado para una sola copia (más de 300 MB). Sacá archivos grandes de la carpeta Programas.")
            with open(p, "rb") as f:
                poner(rel, f.read())
        if con_clave:
            cfg = open(os.path.join(raiz, "config.txt"), encoding="utf-8", errors="replace").read() if os.path.exists(os.path.join(raiz, "config.txt")) else ""
            poner("octopus.txt", "".join(l + "\n" for l in cfg.splitlines() if l.startswith(("ia_clave=", "ia_proveedor=", "ia_modelo="))).encode("utf-8"))
        z.writestr("octopus/ia.manifest.json", json.dumps(man, ensure_ascii=False, indent=1))
    os.replace(arch + ".tmp", arch)
    leer_copia(arch)                                        # verificación: se relee entera
    print(arch)
    print(len(man["archivos"]))


def importar(raiz, ruta, programas):
    man, datos = leer_copia(ruta)
    fecha, k = f"{datetime.now():%Y%m%d-%H%M%S}", 1
    while os.path.exists(os.path.join(raiz, "anterior-" + fecha)):
        k += 1
        fecha = fecha.split("_")[0] + f"_{k}"
    viejo = os.path.join(raiz, "anterior-" + fecha)
    nuevo = os.path.join(raiz, "importando-" + fecha)
    os.makedirs(nuevo)
    puestos, ajenos = 0, set()
    try:                                                    # primero todo a una carpeta aparte: si falta lugar, lo de ahora no se tocó
        for rel, b in datos.items():
            base = rel.split("/")[0]
            if base in NOMBRES:
                p = os.path.join(nuevo, NOMBRES[base])
            elif base == "biblioteca" and EN_BIBLIO.match(rel):
                p = os.path.join(nuevo, *rel.split("/"))
            elif base == "Programas" or (base == "aprendido" and re.match(r"^aprendido/(piezas|arreglos|cuentas)\.jsonl$|^aprendido/practica\.json$", rel)):      # los permisos (red-si) no viajan
                p = os.path.join(nuevo, *rel.split("/"))
            else:
                ajenos.add(base)
                continue
            os.makedirs(os.path.dirname(p), exist_ok=True)
            with open(p, "wb") as f:
                f.write(b); f.flush(); os.fsync(f.fileno())
            puestos += 1
    except OSError as e:
        shutil.rmtree(nuevo, ignore_errors=True)
        falla(f"No hay lugar para importar ({e.strerror}). No cambié nada.")
    movidos = []
    try:
        os.makedirs(viejo)
        for n in [x for x in sorted(os.listdir(nuevo)) if x != "Programas"]:
            act = os.path.join(raiz, n)
            if os.path.exists(act):
                os.rename(act, os.path.join(viejo, n))
            movidos.append(n)
            os.rename(os.path.join(nuevo, n), act)
    except OSError as e:                                    # vuelta atrás
        for n in movidos:
            act = os.path.join(raiz, n)
            if os.path.exists(os.path.join(viejo, n)):
                shutil.rmtree(act, ignore_errors=True) if os.path.isdir(act) else os.path.exists(act) and os.unlink(act)
                os.rename(os.path.join(viejo, n), act)
        shutil.rmtree(nuevo, ignore_errors=True)
        falla(f"Falló al reemplazar ({e.strerror}): volví todo a como estaba.")
    src = os.path.join(nuevo, "Programas")                  # los archivos generados se suman sin pisar los de acá
    for d, _, fs in os.walk(src):
        for f in fs:
            dst = os.path.join(programas, os.path.relpath(os.path.join(d, f), src))
            if not os.path.lexists(dst):
                os.makedirs(os.path.dirname(dst), exist_ok=True)
                shutil.copyfile(os.path.join(d, f), dst)
                try:
                    st = os.stat(programas); os.chown(dst, st.st_uid, st.st_gid)
                except OSError:
                    pass
    shutil.rmtree(nuevo, ignore_errors=True)
    print(f"Importé {puestos} archivos de {man.get('origen', '?')} ({man.get('fecha', '?')}). Lo que había quedó en {viejo}.")
    if ajenos:
        print("No traje: " + ", ".join(sorted(AJENOS.get(a, a) for a in ajenos)) + ".")


if __name__ == "__main__":
    a = sys.argv[1:]
    if len(a) >= 5 and a[0] == "exportar":
        exportar(a[1], a[2], a[3], a[4], a[5:] == ["clave"])
    elif len(a) == 2 and a[0] == "ver":
        ver(a[1])
    elif len(a) == 4 and a[0] == "importar":
        importar(a[1], a[2], a[3])
    else:
        falla(__doc__)
