#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
octo-banco: banco de pruebas de la IA de OCTOPUS para Windows (y Linux), sin máquina virtual.

Usa EL MISMO cerebro que octo-agent: lee los prompts, el esquema del programa y el catálogo de acciones
directamente de agent/octo-agent.c y common/acciones.c cada vez que arranca (no hay copia que se desfase).
Mismo ciclo: orden -> plan JSON -> broker (libre / pide permiso / prohibido) -> acción -> verificación -> reintentos.
Todo queda encerrado en la carpeta OCTOPUS (misma estructura que /data/octopus, para pasarlo después a OCTODATA).
En Windows las acciones linux_* y escanear_red son REALES (octo_win.py: lista cerrada, punto de retorno, verificación y vuelta atrás);
en Linux (pruebas) se simulan, salvo OCTO_WIN=1.

IA: llama-server local (127.0.0.1:8080) o Groq (clave en OCTOPUS/octopus.txt). Solo biblioteca estándar.
Autor: Nicolás Bergese. Proyecto OCTOPUS OS.
"""
import ast, hashlib, importlib.machinery, json, os, platform, re, shutil, site, socket, subprocess, sys, tempfile, time, urllib.parse, urllib.request
from datetime import datetime

VERSION = "0.23.0"            # la serie de OCTOPUS PC; el último número puede ir adelante
OYENTE = None                     # pantalla web: recibe (tipo, datos)
_print = print


def emitir(tipo, **d):
    if OYENTE:
        OYENTE(tipo, d)


def print(*a, sep=" ", end="\n", **k):
    _print(*a, sep=sep, end=end, **k)
    emitir("texto", texto=sep.join(str(x) for x in a))
AQUI = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, AQUI)
sys.path.append(os.path.join(AQUI, "..", "common"))        # en el repo; en el ZIP están todos juntos
sys.path.append(os.path.join(AQUI, "..", "aprende"))
import octo_saber  # noqa: E402
import octo_aprende  # noqa: E402
import octo_win  # noqa: E402
ES_WIN = os.name == "nt"
MAX_PASOS, MAX_INTENTOS, INTENTOS_PY = 12, 40, 5      # el trabajo sigue hasta terminar; corta antes si tres vueltas no traen nada nuevo

# ---------------------------------------------------------------- carpetas
RAIZ = os.path.abspath(os.environ.get("OCTO_BANCO_DIR") or os.path.join(AQUI, "OCTOPUS"))
BIBLIO = os.path.join(RAIZ, "biblioteca")
PROGRAMAS = os.path.join(RAIZ, "Programas")
TRABAJO = os.path.join(RAIZ, ".trabajo")
LIB = os.path.join(RAIZ, ".lib")
BIBLIOS = os.path.join(RAIZ, "bibliotecas")             # depósito offline: ruedas/ + catalogo.json → sitio/


def _dentro(p, raiz=RAIZ):
    p, raiz = os.path.normcase(os.path.realpath(p)), os.path.normcase(os.path.realpath(raiz))
    return p == raiz or p.startswith(raiz + os.sep)


def ruta(*partes):
    p = os.path.join(RAIZ, *partes)
    if not _dentro(p):
        raise ValueError("ruta fuera de la jaula OCTOPUS")
    return p


def leer(p, defecto=""):
    try:
        with open(p, encoding="utf-8") as f:
            return f.read()
    except OSError:
        return defecto


def escribir(p, s):
    if not _dentro(p):
        raise ValueError("ruta fuera de la jaula OCTOPUS")
    os.makedirs(os.path.dirname(p), exist_ok=True)
    tmp = p + ".tmp"
    with open(tmp, "w", encoding="utf-8", newline="\n") as f:
        f.write(s)
    os.replace(tmp, p)


def registrar(origen, evento, detalle=""):
    linea = f"{datetime.now():%Y-%m-%d %H:%M:%S}\t{origen}.{evento}\t{str(detalle)[:300].replace(chr(10), ' ')}\n"
    os.makedirs(RAIZ, exist_ok=True)
    with open(ruta("registro.log"), "a", encoding="utf-8") as f:
        f.write(linea)


def auditar(evento, detalle=""):
    registrar("agente", evento, detalle)


def sha(s):
    return hashlib.sha256(s.encode("utf-8")).hexdigest()


# ---------------------------------------------------------------- lectura de las fuentes C (una sola verdad)
def _fuente(nombre_rel):
    for base in (os.path.join(AQUI, ".."), os.path.join(AQUI, "fuente")):
        p = os.path.normpath(os.path.join(base, nombre_rel))
        if os.path.exists(p):
            return leer(p)
        p2 = os.path.join(base, os.path.basename(nombre_rel))
        if os.path.exists(p2):
            return leer(p2)
    sys.exit(f"No encuentro {nombre_rel}: el banco necesita las fuentes de OCTOPUS (carpeta 'fuente' o el repo).")


_LIT = re.compile(r'"((?:[^"\\\n]|\\.)*)"')
_ESC = {"n": "\n", "t": "\t", '"': '"', "\\": "\\", "'": "'", "r": "\r", "0": "\0"}


def _desc(s):
    return re.sub(r"\\(.)", lambda m: _ESC.get(m.group(1), m.group(1)), s)


def literales(src, desde):
    """Junta los literales C consecutivos ("a" "b" ...) que empiezan en el primer " desde la posición dada."""
    i = src.index('"', desde)
    partes = []
    while True:
        m = _LIT.match(src, i)
        if not m:
            break
        partes.append(_desc(m.group(1)))
        j = m.end()
        while True:                                   # saltear espacios y comentarios entre literales
            k = j
            while k < len(src) and src[k] in " \t\r\n":
                k += 1
            if src.startswith("/*", k):
                j = src.index("*/", k) + 2
                continue
            if src.startswith("//", k):
                j = src.index("\n", k)
                continue
            break
        if k < len(src) and src[k] == '"':
            i = k
        else:
            break
    return "".join(partes)


def _formato_c(fmt, *args):
    """Aplica un formato printf con solo %s y %%."""
    it = iter(args)
    return re.sub(r"%(%|s)", lambda m: "%" if m.group(1) == "%" else str(next(it)), fmt)


class Cerebro:
    """Prompts, esquema y catálogo leídos de octo-agent.c y acciones.c."""

    def __init__(self):
        ag, ac = _fuente("agent/octo-agent.c"), _fuente("common/acciones.c")
        f = ag.index("static cJSON *planificar(")
        self.fmt_plan = literales(ag, ag.index("snprintf(sis, sizeof sis,", f))
        f = ag.index("static cJSON *verificar(")
        self.sis_verif = literales(ag, ag.index("const char *sis =", f))
        self.sis_prog = literales(ag, ag.index("static const char *SIS_PROG ="))
        self.sis_rev = literales(ag, ag.index("static const char *SIS_REV ="))
        # código largo en partes: también viven en octo-agent.c
        self.sis_plano, self.sis_parte, self.sis_lectura, self.sis_arreglo = (
            literales(ag, ag.index(f"static const char *{n} =")) for n in ("SIS_PLANO", "SIS_PARTE", "SIS_LECTURA", "SIS_ARREGLO"))
        self.sis_interfaz = literales(ag, ag.index("static const char *SIS_INTERFAZ ="))
        i = ag.index("static const char *CODIGO_VETADO[] = {")
        v = [_desc(x) for x in _LIT.findall(ag[i:ag.index("NULL };", i)])]
        self.vetado = list(zip(v[::2], v[1::2]))
        self.esq_prog = json.loads(literales(ag, ag.index("cJSON_Parse(", ag.index("static cJSON *esquema_programa("))))
        f = ag.index("static char *catalogo_texto(")
        self.linea_crear = literales(ag, ag.index('"- crear_programa:', f))
        self.titulo_biblio = literales(ag, ag.index('"Tentáculos de la biblioteca', f))
        self.catalogo = []
        ini = ac.index("CATALOGO[] = {")
        fin = ac.index("};", ini)
        for linea in ac[ini:fin].splitlines():
            linea = linea.strip()
            if not linea.startswith('{"'):
                continue
            strs = [_desc(s) for s in _LIT.findall(linea)]
            resto = _LIT.sub("S", linea)
            nums = re.findall(r"\b(LIBRE|CONFIRMAR|PROHIBIDO)\b\s*,\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)", resto)[0]
            cola = re.search(r'S\s*,\s*(\d+)\s*\}', resto)
            self.catalogo.append({"nombre": strs[0], "riesgo": nums[0], "usa_dato": int(nums[1]), "solo_lectura": int(nums[2]),
                                  "sale_afuera": int(nums[3]), "titulo": strs[1], "desc": strs[2],
                                  "usa_codigo": int(cola.group(1)) if cola else 0})
        if len(self.catalogo) < 10 or "%s" not in self.fmt_plan:
            sys.exit("No pude leer el cerebro de octo-agent.c (¿cambió el formato?).")

    def accion(self, nombre):
        return next((a for a in self.catalogo if a["nombre"] == nombre), None)

    def planificables(self):
        return [a for a in self.catalogo if a["riesgo"] != "PROHIBIDO" and not a["usa_codigo"] and a["nombre"] != "leer_web"]      # leer_web: por ahora solo en OCTOPUS

    def catalogo_texto(self):
        b = "".join(f"- {a['nombre']}: {a['desc']}{' [pide permiso]' if a['riesgo'] == 'CONFIRMAR' else ''}\n" for a in self.planificables())
        b += self.linea_crear + self.titulo_biblio
        progs = biblioteca_listar()
        if not progs:
            return b + "  (ninguno todavía)\n"
        for nom, desc, _ in progs:
            ids = [c.get("id") for c in (ventana_guardada(nom) or {}).get("campos", []) if c.get("id")]
            b += f"  · {nom}: {desc}" + (f" (entrada: {'; '.join(ids)}, separados con ;)" if ids else "") + "\n"
        return b

    def esquema_plan(self):
        nombres = [a["nombre"] for a in self.planificables()] + ["crear_programa"]
        return {"type": "object", "properties": {
            "entendi": {"type": "string", "maxLength": 200},
            "pasos": {"type": "array", "maxItems": MAX_PASOS, "items": {"type": "object", "properties": {
                "accion": {"enum": nombres}, "dato": {"type": "string", "maxLength": 300}}, "required": ["accion", "dato"]}}},
            "required": ["entendi", "pasos"]}


ESQ_VERIF = {"type": "object", "properties": {"cumplido": {"type": "boolean"}, "respuesta": {"type": "string", "maxLength": 700}},
             "required": ["cumplido", "respuesta"]}


def codigo_vetado(cod):
    """Igual que codigo_vetado() de octo-agent.c (la lista sale de ahí): motivo, o '' si se puede correr."""
    for pat, motivo in BRAIN.vetado:
        p = cod.find(pat)
        while p >= 0:
            a = cod[p - 1] if p else " "
            ini = cod.rfind("\n", 0, p) + 1
            if not (pat[0].isalpha() and (a.isalnum() or a in "_.")) and "#" not in cod[ini:p]:
                return motivo
            p = cod.find(pat, p + 1)
    return ""


# ---------------------------------------------------------------- código largo (en partes): los prompts se leen de octo-agent.c
def es_largo(pedido):
    t = (pedido or "").lower()
    return len(t) > 450 or bool(re.search(r"\b(en partes|varios archivos|m[oó]dulos|programa largo|largo y completo|sistema (de|para)|gesti[oó]n de)\b", t))


ESQ_PARTE = {"type": "object", "properties": {"codigo": {"type": "string"}}, "required": ["codigo"]}
ESQ_ARREGLO = {"type": "object", "properties": {"archivo": {"type": "string"}, "codigo": {"type": "string"}}, "required": ["archivo", "codigo"]}
ESQ_LECTURA = {"type": "object", "properties": {"cumplido": {"type": "boolean"}, "respuesta": {"type": "string", "maxLength": 700},
                                                "archivo": {"type": "string"}}, "required": ["cumplido", "respuesta", "archivo"]}


def esq_plano():
    """Igual que el esquema del programa de octo-agent.c (ventana y pruebas salen de ahí), con 'archivos' en vez de 'codigo'."""
    p = {k: v for k, v in BRAIN.esq_prog["properties"].items() if k != "codigo"}
    p["archivos"] = {"type": "array", "minItems": 2, "maxItems": 6, "items": {"type": "object", "properties": {
        "nombre": {"type": "string"}, "que_hace": {"type": "string"}}, "required": ["nombre", "que_hace"]}}
    return {"type": "object", "properties": p, "required": [k for k in BRAIN.esq_prog["required"] if k != "codigo"] + ["archivos"]}


# ---------------------------------------------------------------- configuración e IA
def config():
    c = {"ia_proveedor": "groq", "ia_modelo": "openai/gpt-oss-20b", "llama_url": "http://127.0.0.1:8080", "cerebro": "auto"}
    for linea in leer(ruta("octopus.txt")).splitlines() + leer(ruta("config.txt")).splitlines():
        linea = linea.strip().lstrip("\ufeff")
        if not linea or linea.startswith("#"):
            continue
        if "=" in linea:
            k, v = linea.split("=", 1)
            c[k.strip()] = v.strip().strip('"\'')
        elif linea.startswith("gsk_"):
            c["ia_clave"] = linea.split()[0]
    return c


def guardar_config(k, v):
    lineas = [l for l in leer(ruta("config.txt")).splitlines() if not l.startswith(k + "=")]
    escribir(ruta("config.txt"), "\n".join(lineas + [f"{k}={v}"]) + "\n")


class IA:
    def __init__(self):
        self.cfg = config()
        self.tipo = 0                       # 0 ninguna, 1 local, 2 externa, 3 la HP por la red
        self.espera = -1

    def _local_lista(self, url=None):
        try:
            with urllib.request.urlopen((url or self.cfg["llama_url"]).rstrip("/") + "/health", timeout=2) as r:
                return r.status == 200
        except Exception:
            return False

    def _nube_lista(self, modo):
        return modo in ("auto", "groq", "hp") and bool(self.cfg.get("ia_clave")) and self.cfg.get("ia_activa") != "no"

    def elegir(self):
        self.cfg = config()
        modo = self.cfg.get("cerebro", "auto")
        hp = modo in ("auto", "hp") and bool(self.cfg.get("hp_url")) and self._local_lista(self.cfg["hp_url"])
        local = not hp and modo in ("auto", "local") and self._local_lista()
        self.tipo = 3 if hp else 1 if local else 2 if self._nube_lista(modo) else 0     # con «cerebro hp», Groq queda de respaldo
        return self.tipo

    def nombre(self):
        return {1: "IA local", 2: "IA externa", 3: "IA de la HP"}.get(self.tipo, "sin IA")

    def _post(self, url, cuerpo, cab):
        req = urllib.request.Request(url, data=json.dumps(cuerpo).encode("utf-8"), headers={"Content-Type": "application/json", **cab})
        try:
            with urllib.request.urlopen(req, timeout=600) as r:
                return r.status, r.read().decode("utf-8", "replace")
        except urllib.error.HTTPError as e:
            return e.code, e.read().decode("utf-8", "replace")
        except Exception as e:
            return 0, str(e)

    def _post_stream(self, url, cuerpo, cab):
        """Como _post, pero va mostrando en la pantalla lo que la IA escribe."""
        cuerpo = dict(cuerpo, stream=True)
        req = urllib.request.Request(url, data=json.dumps(cuerpo).encode("utf-8"), headers={"Content-Type": "application/json", **cab})
        try:
            r = urllib.request.urlopen(req, timeout=600)
        except urllib.error.HTTPError as e:
            return e.code, e.read().decode("utf-8", "replace")
        except Exception as e:
            return 0, str(e)
        txt, ult = "", 0.0
        with r:
            for linea in r:
                linea = linea.decode("utf-8", "replace").strip()
                if not linea.startswith("data:") or linea == "data: [DONE]":
                    continue
                try:
                    txt += json.loads(linea[5:])["choices"][0]["delta"].get("content") or ""
                except (ValueError, KeyError, IndexError, TypeError):
                    continue
                if time.time() - ult > 0.12:
                    emitir("escribiendo", texto=txt)
                    ult = time.time()
        emitir("escribiendo", texto=txt, fin=True)
        return 200, json.dumps({"choices": [{"message": {"content": txt}}]})

    def preguntar(self, sis, usr, esquema, max_tokens, nube_max):
        msgs = [{"role": "system", "content": sis}, {"role": "user", "content": usr}]
        if self.tipo in (1, 3):              # igual que octo-agent con llama-server: esquema forzado (la HP es un llama-server con clave)
            cuerpo = {"messages": msgs, "temperature": 0.2, "max_tokens": max_tokens,
                      "response_format": {"type": "json_object", "schema": esquema}}
            base, cab = (self.cfg["hp_url"], {"Authorization": "Bearer " + self.cfg.get("hp_clave", "")}) if self.tipo == 3 else (self.cfg["llama_url"], {})
            cod, r = (self._post_stream if OYENTE else self._post)(base.rstrip("/") + "/v1/chat/completions", cuerpo, cab)
        else:                                # igual que octo-cloud: esquema en el prompt y modo JSON
            msgs[0]["content"] = sis + "\nRespondé SOLO con un objeto JSON válido (sin texto alrededor) que cumpla este esquema JSON:\n" + json.dumps(esquema, ensure_ascii=False, separators=(",", ":"))
            prov = self.cfg.get("ia_proveedor", "groq")
            url = {"openrouter": "https://openrouter.ai/api/v1/chat/completions"}.get(prov, "https://api.groq.com/openai/v1/chat/completions")
            modelo = self.cfg.get("ia_modelo") if prov == "groq" else self.cfg.get("ia_modelo_" + prov, "openrouter/free")
            cuerpo = {"model": modelo, "messages": msgs, "max_tokens": int(nube_max), "temperature": 0.2,
                      "response_format": {"type": "json_object"}}
            if "gpt-oss" in modelo:
                cuerpo["reasoning_effort"] = "low"
            cod, r = (self._post_stream if OYENTE else self._post)(self.cfg.get("ia_url", url), cuerpo, {"Authorization": "Bearer " + self.cfg.get("ia_clave", ""),
                                                                      "User-Agent": "OCTOPUS-OS-banco/" + VERSION})
        if cod != 200 and self.tipo == 3:
            auditar("hp_error", f"{cod} {r[:200]}")
            if cod == 401:
                print("La HP no aceptó la clave: escribí  hp clave CLAVE  con la que muestra servidor-ia en la HP.")
            if self._nube_lista(self.cfg.get("cerebro", "auto")):
                self.tipo = 2                    # Groq de respaldo, solo para esta vez (la próxima orden vuelve a probar la HP)
                return self.preguntar(sis, usr, esquema, max_tokens, nube_max)
        if cod != 200:
            auditar("nube_error" if self.tipo == 2 else "ia_error", f"{cod} {r[:200]}")
            self.espera = self._espera_pedida(f"{cod} {r}") if self.tipo == 2 else 0
            return None
        try:
            txt = json.loads(r)["choices"][0]["message"]["content"]
            a, z = txt.find("{"), txt.rfind("}")
            return json.loads(txt[a:z + 1])
        except Exception:
            self.espera = 0
            return None

    @staticmethod
    def _espera_pedida(r):
        if "429" not in r:
            return 0
        m = re.search(r"try again in ((?:[\d.]+(?:ms|h|m|s))+)", r)
        if not m:
            return 30
        t = 0.0
        for v, u in re.findall(r"([\d.]+)(ms|h|m|s)", m.group(1)):
            t += float(v) * {"ms": 0.001, "h": 3600, "m": 60, "s": 1}[u]
        return int(t) + 2

    def paciente(self, sis, usr, esquema, max_tokens, nube_max="1200"):
        total = 0
        for k in range(4):
            self.espera = -1
            j = self.preguntar(sis, usr, esquema, max_tokens, nube_max)
            if j is not None or self.tipo != 2 or k == 3:
                return j
            esp = self.espera if self.espera > 0 else 3
            total += esp
            if (self.espera <= 0 and k) or esp > 75 or total > 120:
                return None
            auditar("nube_espera", "reintento")
            time.sleep(float(os.environ.get("OCTO_AGENT_ESPERA", esp)))
        return None

    def motivo(self):
        if self.tipo != 2:
            return " ¿Está corriendo llama-server?" if self.tipo == 1 else ""
        if self.espera > 75:
            return f" Llegaste al límite gratis de la IA: probá en unos {self.espera // 60 + 1} minutos."
        if self.espera > 0:
            return " La IA gratis está saturada por el límite por minuto: probá en un rato."
        return " ¿Hay internet? ¿La clave de la IA sigue andando?"


def buscar_hp(puerto=8080):
    """Busca en la red privada propia (/24) el servidor-ia de la HP: un llama-server que se presenta como «octopus-hp»."""
    import concurrent.futures as cf
    cfg = config(); cab = {"Authorization": "Bearer " + cfg.get("hp_clave", "")}

    def probar(h, p=puerto):
        try:
            with socket.create_connection((h, p), timeout=0.4):
                pass
            req = urllib.request.Request(f"http://{h}:{p}/v1/models", headers=cab)
            with urllib.request.urlopen(req, timeout=3) as r:
                return "octopus-hp" in r.read().decode("utf-8", "replace")
        except urllib.error.HTTPError as e:
            return e.code == 401
        except Exception:
            return False
    hallado = None
    if cfg.get("hp_url"):                                  # primero donde estaba la última vez
        u = urllib.parse.urlparse(cfg["hp_url"])
        if u.hostname and probar(u.hostname, u.port or puerto):
            hallado = cfg["hp_url"]
    if not hallado:
        try:
            s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            s.connect(("192.168.255.255", 9)); ip = s.getsockname()[0]; s.close()
        except OSError:
            return "No encuentro la red de esta PC."
        if not re.match(r"^(10|192\.168|172\.(1[6-9]|2\d|3[01]))\.", ip):
            return f"Esta PC está en {ip}, que no es una red privada: no busco."
        pref = ip.rsplit(".", 1)[0] + "."
        hosts = [pref + str(i) for i in range(1, 255) if pref + str(i) != ip]
        with cf.ThreadPoolExecutor(64) as ex:
            h = next((h for h, ok in zip(hosts, ex.map(probar, hosts)) if ok), None)
        if not h:
            auditar("buscar_hp", "no encontrada")
            return f"No encontré la HP en {pref}0/24. ¿Está prendida con servidor-ia.cmd abierto y en la misma red?"
        hallado = f"http://{h}:{puerto}"
    guardar_config("hp_url", hallado)
    auditar("buscar_hp", hallado)
    falta = "" if cfg.get("hp_clave") else "  Falta la clave: escribí  hp clave CLAVE  (la muestra servidor-ia en la HP)."
    return f"Encontré la HP en {hallado}.{falta}"


# ---------------------------------------------------------------- capacidades declaradas y depósito de bibliotecas offline
CAPACIDADES = {"red_local": "mirar tu red local (solo equipos de tu red privada, nada de internet)",
               "archivo": "leer un archivo que elijas vos cada vez que lo usás (solo lectura)"}
_CAP_RED = re.compile(r"^\s*(?:import|from)\s+(socket|requests|urllib\.request|http\.client|impacket|dns|paramiko)\b", re.M)


def capacidades_de(cod, archivos=None):
    """Lo que el programa necesita, sacado de su código: el dueño lo ve y lo aprueba una vez al guardarlo."""
    todo = (cod or "") + "".join((archivos or {}).values())
    return [c for c, si in (("red_local", _CAP_RED.search(todo)), ("archivo", re.search(r"\barchivo\s*\(", todo))) if si]


def red_propia():
    """La red privada de esta PC como /24 (ej. 192.168.1.0/24), o '' si no es privada."""
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect(("192.168.255.255", 9)); ip = s.getsockname()[0]; s.close()
    except OSError:
        return ""
    return ip.rsplit(".", 1)[0] + ".0/24" if re.match(r"^(10|192\.168|172\.(1[6-9]|2\d|3[01]))\.", ip) else ""


# grupo: (para qué sirve, paquetes de PyPI). Se bajan UNA vez con internet y después se instalan y usan sin internet.
GRUPOS = {
    "documentos": ("leer y crear PDF, Word, Excel, PowerPoint, DXF e IFC (Revit exportado)",
                   ["pypdf", "pdfminer.six", "openpyxl", "python-docx", "python-pptx", "ezdxf", "ifcopenshell", "Pillow", "lxml",
                    "beautifulsoup4", "python-dateutil"]),
    "datos": ("cuentas grandes y gráficos (imágenes PNG)", ["numpy", "matplotlib"]),
    "seguridad": ("auditar TU red al estilo Kali: DNS, SMB/Windows, SSH, cifrado, capturas pcap (pide «red local» o «archivo»)",
                  ["impacket", "dnspython", "paramiko", "cryptography", "requests", "netaddr", "dpkt"]),
    "interfaz": ("programas con interfaz: ventana HTML propia (viene con OCTOPUS) y tkinter (viene con Python)", []),
}
_IMPORTA = {"pypdf": "pypdf", "pdfminer.six": "pdfminer", "openpyxl": "openpyxl", "python-docx": "docx", "python-pptx": "pptx", "ezdxf": "ezdxf",
            "ifcopenshell": "ifcopenshell", "Pillow": "PIL", "lxml": "lxml", "numpy": "numpy", "matplotlib": "matplotlib", "impacket": "impacket",
            "dnspython": "dns", "paramiko": "paramiko", "cryptography": "cryptography", "requests": "requests", "netaddr": "netaddr", "dpkt": "dpkt",
            "beautifulsoup4": "bs4", "python-dateutil": "dateutil"}
_NO_PUDE = {}          # módulo → cuándo falló: no insiste con internet caído


def _catalogo():
    try:
        return json.loads(leer(os.path.join(BIBLIOS, "catalogo.json")) or "{}")
    except ValueError:
        return {}


def bibliotecas_instaladas():
    sitio = os.path.join(BIBLIOS, "sitio")
    hay = {os.path.splitext(n)[0].lower() if n.endswith(".py") else n.lower() for n in os.listdir(sitio)} if os.path.isdir(sitio) else set()
    return [(pq, imp) for pq, imp in _IMPORTA.items() if imp.lower() in hay] + \
           [(pq, pq) for pq in _catalogo().get("extra", []) if pq.lower() in hay]


def _pip(*args):
    p = subprocess.run([sys.executable, "-m", "pip", "--disable-pip-version-check", *args], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       timeout=3600, creationflags=0x08000000 if ES_WIN else 0)
    return p.returncode, p.stdout.decode("utf-8", "replace")[-3000:]


def _faltan(codigo, archivos=None):
    """Módulos conocidos que el programa importa y este equipo no tiene: [(paquete, módulo)]."""
    pide = set()
    for c in [codigo] + list((archivos or {}).values()):
        try:
            for n in ast.walk(ast.parse(c)):
                if isinstance(n, ast.Import):
                    pide |= {a.name.split(".")[0] for a in n.names}
                elif isinstance(n, ast.ImportFrom) and n.module and not n.level:
                    pide.add(n.module.split(".")[0])
        except (SyntaxError, ValueError):
            pass
    mio = site.getusersitepackages()          # la jaula no lo ve
    donde = [p for p in sys.path if p and p not in (AQUI, mio)] + [os.path.join(BIBLIOS, "sitio")]
    importlib.invalidate_caches()
    return [(pq, m) for pq, m in _IMPORTA.items() if m in pide and importlib.machinery.PathFinder.find_spec(m, donde) is None]


def _guardar_ruedas(cat, nuevas, grupo=""):
    """Suma al depósito las ruedas recién bajadas. Las que ya estaban (mismo paquete) no se tocan: así nunca hay dos versiones."""
    ruedas = os.path.join(BIBLIOS, "ruedas")
    os.makedirs(ruedas, exist_ok=True)
    hay = {f.split("-")[0].lower() for f in cat.get("ruedas", {})}
    for f in sorted(os.listdir(nuevas)):
        if f.endswith(".whl") and f.split("-")[0].lower() not in hay:
            shutil.copy2(os.path.join(nuevas, f), os.path.join(ruedas, f))
            cat.setdefault("ruedas", {})[f] = hashlib.sha256(open(os.path.join(ruedas, f), "rb").read()).hexdigest()
    cat.setdefault("formato", "octopus.bibliotecas/1")
    if grupo:
        cat["grupos"] = sorted(set(cat.get("grupos", [])) | {grupo})
    escribir(os.path.join(BIBLIOS, "catalogo.json"), json.dumps(cat, ensure_ascii=False, indent=1))


def conseguir(codigo, archivos=None):
    """Si al programa le falta una biblioteca de la lista conocida, la baja y la instala sola en la carpeta de OCTOPUS (no toca el sistema).
    Devuelve '' o qué no se pudo conseguir. Nada que no esté en _IMPORTA se baja: una IA puede inventar nombres."""
    pend = _faltan(codigo, archivos)
    for pq, m in pend:
        if time.time() - _NO_PUDE.get(m, -1e9) < 300:
            continue
        emitir("fase", texto=f"Me falta una pieza ({pq}). La consigo y sigo…")
        tmp = tempfile.mkdtemp()
        try:
            rc, out = _pip("download", "--only-binary=:all:", "--timeout", "15", "--retries", "1", "-d", tmp, pq)
            if not rc:
                _guardar_ruedas(_catalogo(), tmp)
                out = bibliotecas("bibliotecas instalar")
                rc = 0 if out.startswith("Instaladas") else 1
        except (OSError, subprocess.SubprocessError) as e:
            rc, out = 1, str(e)
        finally:
            shutil.rmtree(tmp, ignore_errors=True)
        auditar("biblioteca_sola", f"{pq} rc={rc}" + (" " + out[-300:] if rc else ""))
        if rc:
            _NO_PUDE[m] = time.time()
    return ", ".join(m for _, m in _faltan(codigo, archivos)) if pend else ""


def bibliotecas(orden):
    """bibliotecas · bibliotecas bajar GRUPO|todo (una vez, con internet) · bibliotecas instalar (sin internet)."""
    partes = orden.split()
    ruedas = os.path.join(BIBLIOS, "ruedas")
    cat = _catalogo()
    if len(partes) == 1:
        inst = {pq for pq, _ in bibliotecas_instaladas()}
        r = ["Depósito de bibliotecas (se bajan una vez y después andan sin internet):"]
        for g, (para, pqs) in GRUPOS.items():
            r.append(f"  {g}: {para}" + (f"\n     {' · '.join(('✓ ' if pq in inst else '○ ') + pq for pq in pqs)}" if pqs else ""))
        r.append(f"Ruedas guardadas: {len(cat.get('ruedas', {}))} · «bibliotecas bajar documentos» (o seguridad, datos, todo) · «bibliotecas instalar» sin internet.")
        return "\n".join(r)
    if partes[1] == "bajar":
        g = partes[2] if len(partes) > 2 else "todo"
        pqs = sorted({pq for k, (_, l) in GRUPOS.items() if g in (k, "todo") for pq in l})
        if not pqs:
            return "Grupos: " + ", ".join(k for k, v in GRUPOS.items() if v[1]) + " o todo."
        tmp, no = tempfile.mkdtemp(), []
        try:
            rc, out = _pip("download", "--only-binary=:all:", "-d", tmp, *pqs)
            if rc:                                   # alguna no tiene versión para este equipo: de a una, y que las demás entren igual
                for pq in pqs:
                    if _pip("download", "--only-binary=:all:", "--timeout", "15", "--retries", "1", "-d", tmp, pq)[0]:
                        no.append(pq)
            auditar("bibliotecas_bajar", f"{g} rc={rc} no={','.join(no)}")
            if len(no) == len(pqs):
                return "No pude bajar nada (¿hay internet?):\n" + out
            _guardar_ruedas(cat, tmp, g)
        finally:
            shutil.rmtree(tmp, ignore_errors=True)
        return "Bajadas y guardadas con su huella." + (f" Sin versión para este equipo: {', '.join(no)}." if no else "") + "\n" + bibliotecas("bibliotecas instalar")
    if partes[1] == "instalar":
        man = cat.get("ruedas", {})
        if not man:
            return "No hay ruedas guardadas: «bibliotecas bajar GRUPO» (una vez, con internet) o traé la carpeta OCTOPUS\\bibliotecas de otra PC."
        malas = [f for f, h in man.items() if not os.path.exists(os.path.join(ruedas, f)) or
                 hashlib.sha256(open(os.path.join(ruedas, f), "rb").read()).hexdigest() != h]
        if malas:
            auditar("bibliotecas_dañadas", ", ".join(malas))
            return "No instalo: estas ruedas faltan o cambiaron desde que se bajaron: " + ", ".join(malas)
        sitio = os.path.join(BIBLIOS, "sitio")
        shutil.rmtree(sitio + ".nuevo", ignore_errors=True)
        rc, out = _pip("install", "--no-index", "--no-deps", "--target", sitio + ".nuevo", *[os.path.join(ruedas, f) for f in sorted(man)])
        auditar("bibliotecas_instalar", f"rc={rc} {len(man)} ruedas")
        if rc:
            shutil.rmtree(sitio + ".nuevo", ignore_errors=True)
            return "No se pudieron instalar:\n" + out
        shutil.rmtree(sitio, ignore_errors=True)
        os.replace(sitio + ".nuevo", sitio)
        inst = bibliotecas_instaladas()
        return f"Instaladas sin internet ({len(man)} ruedas). Los programas ya pueden usar: " + (", ".join(i for _, i in inst) or "—")
    return "Usá: bibliotecas · bibliotecas bajar GRUPO|todo · bibliotecas instalar"


def sis_prog():
    """El prompt del programador de octo-agent.c + lo que este equipo tiene de más (bibliotecas del depósito y capacidades)."""
    inst = bibliotecas_instaladas()
    extra = "\nEn este equipo además:"
    if inst:
        extra += "\n- Bibliotecas instaladas (también valen): " + ", ".join(sorted({i for _, i in inst})) + "."
    extra += ("\n- Si el programa necesita mirar la red local del dueño (equipos, puertos, DNS, carpetas compartidas), podés usar socket"
              + (", requests, impacket, dns o paramiko" if inst else "") + " SOLO hacia direcciones de su red privada: OCTOPUS corta el resto y el dueño lo aprueba al guardar."
              "\n- Si tiene que leer un archivo del dueño (PDF, Word, Excel, DXF, IFC, captura pcap…): from octo_ar import archivo; ruta = archivo(). "
              "Si devuelve None, imprimí «Elegí el archivo al usar el programa» y terminá. Nunca escribas sobre ese archivo: lo nuevo va a la carpeta actual.")
    return BRAIN.sis_prog + extra


# ventana HTML propia: el prompt (SIS_INTERFAZ) se lee de octo-agent.c, como los demás
ESQ_INTERFAZ = {"type": "object", "properties": {"html": {"type": "string"}, "explicacion": {"type": "string", "maxLength": 300}}, "required": ["html", "explicacion"]}
_INTERFAZ_NO = [(r"<script[^>]+\bsrc\s*=", "carga scripts de afuera"), (r"\b(src|href|action)\s*=\s*[\"']?\s*(https?:)?//", "usa direcciones de internet"),
                (r"url\(\s*[\"']?\s*(https?:)?//", "usa imágenes o fuentes de internet"), (r"@import", "importa estilos de afuera"),
                (r"\b(fetch|XMLHttpRequest|WebSocket|EventSource|sendBeacon|importScripts)\b|\bimport\s*\(", "intenta usar la red"),
                (r"<(iframe|object|embed|base|link)\b", "trae otra página o archivos de afuera")]


def interfaz_problema(pag, con_campos=True):
    """Qué tiene de malo la página (o '' si se puede guardar). La CSP y el sandbox igual cortan todo lo de afuera."""
    if not re.search(r"<html|<body|<div", pag, re.I):
        return "no es una página HTML"
    if len(pag) > 120000:
        return "es demasiado grande (más de 120 KB)"
    for pat, motivo in _INTERFAZ_NO:
        if re.search(pat, pag, re.I):
            return motivo
    if con_campos and "octopus.usar" not in pag:
        return "no llama al programa con octopus.usar([...])"
    return ""


PUENTE_INTERFAZ = ('<script>window.octopus={usar:function(d){return new Promise(function(ok){var id=Math.random().toString(36).slice(2);'
                   'function f(e){if(e.source===parent&&e.data&&e.data.id===id){removeEventListener("message",f);ok({ok:!!e.data.ok,salida:String(e.data.salida||"")})}}'
                   'addEventListener("message",f);parent.postMessage({octopus:"usar",id:id,datos:(d||[]).map(String)},"*")})}};</script>')
CSP_INTERFAZ = ("default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; img-src data:; font-src data:; media-src data:; "
                "form-action 'none'; base-uri 'none'; frame-ancestors 'self'; sandbox allow-scripts")


# ---------------------------------------------------------------- jaula de Python (Windows: Job Object + auditoría)
RUNNER = r'''
import os, sys
_N = lambda p: os.path.normcase(os.path.realpath(p))
_TRAB = _N(os.getcwd())
_LEER = [_N(p) for p in sys.argv[1].split(os.pathsep) if p]
_COD = sys.argv[2]
sys.argv = ["programa.py"] + sys.argv[3:]
def _en(p, raices):
    try: p = _N(os.fsdecode(os.fspath(p))) if not isinstance(p, int) else ""
    except Exception: return False
    return any(p == r or p.startswith(r + os.sep) for r in raices)
_NO = ("socket.", "subprocess.", "os.system", "os.exec", "os.spawn", "os.posix_spawn", "os.startfile", "os.kill",
       "os.fork", "ctypes.", "winreg.", "webbrowser.", "_winapi.", "os.chdir", "urllib.Request", "http.client.", "ftplib.",
       "smtplib.", "imaplib.", "poplib.", "telnetlib.", "nntplib.", "os.putenv", "os.unsetenv")
_CAPS = set(os.environ.get("OCTO_CAPS", "").split(","))
_RED = None
if "red_local" in _CAPS:
    import ipaddress as _ipa
    _NO = tuple(x for x in _NO if x not in ("socket.", "urllib.Request", "http.client."))
    try: _RED = _ipa.ip_network(os.environ.get("OCTO_RED", ""))
    except ValueError: _RED = None
def _en_red(addr):
    try: return _RED is not None and _ipa.ip_address(addr[0]) in _RED
    except Exception: return False
_PRUEBA = os.environ.get("OCTO_PRUEBA") == "1"
def _es_ip(h):
    try: _ipa.ip_address(str(h)); return True
    except Exception: return False
def _guardia(ev, args):
    if _PRUEBA and "red_local" in _CAPS and (ev in ("socket.getaddrinfo", "socket.gethostbyname", "socket.gethostbyname_ex", "socket.gethostbyaddr") and args and not _es_ip(args[0])
                                             or ev in ("socket.connect", "socket.sendto") and len(args) > 1 and isinstance(args[1], tuple) and len(args[1]) > 1 and args[1][1] == 53):
        raise PermissionError("[jaula] probando: solo direcciones IP de tu red, sin buscar nombres (DNS)")
    if ev in ("socket.connect", "socket.sendto") and "red_local" in _CAPS and not _en_red(args[1] if len(args) > 1 else None):
        raise PermissionError("[jaula] solo puede hablar con equipos de tu red: " + str(args[1] if len(args) > 1 else ""))
    if ev.startswith(_NO) or (ev == "import" and args and str(args[0]).split(".")[0] in ("ctypes", "_ctypes", "_winapi", "winreg", "msvcrt", "_overlapped")):
        raise (ImportError if ev == "import" else PermissionError)("[jaula] no permitido: " + ev)
    if ev == "open" and args and args[0] is not None and not isinstance(args[0], int):
        modo = str(args[1] or "r") if len(args) > 1 else "r"
        escribe = any(c in modo for c in "wax+") or (len(args) > 2 and isinstance(args[2], int) and args[2] & (os.O_WRONLY | os.O_RDWR | os.O_CREAT | os.O_TRUNC))
        if not (_en(args[0], [_TRAB]) or (not escribe and _en(args[0], _LEER))):
            raise PermissionError("[jaula] fuera de la carpeta de trabajo: " + str(args[0]))
    if ev in ("os.remove", "os.rename", "os.rmdir", "os.mkdir", "os.chmod", "shutil.rmtree", "shutil.move", "os.link", "os.symlink", "os.truncate", "os.utime"):
        for a in args[:2]:
            if isinstance(a, (str, bytes, os.PathLike)) and not _en(a, [_TRAB]):
                raise PermissionError("[jaula] fuera de la carpeta de trabajo: " + ev)
    if ev in ("os.listdir", "os.scandir") and args and args[0] not in (None, ".") and not _en(args[0], [_TRAB] + _LEER):
        raise PermissionError("[jaula] no puede mirar esa carpeta")
sys.path[:] = [_LEER[0], _TRAB] + [p for p in sys.path if p and _en(p, _LEER)] + ([os.environ["OCTO_SITIO"]] if os.environ.get("OCTO_SITIO") else [])
import octo_ar  # noqa: precarga antes de cerrar la puerta
import mimetypes; mimetypes.init()      # openpyxl la pide y lee una lista del sistema: se carga antes de cerrar
sys.addaudithook(_guardia)
with open(_COD, encoding="utf-8") as _f: _src = _f.read()
_g = {"__name__": "__main__", "__file__": "programa.py"}
exec(compile(_src, "programa.py", "exec"), _g)
'''


def _job_windows(proc, ram_mb=512, cpu_s=10):
    """Encierra el proceso en un Job Object: RAM, CPU, sin procesos hijos, muere si el banco se cierra."""
    import ctypes
    from ctypes import wintypes
    k32 = ctypes.WinDLL("kernel32", use_last_error=True)

    class BASIC(ctypes.Structure):
        _fields_ = [("PerProcessUserTimeLimit", ctypes.c_int64), ("PerJobUserTimeLimit", ctypes.c_int64), ("LimitFlags", wintypes.DWORD),
                    ("MinimumWorkingSetSize", ctypes.c_size_t), ("MaximumWorkingSetSize", ctypes.c_size_t), ("ActiveProcessLimit", wintypes.DWORD),
                    ("Affinity", ctypes.c_size_t), ("PriorityClass", wintypes.DWORD), ("SchedulingClass", wintypes.DWORD)]

    class IO(ctypes.Structure):
        _fields_ = [(n, ctypes.c_uint64) for n in ("a", "b", "c", "d", "e", "f")]

    class EXT(ctypes.Structure):
        _fields_ = [("Basic", BASIC), ("Io", IO), ("ProcessMemoryLimit", ctypes.c_size_t), ("JobMemoryLimit", ctypes.c_size_t),
                    ("PeakProcessMemoryUsed", ctypes.c_size_t), ("PeakJobMemoryUsed", ctypes.c_size_t)]

    k32.CreateJobObjectW.restype = wintypes.HANDLE
    job = k32.CreateJobObjectW(None, None)
    info = EXT()
    info.Basic.LimitFlags = 0x2 | 0x8 | 0x100 | 0x2000 | 0x400   # PROCESS_TIME | ACTIVE_PROCESS | PROCESS_MEMORY | KILL_ON_JOB_CLOSE | DIE_ON_UNHANDLED
    info.Basic.PerProcessUserTimeLimit = cpu_s * 10_000_000
    info.Basic.ActiveProcessLimit = 1
    info.ProcessMemoryLimit = ram_mb * 1024 * 1024
    if not k32.SetInformationJobObject(wintypes.HANDLE(job), 9, ctypes.byref(info), ctypes.sizeof(info)):
        raise OSError("no pude poner los límites")
    if not k32.AssignProcessToJobObject(wintypes.HANDLE(job), wintypes.HANDLE(int(proc._handle))):
        raise OSError("no pude encerrar el proceso")
    ctypes.WinDLL("ntdll").NtResumeProcess(wintypes.HANDLE(int(proc._handle)))
    return job


def jaula_python(codigo, dato, entregar=False, archivos=None, caps=None, archivo=""):
    """Corre 'codigo' encerrado. Devuelve (rc, salida). Si entregar, los archivos creados van a OCTOPUS/Programas.
    'archivos': las otras partes del programa ({nombre.py: texto}), que programa.py importa.
    'caps': capacidades aprobadas (None = probando: las que declara el código, red solo hacia la red propia y sin archivo del dueño)."""
    prueba = caps is None
    if prueba:
        caps = [c for c in capacidades_de(codigo, archivos) if c != "archivo"]
    falta = conseguir(codigo, archivos)
    os.makedirs(TRABAJO, exist_ok=True)
    trab = os.path.join(TRABAJO, f"t{os.getpid()}_{int(time.time() * 1000)}")
    os.makedirs(trab)
    try:
        cod = os.path.join(trab, ".programa.py")
        with open(cod, "w", encoding="utf-8") as f:
            f.write(codigo)
        for n, c in (archivos or {}).items():
            if parte_valida(n):
                with open(os.path.join(trab, n), "w", encoding="utf-8") as f:
                    f.write(c)
        sitio = os.path.join(BIBLIOS, "sitio")
        leer_ok = [LIB, sys.prefix, sys.base_prefix, sys.exec_prefix] + [p for p in sys.path if p and "site-packages" in p] + ([sitio] if os.path.isdir(sitio) else [])
        env = {"PYTHONIOENCODING": "utf-8", "PYTHONUTF8": "1", "TEMP": trab, "TMP": trab, "HOME": trab, "OCTO_CAPS": ",".join(caps), "OCTO_PRUEBA": "1" if prueba else "0"}
        if os.path.isdir(sitio):
            env["OCTO_SITIO"] = sitio
        if "red_local" in caps:
            env["OCTO_RED"] = red_propia() or "127.0.0.1/32"
        if "archivo" in caps and archivo and os.path.exists(archivo):
            env["OCTO_ARCHIVO"] = os.path.abspath(archivo)
            leer_ok.append(env["OCTO_ARCHIVO"])
        for k in ("SYSTEMROOT", "WINDIR", "PATH"):
            if k in os.environ:
                env[k] = os.environ[k]
        args = [getattr(sys, "_base_executable", None) or sys.executable, "-I", "-X", "utf8", os.path.join(LIB, "_jaula.py"), os.pathsep.join(leer_ok), cod, dato]
        kw = dict(cwd=trab, env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        job = None
        if ES_WIN:
            kw["creationflags"] = 0x4 | 0x08000000           # CREATE_SUSPENDED | CREATE_NO_WINDOW
            p = subprocess.Popen(args, **kw)
            try:
                job = _job_windows(p)
            except Exception as e:
                p.kill()
                return 1, f"[octo-py] no pude armar la jaula: {e}"
        else:
            import resource

            def lim():
                resource.setrlimit(resource.RLIMIT_CPU, (10, 10))
                resource.setrlimit(resource.RLIMIT_AS, (1024 << 20, 1024 << 20))
            p = subprocess.Popen(args, preexec_fn=lim, **kw)
        try:
            out, _ = p.communicate(dato.encode("utf-8"), timeout=30)
        except subprocess.TimeoutExpired:
            p.kill()
            out, _ = p.communicate()
            out += "\n[octo-py] cortado: tardó demasiado".encode()
        txt = out.decode("utf-8", "replace")
        if p.returncode and not txt.strip():
            txt = "[octo-py] cortado: se pasó del límite de tiempo (10 s de CPU) o de memoria (512 MB)"
        txt = re.sub(r'File "[^"]*_jaula\.py", line \d+, in <module>\n.*\n', "", txt)
        txt = re.sub(r"(?m)^[ ~^]*[~^]{2,} *\n", "", txt)          # las rayitas del error no dicen nada
        if falta and p.returncode:
            txt += f"\nOCTOPUS quiso conseguir {falta} y no pudo (sin internet, o no hay versión para este equipo). Resolvelo SOLO con la biblioteca estándar: una planilla puede ir en CSV con separador ; y avisalo en la salida."
        if len(txt) > 12000:
            txt = txt[:12000] + "\n(…salida cortada)"
        if entregar:
            nuevos = [n for n in os.listdir(trab) if not n.startswith(".") and n not in (archivos or {}) and os.path.isfile(os.path.join(trab, n))]
            os.makedirs(PROGRAMAS, exist_ok=True)
            for n in nuevos:
                shutil.copy2(os.path.join(trab, n), os.path.join(PROGRAMAS, n))
            if nuevos:
                txt += "\nArchivos en OCTOPUS\\Programas: " + ", ".join(nuevos)
        if job:
            import ctypes
            ctypes.WinDLL("kernel32").CloseHandle(job)
        return (p.returncode or 0), txt
    finally:
        shutil.rmtree(trab, ignore_errors=True)


# ---------------------------------------------------------------- biblioteca (mismo formato que acciones.c)
def nombre_limpio(s):
    o = re.sub(r"[^a-z0-9]+", "_", (s or "").lower()).strip("_")
    return o[:32] if len(o) >= 2 else "programa"


def _manifest(nom):
    m = {}
    for l in leer(ruta("biblioteca", nom, "tentaculo.manifest")).splitlines():
        if "=" in l:
            k, v = l.split("=", 1)
            m[k] = v
    return m


def biblioteca_existe(nom):
    return bool(re.fullmatch(r"[a-z0-9_]{1,40}", nom or "")) and os.path.isfile(ruta("biblioteca", nom, "programa.py"))


def biblioteca_listar():
    if not os.path.isdir(BIBLIO):
        return []
    r = []
    for n in sorted(os.listdir(BIBLIO)):
        if biblioteca_existe(n):
            m = _manifest(n)
            r.append((n, m.get("descripcion", ""), int(m.get("version", "1") or 1)))
    return r


def ventana_guardada(nom):
    try:
        return json.loads(leer(ruta("biblioteca", nom, "ventana.json")) or "null")
    except ValueError:
        return None


def ejemplos_guardados(nom):
    try:
        return json.loads(leer(ruta("biblioteca", nom, "ejemplos.json")) or "[]")
    except ValueError:
        return []


def parte_valida(n):
    """Nombre de una parte: modulo.py simple, que no tape a la biblioteca estándar ni a octo_ar."""
    m = re.fullmatch(r"([a-z][a-z0-9_]{1,30})\.py", n or "")
    return bool(m) and n != "programa.py" and m.group(1) not in sys.stdlib_module_names and m.group(1) not in ("octo_ar", "openpyxl", "docx", "pypdf", "PIL", "bs4", "lxml", "dateutil")


def archivos_guardados(nom, carpeta="partes"):
    d = ruta("biblioteca", nom, carpeta)
    if not os.path.isdir(d):
        return {}
    return {n: leer(os.path.join(d, n)) for n in sorted(os.listdir(d)) if parte_valida(n)}


def huella(codigo, archivos=None):
    return sha(codigo + "".join(f"\0{n}\0{c}" for n, c in sorted((archivos or {}).items())))


def guardar_tentaculo(dato, codigo, archivos=None, caps=()):
    nom, _, desc = dato.partition(":")
    nom = nombre_limpio(nom)
    d = ruta("biblioteca", nom)
    os.makedirs(d, exist_ok=True)
    ver = int(_manifest(nom).get("version", "0") or 0)
    p = os.path.join(d, "programa.py")
    if os.path.exists(p):
        os.replace(p, os.path.join(d, "programa.anterior.py"))
    escribir(p, codigo)
    pa, pv = os.path.join(d, "partes"), os.path.join(d, "partes.anterior")
    shutil.rmtree(pv, ignore_errors=True)
    if os.path.isdir(pa):
        os.replace(pa, pv)
    archivos = {n: c for n, c in (archivos or {}).items() if parte_valida(n)}
    for n, c in archivos.items():
        escribir(os.path.join(pa, n), c)
    escribir(os.path.join(d, "tentaculo.manifest"),
             f"nombre={nom}\nversion={ver + 1}\nestado=activo\nlenguaje=python\ndescripcion={desc.strip()[:200]}\n"
             f"guardado={datetime.now():%Y-%m-%d %H:%M}\nsha256={sha(codigo)}\n"
             + (f"capacidades={','.join(caps)}\n" if caps else "")
             + (f"archivos={','.join(sorted(archivos))}\nsha256_todo={huella(codigo, archivos)}\n" if archivos else ""))
    return 0, f"Guardé '{nom}' (versión {ver + 1}) en la biblioteca."


# ---------------------------------------------------------------- acciones (las reales encerradas en OCTOPUS, las de Linux simuladas)
def _memoria():
    if ES_WIN:
        import ctypes

        class M(ctypes.Structure):
            _fields_ = [("dwLength", ctypes.c_ulong), ("dwMemoryLoad", ctypes.c_ulong)] + [(n, ctypes.c_ulonglong) for n in
                        ("total", "libre", "tpag", "lpag", "tvir", "lvir", "ext")]
        m = M()
        m.dwLength = ctypes.sizeof(M)
        ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(m))
        return m.total >> 20, m.libre >> 20
    info = dict(l.split(":", 1) for l in leer("/proc/meminfo").splitlines() if ":" in l)
    return int(info["MemTotal"].split()[0]) >> 10, int(info["MemAvailable"].split()[0]) >> 10


def _hardware():
    tot, lib = _memoria()
    r = [f"sistema: {platform.system()} {platform.release()} ({platform.machine()})",
         f"cpu: {platform.processor() or platform.machine()} · {os.cpu_count()} núcleos", f"ram: {tot} MB"]
    if ES_WIN:
        import ctypes
        u = ctypes.windll.user32
        r.append(f"pantalla: {u.GetSystemMetrics(0)}x{u.GetSystemMetrics(1)}")
        for letra in "CDEFGH":
            try:
                t, _, l = shutil.disk_usage(f"{letra}:\\")
                r.append(f"disco {letra}: {t >> 30} GB, libres {l >> 30} GB")
            except OSError:
                pass
    else:
        t, _, l = shutil.disk_usage("/")
        r.append(f"disco /: {t >> 30} GB, libres {l >> 30} GB")
    r.append("perfil: banco de pruebas (Windows, sin OCTOPUS real)")
    return "\n".join(r)


def _red():
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect(("192.0.2.1", 9))            # no manda nada: solo elige la interfaz
        ip = s.getsockname()[0]
        s.close()
    except OSError:
        ip = "sin red"
    return f"equipo: {socket.gethostname()}\nIP local: {ip}"


def _buscar_web(q):
    url = "https://html.duckduckgo.com/html/?" + urllib.parse.urlencode({"q": q})
    req = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0 OCTOPUS-banco"})
    with urllib.request.urlopen(req, timeout=20) as r:
        h = r.read().decode("utf-8", "replace")
    res = re.findall(r'class="result__a"[^>]*href="([^"]+)"[^>]*>(.*?)</a>.*?class="result__snippet"[^>]*>(.*?)</a>', h, re.S)
    lim = lambda t: re.sub(r"\s+", " ", re.sub(r"<[^>]+>", "", t)).strip()
    if not res:
        return "No encontré resultados."
    return "\n".join(f"{i + 1}. {lim(t)}\n   {lim(s)[:200]}\n   {urllib.parse.unquote(re.sub(r'.*uddg=([^&]+).*', r'\1', u))}"
                     for i, (u, t, s) in enumerate(res[:5]))


def _avisar(texto):
    c = config()
    tema = c.get("ntfy_tema", "")
    if not tema:
        return 1, "No hay tema de avisos: poné ntfy_tema=TU_TEMA en OCTOPUS\\config.txt."
    req = urllib.request.Request("https://ntfy.sh/" + urllib.parse.quote(tema), data=texto.encode("utf-8"),
                                 headers={"Title": "OCTOPUS (banco)", "Tags": "octopus"})
    with urllib.request.urlopen(req, timeout=20) as r:
        return (0, "Aviso enviado.") if r.status == 200 else (1, f"ntfy respondió {r.status}")


def _simulado(accion, dato):
    if accion in ("linux_cambiar", "linux_deshacer"):
        lst = json.loads(leer(ruta("cambios_simulados.json")) or "[]")
        lst.append({"id": len(lst) + 1, "accion": accion, "dato": dato, "fecha": f"{datetime.now():%Y-%m-%d %H:%M}"})
        escribir(ruta("cambios_simulados.json"), json.dumps(lst, ensure_ascii=False, indent=1))
    if accion == "linux_cambios":
        lst = json.loads(leer(ruta("cambios_simulados.json")) or "[]")
        return "\n".join(f"{c['id']}. {c['fecha']} {c['accion']} {c['dato']}" for c in lst) or "(ningún cambio)"
    return (f"[simulado en el banco] En OCTOPUS esto correría «{accion}{' ' + dato if dato else ''}». "
            "Acá no se toca Windows: tomalo como hecho sin resultado real y, si hace falta un dato, decí que se mira en OCTOPUS.")


def chequeo_previo(accion, dato):
    a = BRAIN.accion(accion)
    if a and a["usa_dato"] == 1 and not dato.strip() and accion not in ("linux_deshacer",):
        return "falta el dato"
    if octo_win.activo() and (accion.startswith("linux_") or accion == "escanear_red"):
        return octo_win.chequeo(accion, dato)
    if accion in ("linux_ver", "linux_cambiar") and re.search(r"[|;&$`<>]|\$\(", dato):
        return "sin shell: nada de pipes, ;, &&, $() ni redirecciones"
    if accion == "correr_tentaculo" and not biblioteca_existe(nombre_limpio(dato.partition(":")[0])):
        return "no existe ese tentáculo en la biblioteca"
    return ""


def ejecutar(accion, dato, codigo=None):
    """Devuelve (rc, salida). rc 0 = OK."""
    try:
        if accion == "ver_hardware":
            return 0, _hardware()
        if accion == "ver_memoria":
            t, l = _memoria()
            return 0, f"RAM total {t} MB, libre {l} MB, en uso {t - l} MB"
        if accion == "ver_red":
            if octo_win.activo():
                rc, o = octo_win.ejecutar("linux_ver", "red")
                return 0, _red() + ("\n" + o.strip() if rc == 0 and o.strip() else "")
            return 0, _red()
        if accion in ("ver_tentaculos", "ver_biblioteca"):
            b = biblioteca_listar()
            if not b:
                return 0, "La biblioteca está vacía."
            return 0, "\n".join(f"{n} (v{v}): {d}" for n, d, v in b)
        if accion == "ver_notas":
            return 0, leer(ruta("notas.txt")) or "No hay notas."
        if accion in ("guardar_nota", "recordar"):
            arch = "notas.txt" if accion == "guardar_nota" else "recuerdos.txt"
            with open(ruta(arch), "a", encoding="utf-8") as f:
                f.write(f"{datetime.now():%Y-%m-%d %H:%M} {dato}\n")
            return 0, "Guardado."
        if accion == "ver_recuerdos":
            return 0, leer(ruta("recuerdos.txt")) or "No hay recuerdos."
        if accion == "ver_registro":
            return 0, "".join(leer(ruta("registro.log")).splitlines(True)[-20:]) or "(vacío)"
        if accion == "buscar_biblioteca":
            return 0, octo_saber.leible(octo_saber.buscar(RAIZ, dato, 1100)) or "No encontré nada de eso en la biblioteca de este equipo."
        if accion == "buscar_web":
            return 0, _buscar_web(dato)
        if accion == "avisar_celular":
            return _avisar(dato)
        if accion == "probar_python":
            return jaula_python(codigo or "", dato)
        if accion == "guardar_tentaculo":
            return guardar_tentaculo(dato, codigo or "")
        if accion == "correr_tentaculo":
            nom, _, ent = dato.partition(":")
            nom = nombre_limpio(nom)
            cod_g, arch_g = leer(ruta("biblioteca", nom, "programa.py")), archivos_guardados(nom)
            aprob = [c for c in _manifest(nom).get("capacidades", "").split(",") if c in CAPACIDADES]
            if set(capacidades_de(cod_g, arch_g)) - set(aprob):
                return 1, "Este programa pide más de lo que aprobaste al guardarlo: no lo corro."
            return jaula_python(cod_g, ent.strip(), entregar=True, archivos=arch_g, caps=aprob, archivo=ARCHIVO_ELEGIDO)
        if accion == "borrar_tentaculo":
            nom = nombre_limpio(dato)
            if not biblioteca_existe(nom):
                return 1, "No existe ese tentáculo."
            pap = ruta("biblioteca", ".papelera", f"{nom}-{int(time.time())}")
            os.makedirs(os.path.dirname(pap), exist_ok=True)
            os.replace(ruta("biblioteca", nom), pap)
            return 0, f"Saqué '{nom}' de la biblioteca (quedó en la papelera, se puede recuperar)."
        if accion == "ver_capacidades":
            return 0, json.dumps({"contrato": "octopus.nodo/1", "nodo": "banco-windows", "plataforma": platform.platform(),
                                  "cerebro": IA_ACTUAL.nombre(), "jaula": "Job Object + auditoría" if ES_WIN else "rlimits + auditoría",
                                  "simuladas": [] if octo_win.activo() else [a["nombre"] for a in BRAIN.catalogo if a["nombre"].startswith("linux_") or a["nombre"] == "escanear_red"],
                                  "windows_real": octo_win.activo(), "administrador": octo_win.es_admin() if octo_win.activo() else False},
                                 ensure_ascii=False)
        if accion.startswith("linux_") or accion == "escanear_red":
            if octo_win.activo():
                return octo_win.ejecutar(accion, dato)
            return 0, _simulado(accion, dato)
        return 1, "acción desconocida"
    except Exception as e:
        return 1, f"error: {e}"


# ---------------------------------------------------------------- ventana y datos de los programas (igual que octo-agent)
TIPOS = ("texto", "numero", "plata", "porcentaje", "fecha", "opcion", "si_no", "tabla")


def _txt(v, k, mx, defecto):
    t = str((v or {}).get(k) or defecto)[:mx]
    return re.sub(r"[\x00-\x1f]", " ", t)


def ventana_limpia(v, nombre):
    v = v if isinstance(v, dict) else {}
    o = {"titulo": _txt(v, "titulo", 60, nombre), "icono": _txt(v, "icono", 8, "⌘"), "categoria": _txt(v, "categoria", 30, "Herramientas"),
         "texto_boton": _txt(v, "texto_boton", 30, "Calcular"), "campos": []}
    for c in v.get("campos") or []:
        if not isinstance(c, dict):
            continue
        cid, ti = str(c.get("id", "")), c.get("tipo")
        if ti not in TIPOS or not re.fullmatch(r"[a-z0-9_]{1,40}", cid) or len(o["campos"]) >= 12 or any(x["id"] == cid for x in o["campos"]):
            continue
        n = {"id": cid, "tipo": ti, "etiqueta": _txt(c, "etiqueta", 60, cid), "ejemplo": _txt(c, "ejemplo", 80, ""), "obligatorio": c.get("obligatorio") is True}
        if c.get("negativos") is True:
            n["negativos"] = True
        if ti == "opcion":
            n["opciones"] = [x for x in (c.get("opciones") or []) if isinstance(x, str) and x and len(x) <= 80][:30]
            if not n["opciones"]:
                continue
        if ti == "tabla":
            n["columnas"] = []
            for x in c.get("columnas") or []:
                if (isinstance(x, dict) and x.get("tipo") in TIPOS[:5] and re.fullmatch(r"[a-z0-9_]{1,40}", str(x.get("id", ""))) and len(n["columnas"]) < 6
                        and all(y["id"] != x["id"] for y in n["columnas"])):
                    n["columnas"].append({"id": x["id"], "tipo": x["tipo"], "etiqueta": _txt(x, "etiqueta", 40, x["id"])})
            if not n["columnas"]:
                continue
        o["campos"].append(n)
    return o


def entrada_json(ventana, datos):
    o = {}
    for c in ventana.get("campos", []):
        v = datos.get(c["id"], "")
        if v is True:
            v = "si"
        elif isinstance(v, (int, float)) and not isinstance(v, bool):
            v = ("%.10g" % v).replace(".", ",")
        elif not isinstance(v, str):
            v = ""
        o[c["id"]] = {"tipo": c["tipo"], "etiqueta": c["etiqueta"], "obligatorio": c["obligatorio"], "negativos": bool(c.get("negativos")), "valor": v}
        if c["tipo"] == "tabla":
            o[c["id"]]["columnas"] = c.get("columnas", [])
    return json.dumps(o, ensure_ascii=False, separators=(",", ":"))


def datos_texto(ventana, datos):
    return " · ".join(f"{c['etiqueta']}: {str(datos.get(c['id']))[:80]}" for c in ventana.get("campos", [])
                      if isinstance(datos.get(c["id"]), str) and datos.get(c["id"]))


def datos_de_texto(ventana, arg):
    """'15.000; 21' -> {"precio":"15.000","iva":"21"} en el orden de los casilleros."""
    campos = ventana.get("campos", [])
    partes = [arg] if len(campos) == 1 else arg.split(";")
    return {c["id"]: (partes[i].strip() if i < len(partes) else "") for i, c in enumerate(campos)}


# ---------------------------------------------------------------- ejemplos del dueño (lo nuevo del banco: pruebas que no se pueden romper)
def _norm(s):
    return re.sub(r"[\s$]", "", s.lower())


def ejemplos_de_texto(texto):
    """'ejemplo: 15.000; 21 => 18.150' (también ->, →, 'da') -> [(entrada, esperado)]"""
    r = []
    for m in re.finditer(r"ejemplos?\s*:?\s*(.+?)\s*(?:=>|->|→|\bda\b|\bdebe dar\b)\s*([^\n]+?)(?=(?:\s*(?:,|\.|;)?\s*ejemplos?\b)|$|\n)", texto, re.I):
        r.append((m.group(1).strip(" ,"), m.group(2).strip(" .,")))
    return r


def correr_ejemplos(codigo, ventana, ejemplos, archivos=None):
    """Devuelve (fallas, informe). Un ejemplo pasa si el resultado esperado aparece en la salida."""
    fallas, inf = [], []
    for e in ejemplos:
        datos = e["datos"] if isinstance(e.get("datos"), dict) else datos_de_texto(ventana, e.get("entrada", ""))
        rc, out = jaula_python(codigo, entrada_json(ventana, datos), archivos=archivos)
        ok = rc == 0 and _norm(e["espera"]) in _norm(out)
        inf.append(f"{'OK ' if ok else 'MAL'} {datos_texto(ventana, datos) or e.get('entrada', '')} → espera «{e['espera']}»" + ("" if ok else f"\n    dio: {out.strip()[:300]}"))
        if not ok:
            fallas.append(inf[-1])
    return fallas, "\n".join(inf)


# ---------------------------------------------------------------- charla reciente (igual que octo-agent: charla_ia.txt)
def historial():
    t = leer(ruta("charla_ia.txt"))
    if len(t) > 2500:
        t = t[-2500:].split("\n", 1)[-1]
    return t


def historial_agregar(orden, resp):
    t = leer(ruta("charla_ia.txt"))
    if len(t) > 6000:
        t = t[-6000:].split("\n", 1)[-1]
    lim = lambda x, n: re.sub(r"\s*\n\s*", " ", str(x or ""))[:n]
    escribir(ruta("charla_ia.txt"), t + f"Dueño: {lim(orden, 400)}\nOCTOPUS: {lim(resp, 900)}\n")


# ---------------------------------------------------------------- la forma de hablar del dueño (aprende de lo que salió bien)
def _palabras(t):
    return {w for w in re.findall(r"[a-záéíóúñü0-9]{3,}", t.lower())}


def forma_leer():
    r = []
    for l in leer(ruta("forma_de_hablar.jsonl")).splitlines():
        try:
            e = json.loads(l)
            if isinstance(e, dict) and e.get("orden") and isinstance(e.get("plan"), dict):
                r.append(e)
        except ValueError:
            pass
    return r


def forma_aprender(orden, plan):
    """Una orden que salió bien → ejemplo para el planificador (la misma orden dicha igual reemplaza a la anterior)."""
    pl = {"entendi": str(plan.get("entendi", ""))[:200], "pasos": [{"accion": str(p.get("accion")), "dato": str(p.get("dato", ""))[:300]}
                                                                   for p in (plan.get("pasos") or [])[:MAX_PASOS] if isinstance(p, dict)]}
    clave = " ".join(sorted(_palabras(orden)))
    ej = [e for e in forma_leer() if " ".join(sorted(_palabras(e["orden"]))) != clave][-299:]
    ej.append({"orden": orden[:400], "plan": pl, "fecha": f"{datetime.now():%Y-%m-%d %H:%M}"})
    escribir(ruta("forma_de_hablar.jsonl"), "".join(json.dumps(e, ensure_ascii=False) + "\n" for e in ej))


def forma_ejemplos(orden, n=5):
    """Las órdenes parecidas que ya salieron bien, para que el planificador entienda cómo habla el dueño."""
    q = _palabras(orden)
    puntos = sorted(((len(q & _palabras(e["orden"])), i, e) for i, e in enumerate(forma_leer())), reverse=True)
    elegidos = [e for pts, _, e in puntos[:n] if pts]
    return "".join(f"- «{e['orden']}» → {json.dumps(e['plan'], ensure_ascii=False)}\n" for e in elegidos)


def forma_comando(t):
    tl = t.lower().strip()
    ej = forma_leer()
    if tl in ("olvidá la última", "olvida la ultima", "olvidá la ultima", "eso no era"):
        if not ej:
            return "No tengo nada aprendido todavía."
        escribir(ruta("forma_de_hablar.jsonl"), "".join(json.dumps(e, ensure_ascii=False) + "\n" for e in ej[:-1]))
        auditar("forma_olvidada", ej[-1]["orden"])
        return f"Listo, olvidé cómo entendí «{ej[-1]['orden']}»."
    if tl.endswith("exportar"):                           # para el ajuste fino (LoRA) en la HP más adelante
        sis = "Sos el planificador de OCTOPUS. Respondés solo JSON con 'entendi' y 'pasos'."
        arch = ruta("forma_de_hablar_lora.jsonl")
        escribir(arch, "".join(json.dumps({"messages": [{"role": "system", "content": sis}, {"role": "user", "content": "Orden: " + e["orden"]},
                                                        {"role": "assistant", "content": json.dumps(e["plan"], ensure_ascii=False)}]}, ensure_ascii=False) + "\n" for e in ej))
        return f"Dejé {len(ej)} ejemplos listos para entrenar (LoRA) en {arch}."
    ult = "".join(f"  · {e['orden']}\n" for e in ej[-8:])
    return (f"Aprendí {len(ej)} formas tuyas de pedir cosas (de órdenes que salieron bien). Las últimas:\n{ult}"
            "«olvidá la última» si entendí mal · «forma de hablar exportar» para entrenar la IA de la HP.") if ej else \
        "Todavía no aprendí nada: cada orden que sale bien me enseña cómo hablás."


# ---------------------------------------------------------------- el agente
class Agente:
    def __init__(self, ia, preguntar_si):
        self.ia, self.si = ia, preguntar_si          # preguntar_si(texto) -> "si" | "no" | otra respuesta
        self.salida_prev = ""

    def _equipo(self):
        tot, _ = _memoria()
        return (f"cpu {platform.machine()} {os.cpu_count()} núcleos; ram {tot} MB; perfil banco; " +
                (f"OCTOPUS banco {VERSION} en Windows real ({'con' if octo_win.es_admin() else 'sin'} permisos de administrador)"
                 if octo_win.activo() else f"OCTOPUS banco {VERSION} (Windows de pruebas: las acciones de Linux se simulan)"))

    def planificar(self, orden, previos=""):
        sis = _formato_c(BRAIN.fmt_plan, self._equipo(), BRAIN.catalogo_texto())
        pv = previos[-7000:]
        h = historial()
        fe = forma_ejemplos(orden)
        usr = (f"Así habla el dueño: órdenes suyas parecidas que ya salieron bien y el plan que sirvió (usalas para entenderlo, no las copies si piden otra cosa):\n{fe}\n" if fe else "") + \
              (f"Charla reciente (sirve para entender a qué se refiere el dueño; no repitas lo que ya se hizo salvo que lo pida):\n{h}\n" if h else "") + f"Orden: {orden}" + (f"\n\nIntentos anteriores con sus resultados (usalos; corregí o continuá el plan):\n{pv}" if pv else "")
        return self.ia.paciente(sis, usr, BRAIN.esquema_plan(), 700, "1800")

    def verificar(self, orden, resultados):
        usr = f"Orden: {orden}\n\nPasos y resultados:\n{resultados or '(no se ejecutó ningún paso)'}"
        return self.ia.paciente(BRAIN.sis_verif, usr, ESQ_VERIF, 500, "1200")

    def _plan(self, plan, intento):
        emitir("plan", intento=intento, entendi=str(plan.get("entendi", "")),
               pasos=[{"accion": str(p.get("accion")), "dato": str(p.get("dato", "")), "titulo": (BRAIN.accion(p.get("accion")) or {}).get("titulo") or {"crear_programa": "Crear un programa"}.get(p.get("accion"), p.get("accion")),
                       "riesgo": (BRAIN.accion(p.get("accion")) or {}).get("riesgo", "?")} for p in (plan.get("pasos") or [])[:MAX_PASOS] if isinstance(p, dict)])

    def orden(self, orden):
        if not self.ia.elegir():
            print("No tengo IA para planificar: ni llama-server ni clave de Groq. Escribí: clave gsk_TU_CLAVE")
            return 3
        auditar("orden", orden)
        emitir("fase", texto=f"Pensando el plan ({self.ia.nombre()})…")
        plan = self.planificar(orden)
        if not plan:
            print(f"La {self.ia.nombre()} no devolvió un plan válido.{self.ia.motivo()}")
            auditar("error", "plan inválido")
            return 1
        if plan.get("entendi") and plan.get("pasos"):
            print("» " + plan["entendi"])
        previos, intento, vistos, quieto = "", 1, set(), 0
        self._plan(plan, 1)
        while True:
            resultados, nuevo_dato = "", False
            pasos = (plan.get("pasos") or [])[:MAX_PASOS]
            for i, p in enumerate(pasos):
                acc = p.get("accion") if isinstance(p, dict) else None
                dato = str(p.get("dato") or "").replace("{anterior}", self.salida_prev) if isinstance(p, dict) else ""
                if acc == "crear_programa":
                    emitir("paso", i=i, estado="corriendo")
                    rc = self.crear(dato or orden)
                    emitir("paso", i=i, estado="fallo" if rc else "ok")
                    return rc
                a = BRAIN.accion(acc)
                if a and a["usa_codigo"]:
                    a = None                          # los programas solo entran por crear_programa
                if not a:
                    resultados += f"paso {i + 1} {acc or '?'}: RECHAZADO (acción desconocida)\n"
                    emitir("paso", i=i, estado="rechazado", salida="acción desconocida")
                    auditar("rechazado", acc)
                    continue
                if a["riesgo"] == "PROHIBIDO":
                    resultados += f"paso {i + 1} {acc}: RECHAZADO (la IA no tiene permiso)\n"
                    emitir("paso", i=i, estado="rechazado", salida="prohibido: la IA no tiene permiso")
                    auditar("rechazado", acc)
                    continue
                chq = chequeo_previo(acc, dato)
                if chq:
                    resultados += f"paso {i + 1} {acc}({dato}): RECHAZADO: {chq}\n"
                    emitir("paso", i=i, estado="rechazado", salida=chq)
                    auditar("rechazado", f"{acc} {dato[:120]}: {chq}")
                    self.salida_prev = chq
                    continue
                if a["riesgo"] == "CONFIRMAR":
                    auditar("pide_permiso", f"{acc} {dato[:200]}")
                    if acc.startswith("linux_"):
                        ex = octo_win.explicar(dato) if octo_win.activo() and acc == "linux_cambiar" else ""
                        txt = f"Paso {i + 1} de {len(pasos)}: {a['titulo']}:\n  {dato or '(el último cambio)'}\n{ex + chr(10) if ex else ''}¿Lo hago? (si/no) "
                    else:
                        txt = f"Paso {i + 1} de {len(pasos)}: {a['desc']}{' → ' + dato if dato else ''}.\n¿Lo hago? (si/no) "
                    if self.si(txt) != "si":
                        auditar("cancelado", orden)
                        print("Cancelado. No hice ese paso ni los siguientes.")
                        return 0
                    auditar("confirmado", orden)
                emitir("paso", i=i, estado="corriendo")
                rc, out = ejecutar(acc, dato)
                emitir("paso", i=i, estado="fallo" if rc else "ok", salida=out[:3000])
                self.salida_prev = out[:1200]
                if (acc, dato, out) not in vistos:
                    vistos.add((acc, dato, out)); nuevo_dato = True
                resultados += f"paso {i + 1} {acc}({dato}): {'FALLÓ' if rc else 'OK'}: {out.rstrip()[:2000 if acc.startswith('linux_') else 1200]}\n"
                auditar("accion", f"{acc} {'fallo' if rc else 'ok'} {dato[:150]}")
            emitir("fase", texto="Verificando que se haya cumplido…")
            v = self.verificar(orden, resultados)
            if not v:
                print(f"La {self.ia.nombre()} no respondió la verificación.\nResultados:\n{resultados}")
                return 1
            ok, resp = v.get("cumplido") is True, str(v.get("respuesta", ""))
            quieto = 0 if nuevo_dato else quieto + 1
            if ok or intento >= MAX_INTENTOS or quieto >= 3 or not pasos:
                print(resp)
                historial_agregar(orden, resp)
                if not ok and pasos:
                    print(f"(No pude verificar que se haya cumplido después de {intento} vueltas.)")
                auditar("cumplido" if ok else "no_cumplido", orden)
                if ok and pasos:
                    forma_aprender(orden, plan)
                return 0
            previos = previos[-9000:] + f"Intento {intento}:\n{resultados}Motivo: {resp}\n"
            auditar("reintento", orden)
            nuevo = self.planificar(orden, previos)
            if not nuevo:
                print(f"La {self.ia.nombre()} no pudo rehacer el plan.{self.ia.motivo()}")
                return 1
            if json.dumps(nuevo.get("pasos"), sort_keys=True) == json.dumps(plan.get("pasos"), sort_keys=True):
                print(resp + "\n(Me detengo: iba a repetir lo mismo sin evidencia nueva.)")
                auditar("sin_avance", orden)
                return 0
            plan, intento = nuevo, intento + 1
            self._plan(plan, intento)
            if plan.get("entendi") and plan.get("pasos"):
                print("» " + plan["entendi"])

    # --- Python en criollo, con los ejemplos del dueño como pruebas fijas
    def _programa_nombrado(self, texto):
        t = texto.lower().replace("-", "_")
        mejor = ""
        for nom, _, _ in biblioteca_listar():
            for m in re.finditer(re.escape(nom).replace("_", "[_ ]"), t):
                a, z = m.start(), m.end()
                if (a == 0 or not t[a - 1].isalnum()) and (z == len(t) or not t[z].isalnum()) and len(nom) > len(mejor):
                    mejor = nom
        return mejor

    def crear(self, pedido, base=None, nombre_base="", ventana_base=None, ejemplos_extra=None):
        if not self.ia.elegir():
            print("Para escribir programas necesito una IA: llama-server o la clave gratis de Groq (console.groq.com).")
            return 3
        nom_b = nombre_base or ("" if base else self._programa_nombrado(pedido))
        if self.ia.tipo == 1 and not base and not nom_b and len(octo_aprende.ejemplos_de(pedido)) > 1:      # con el cerebro de este equipo y dos ejemplos: como texto le sale mucho mejor
            r = octo_aprende.medida(RAIZ, pedido, cerebro_propio(1), jaula_python, lambda x: emitir("fase", texto=x), _buscar_web)
            if "error" not in r:
                auditar("programa_medida", pedido)
                ofrecer(r, self.si)
                return 0
            print("Con el camino corto no me salió. Sigo con el largo…")
        if base is None and ((nom_b and archivos_guardados(nom_b)) or es_largo(pedido)):
            return self.crear_largo(pedido, nom_b, ejemplos_extra=ejemplos_extra)
        previo = base or (leer(ruta("biblioteca", nom_b, "programa.py")) if nom_b else None)
        vprevia = ventana_base if ventana_base is not None else (ventana_guardada(nom_b) if nom_b else None)
        ejemplos = list(ejemplos_guardados(nom_b)) if nom_b else []
        for ent, esp in ejemplos_de_texto(pedido):
            ejemplos.append({"entrada": ent, "espera": esp})
        ejemplos += ejemplos_extra or []
        auditar("crear_programa", pedido)
        j, ult, out, listo, vent, falla = None, "", "", 0, None, None
        for k in range(1, INTENTOS_PY + 1):
            usr = f"Pedido del dueño: {pedido[:3000]}\n"
            if previo and k == 1:
                usr += f"\nYa existe este programa{' llamado ' + nom_b if nom_b else ''}; partí de él y cambiá solo lo que pide:\n{previo[:20000]}\n"
                if vprevia:
                    usr += f"Su ventana actual: {json.dumps(vprevia, ensure_ascii=False)}\n"
            if ejemplos:
                usr += ("\nEjemplos que dio el dueño (datos en el orden de los casilleros, separados con ; → lo que tiene que aparecer en la salida). "
                        "Son obligatorios: el programa tiene que dar exactamente eso, e incluilos también en 'pruebas':\n"
                        + "\n".join(f"- {e.get('entrada') or json.dumps(e.get('datos'), ensure_ascii=False)} → {e['espera']}" for e in ejemplos) + "\n")
            if k == 1:                              # funciones que ya probó practicando
                pz = octo_aprende.parecidas(octo_aprende.Memoria(RAIZ).leer("piezas"), pedido, ("enunciado",), 2, .42)
                if pz:
                    usr += "\nEstas funciones ya las probé y andan: usalas si te sirven.\n" + "\n".join(x["codigo"] for x in pz)[:3500] + "\n"
            if j:
                usr += f"\nTu versión anterior:\n{j.get('codigo', '')[:20000]}\n\nPasó esto: {ult}\nCorregilo y devolvé todo entero otra vez.\n"
                emitir("fase", texto="Busco cómo salir: lo aprendido, la biblioteca…")
                de, ay, _ = octo_aprende.escalera(RAIZ, ult, pedido, red=lambda q: _buscar_web(q))
                if ay:
                    usr += "\n" + octo_aprende.SIS_AYUDA.format(de=de, t=ay[:2600]) + "\n"
                falla = (ult, j.get("codigo", ""))
            elif ult:
                usr += f"\n{ult}\n"
            emitir("fase", texto=f"Escribiendo el programa (intento {k} de {INTENTOS_PY})…", programa=True)
            n = self.ia.paciente(sis_prog(), usr, BRAIN.esq_prog, 3000, "5000")
            if not n:
                if k == 1:
                    print(f"La {self.ia.nombre()} no pudo escribir el programa.{self.ia.motivo()}")
                    return 1
                break
            j = n
            if j.get("posible") is False:
                print("Eso todavía no lo puedo hacer con un programa. " + str(j.get("explicacion", "")))
                return 0
            cod = str(j.get("codigo") or "")
            if not cod:
                ult = "el campo 'codigo' vino vacío"
                continue
            vent = ventana_limpia(j.get("ventana"), str(j.get("nombre", "")))
            emitir("codigo", codigo=cod, nombre=str(j.get("nombre", "")), intento=k, renglones=cod.count("\n") + 1)
            emitir("fase", texto="Probando en la jaula…")
            prs = j.get("pruebas") if isinstance(j.get("pruebas"), list) else []
            if not prs:
                if vent["campos"]:
                    ult = "faltan las 'pruebas'"
                    continue
                prs = [{}]
            out, rc = "", 0
            veto = codigo_vetado(cod)
            if veto:
                ult = f"Rechazado sin correrlo: {veto}. Corregilo."
                auditar("codigo_vetado", veto)
                emitir("prueba", datos="", ok=False, salida=ult)
                continue
            for pr in prs[:4]:
                pr = pr if isinstance(pr, dict) else {}
                dt = datos_texto(vent, pr)
                rc, uno = ejecutar("probar_python", entrada_json(vent, pr), cod)
                emitir("prueba", datos=dt, ok=not rc, salida=uno[-1500:])
                if rc:
                    ult = f"FALLÓ la prueba con {dt[:400]}:\n{uno[-2500:]}"
                    out = uno[-2500:]
                    break
                uno = uno.rstrip("\n")
                out += ("\n\n" if out else "") + (dt + "\n" if dt else "") + (uno[:900] + "…\n(sigue)" if len(uno) > 900 else uno)
            auditar("programa_fallo" if rc else "programa_corrio", out)
            if rc:
                continue
            if ejemplos:
                emitir("fase", texto="Corriendo tus ejemplos…")
                fallas, inf = correr_ejemplos(cod, vent, ejemplos)
                emitir("ejemplos", ok=not fallas, informe=inf)
                if fallas:
                    ult = "corrió, pero NO da lo que pidió el dueño en sus ejemplos:\n" + "\n".join(fallas)
                    auditar("ejemplos_fallan", ult)
                    continue
                out += "\n\nEjemplos del dueño:\n" + inf
            usr = f"Pedido: {pedido[:3000]}\n\nPrograma:\n{cod[:20000]}\n\nPruebas y salida real:\n{out[:5000]}"
            emitir("fase", texto="El revisor está leyendo el código y las pruebas…")
            v = self.ia.paciente(BRAIN.sis_rev, usr, ESQ_VERIF, 500, "1500")
            if v:
                emitir("revision", ok=v.get("cumplido") is True, texto=str(v.get("respuesta", ""))[:800])
            if not v:
                listo = 2
                break
            if v.get("cumplido") is True:
                listo = 1
                break
            ult = f"corrió e imprimió:\n{out[:1500]}\nPero el revisor encontró: {str(v.get('respuesta', ''))[:1200]}"
            auditar("programa_revision", ult)
        if listo == 1 and falla and octo_aprende.anotar_arreglo(RAIZ, falla[0], falla[1], j["codigo"], pedido):
            auditar("aprendio", octo_aprende.firma_error(falla[0]))
        if not listo:
            print(f"Lo intenté {INTENTOS_PY} veces y no me salió un programa que funcione bien, así que no te ofrezco guardarlo.\n"
                  f"Lo último que pasó: {ult}\nProbá pedirlo más simple o con un ejemplo de lo que esperás.")
            auditar("no_cumplido", pedido)
            return 0
        return self._guardar(j, j["codigo"], {}, vent, ejemplos, out, listo, nom_b,
                             lambda r, cod, nom, nuevo: self.crear(f"{pedido[:1800]}\nCambio que pide ahora: {r[:1000]}", base=cod,
                                                                    nombre_base=nom if not nuevo else "", ventana_base=vent,
                                                                    ejemplos_extra=[e for e in ejemplos if nuevo or e not in ejemplos_guardados(nom)]),
                             pedido)

    def _guardar(self, j, cod, archivos, vent, ejemplos, out, listo, nom_b, rehacer, pedido):
        """Muestra lo probado, pide permiso y guarda (programa.py + partes, ventana y ejemplos)."""
        nom = nom_b or nombre_limpio(str(j.get("nombre", "")))
        desc = str(j.get("descripcion") or pedido)[:200]
        nuevo, h = not biblioteca_existe(nom), huella(cod, archivos)
        nl = cod.count("\n") + 1 + sum(c.count("\n") + 1 for c in archivos.values())
        auditar("pide_permiso", f"guardar_tentaculo {nom} sha256={h[:16]}")
        print(f"{j.get('explicacion', '')}\n\nLo probé y dio:\n\n{out}\n")
        if listo == 2:
            print("Ojo: corrió sin errores, pero no pude revisar que el resultado esté bien. Mirálo vos.")
        partes = f", {len(archivos) + 1} archivos" if archivos else ""
        caps = capacidades_de(cod, archivos)
        pide = ("\nPide permiso para: " + "; ".join(CAPACIDADES[c] + (f" [{red_propia() or 'sin red privada'}]" if c == "red_local" else "") for c in caps)
                + ". Si decís que sí, queda aprobado para este programa.") if caps else ""
        while True:
            r = self.si(f"{'Programa nuevo:' if nuevo else 'Versión nueva de'} «{nom}» ({nl} renglones de Python{partes}, huella {h[:12]}).{pide}\n"
                        "¿Lo guardo? (si/no) · «ver codigo» para leerlo · o decime qué le cambio (podés sumar «ejemplo: 15.000; 21 => $ 18.150») ")
            if r == "ver codigo":
                for arch, c in [("programa.py", cod)] + sorted(archivos.items()):
                    _print(f"# --- {arch}\n{c}" if archivos else c)
                    emitir("codigo", codigo=c, nombre=nom, archivo=arch if archivos else "", intento=1, renglones=c.count("\n") + 1, guardado=True)
                continue
            break
        if r == "no":
            print("Listo, no lo guardé.")
            auditar("cancelado", nom)
            return 0
        if r != "si":                           # pide otro cambio: se parte de lo que acaba de mostrar
            return rehacer(r, cod, nom, nuevo)
        if huella(cod, archivos) != h:
            print("El programa cambió después de mostrártelo: no lo guardo.")
            return 1
        rc, msg = guardar_tentaculo(f"{nom}: {desc}", cod, archivos, caps)
        if caps:
            auditar("capacidades_aprobadas", f"{nom}: {','.join(caps)}")
        auditar("accion", f"guardar_tentaculo {'fallo' if rc else 'ok'} {nom} sha256={h[:16]}")
        if rc:
            print("No lo pude guardar: " + msg)
            return 1
        d = ruta("biblioteca", nom)
        if os.path.exists(os.path.join(d, "ventana.json")):
            os.replace(os.path.join(d, "ventana.json"), os.path.join(d, "ventana.anterior.json"))
        escribir(os.path.join(d, "ventana.json"), json.dumps(vent, ensure_ascii=False))
        if ejemplos:
            if os.path.exists(os.path.join(d, "ejemplos.json")):
                shutil.copy2(os.path.join(d, "ejemplos.json"), os.path.join(d, "ejemplos.anterior.json"))
            escribir(os.path.join(d, "ejemplos.json"), json.dumps(ejemplos, ensure_ascii=False, indent=1))
        print(f"Guardado en OCTOPUS\\biblioteca\\{nom}. Usalo con: usar {nom} {'; '.join(['DATO'] * max(1, len(vent['campos'])))}"
              f"{' · tiene ' + str(len(ejemplos)) + ' ejemplos fijos' if ejemplos else ''}")
        if re.search(r"\b(interfaz|ventana (propia|linda)|estilo|80s|ochentas|hacker|retro|con botones|pantalla linda)\b", pedido.lower()):
            self.crear_interfaz(nom, pedido)
        return 0

    # --- ventana HTML propia del programa (recuadro aislado: iframe sandbox + CSP, sin red)
    def crear_interfaz(self, nom, como):
        v = ventana_guardada(nom) or {"campos": []}
        campos = "\n".join(f"- {c.get('id')} ({c.get('tipo')}, «{c.get('etiqueta')}», ej. {c.get('ejemplo', '')})" for c in v.get("campos", [])) or "(no tiene casilleros)"
        usr, ult = f"Programa: {nom} — {_manifest(nom).get('descripcion', '')}\nCasilleros, en este orden:\n{campos}\nCómo la quiere el dueño: {como[:1500]}", ""
        emitir("fase", texto="Diseñando la ventana propia del programa…")
        for k in range(1, 4):
            j = self.ia.paciente(BRAIN.sis_interfaz, usr + (f"\n\nTu versión anterior tenía este problema: {ult}. Devolvé la página entera corregida." if ult else ""),
                                 ESQ_INTERFAZ, 6000, "7000")
            if not j:
                print(f"La {self.ia.nombre()} no pudo diseñar la ventana.{self.ia.motivo()}")
                return 1
            pag = str(j.get("html") or "")
            ult = interfaz_problema(pag, bool(v.get("campos")))
            if not ult:
                break
            auditar("interfaz_rechazada", ult)
        else:
            print("No me salió una ventana que cumpla las reglas (sin internet, que use el programa): no la guardo. Lo último: " + ult)
            return 1
        h = sha(pag)
        while True:
            r = self.si(f"{j.get('explicacion', '')}\nVentana propia para «{nom}» ({len(pag) // 1024 + 1} KB, huella {h[:12]}): corre aislada, sin internet, "
                        "y solo puede usar este programa. ¿La guardo? (si/no · «ver codigo»)")
            if r == "ver codigo":
                _print(pag)
                continue
            break
        if r != "si":
            print("Listo, no la guardé.")
            return 0
        d = ruta("biblioteca", nom)
        if os.path.exists(os.path.join(d, "interfaz.html")):
            os.replace(os.path.join(d, "interfaz.html"), os.path.join(d, "interfaz.anterior.html"))
        escribir(os.path.join(d, "interfaz.html"), pag)
        auditar("interfaz_guardada", f"{nom} sha256={h[:16]}")
        print(f"Ventana guardada. Abrila en Mis programas → «{nom}» → Ventana.")
        return 0

    # --- código largo: plano de archivos, cada archivo en su llamada, revisión en dos pasadas
    def _reglas(self):
        r = sis_prog()
        i = r.find("Reglas del programa:")
        return r[i:] if i >= 0 else r

    def _pruebas_y_ejemplos(self, cod, archivos, vent, prs, ejemplos):
        """Pasada 2, primera mitad: corre las pruebas y los ejemplos del dueño. Devuelve (problema, salida)."""
        out = ""
        for nom, c in [("programa.py", cod)] + sorted((archivos or {}).items()):
            veto = codigo_vetado(c)
            if veto:
                auditar("codigo_vetado", veto)
                return f"Rechazado sin correrlo ({nom}): {veto}. Corregilo.", ""
        for pr in prs[:4]:
            pr = pr if isinstance(pr, dict) else {}
            dt = datos_texto(vent, pr)
            rc, uno = jaula_python(cod, entrada_json(vent, pr), archivos=archivos)
            emitir("prueba", datos=dt, ok=not rc, salida=uno[-1500:])
            if rc:
                return f"FALLÓ la prueba con {dt[:400]}:\n{uno[-2500:]}", uno[-2500:]
            uno = uno.rstrip("\n")
            out += ("\n\n" if out else "") + (dt + "\n" if dt else "") + (uno[:900] + "…\n(sigue)" if len(uno) > 900 else uno)
        if ejemplos:
            emitir("fase", texto="Corriendo tus ejemplos…")
            fallas, inf = correr_ejemplos(cod, vent, ejemplos, archivos)
            emitir("ejemplos", ok=not fallas, informe=inf)
            if fallas:
                auditar("ejemplos_fallan", "\n".join(fallas))
                return "corrió, pero NO da lo que pidió el dueño en sus ejemplos:\n" + "\n".join(fallas), out
            out += "\n\nEjemplos del dueño:\n" + inf
        return "", out

    def crear_largo(self, pedido, nom_b="", base=None, ejemplos_extra=None):
        previos = dict(base) if base else ({"programa.py": leer(ruta("biblioteca", nom_b, "programa.py")), **archivos_guardados(nom_b)} if nom_b else {})
        vprevia = ventana_guardada(nom_b) if nom_b else None
        ejemplos = list(ejemplos_guardados(nom_b)) if nom_b else []
        for ent, esp in ejemplos_de_texto(pedido):
            ejemplos.append({"entrada": ent, "espera": esp})
        ejemplos += [e for e in (ejemplos_extra or []) if e not in ejemplos]
        auditar("crear_programa_largo", pedido)
        txt_ej = ("\nEjemplos del dueño (datos en el orden de los casilleros, separados con ; → lo que tiene que aparecer en la salida). "
                  "Son obligatorios:\n" + "\n".join(f"- {e.get('entrada') or json.dumps(e.get('datos'), ensure_ascii=False)} → {e['espera']}" for e in ejemplos) + "\n") if ejemplos else ""
        txt_prev = "".join(f"\n--- {n} (versión actual)\n{c[:12000]}\n" for n, c in previos.items())
        # 1) plano
        emitir("fase", texto="Armando el plano del programa (qué archivos lleva)…", programa=True)
        usr = f"Pedido del dueño: {pedido[:4000]}\n{txt_ej}"
        if previos:
            usr += f"\nYa existe este programa{' llamado ' + nom_b if nom_b else ''}; mantené los archivos que sirven y cambiá solo lo que pide:{txt_prev}"
            if vprevia:
                usr += f"Su ventana actual: {json.dumps(vprevia, ensure_ascii=False)}\n"
        plano = self.ia.paciente(BRAIN.sis_plano + self._reglas(), usr, esq_plano(), 2500, "4000")
        if not plano:
            print(f"La {self.ia.nombre()} no pudo armar el plano del programa.{self.ia.motivo()}")
            return 1
        if plano.get("posible") is False:
            print("Eso todavía no lo puedo hacer con un programa. " + str(plano.get("explicacion", "")))
            return 0
        lista, vistos = [], set()
        for a in plano.get("archivos") or []:
            n = str((a or {}).get("nombre", "")).strip().lower()
            if (n == "programa.py" or parte_valida(n)) and n not in vistos:
                vistos.add(n)
                lista.append({"nombre": n, "que_hace": str(a.get("que_hace", ""))[:400]})
        lista = [a for a in lista if a["nombre"] != "programa.py"][:5] + [{"nombre": "programa.py", "que_hace": next(
            (a["que_hace"] for a in lista if a["nombre"] == "programa.py"), "arma la ventana, llama a las otras partes y muestra el resultado")}]
        vent = ventana_limpia(plano.get("ventana"), str(plano.get("nombre", "")))
        prs = plano.get("pruebas") if isinstance(plano.get("pruebas"), list) else []
        if not prs:
            prs = [{}]
        emitir("plan", titulo=f"Plano · {len(lista)} archivos", entendi=str(plano.get("explicacion", ""))[:300],
               pasos=[{"accion": a["nombre"], "titulo": a["nombre"], "dato": a["que_hace"], "riesgo": "LIBRE"} for a in lista])
        mapa = "\n".join(f"- {a['nombre']}: {a['que_hace']}" for a in lista)
        comun = (f"Pedido del dueño: {pedido[:3000]}\n{txt_ej}\nPlano del programa (programa.py es el que corre e importa a los demás: from calculos import ...):\n{mapa}\n"
                 f"Ventana: {json.dumps(vent, ensure_ascii=False)}\n")
        # 2) cada archivo en su propia llamada (se ve en vivo)
        hechos = {}
        for i, a in enumerate(lista):
            emitir("paso", i=i, estado="corriendo")
            emitir("fase", texto=f"Escribiendo {a['nombre']} ({i + 1} de {len(lista)})…", programa=True)
            ya = "".join(f"\n--- {n} (ya escrito)\n{c[:10000]}\n" for n, c in hechos.items())
            ant = f"\nVersión actual de {a['nombre']} (partí de ella):\n{previos[a['nombre']][:12000]}\n" if a["nombre"] in previos else ""
            r = self.ia.paciente(BRAIN.sis_parte + self._reglas(), comun + ya + ant + f"\nEscribí ahora SOLO {a['nombre']}: {a['que_hace']}", ESQ_PARTE, 4000, "6000")
            c = str((r or {}).get("codigo") or "")
            if not c:
                emitir("paso", i=i, estado="fallo", salida="la IA no lo escribió")
                print(f"La {self.ia.nombre()} no pudo escribir {a['nombre']}.{self.ia.motivo()}")
                return 1
            hechos[a["nombre"]] = c
            emitir("codigo", codigo=c, nombre=str(plano.get("nombre", "")), archivo=a["nombre"], intento=1, renglones=c.count("\n") + 1)
            emitir("paso", i=i, estado="ok", salida=f"{c.count(chr(10)) + 1} renglones")
        # 3) revisión en dos pasadas, con correcciones de a un archivo
        listo, ult, out = 0, "", ""
        for k in range(1, INTENTOS_PY + 1):
            cod, archivos = hechos["programa.py"], {n: c for n, c in hechos.items() if n != "programa.py"}
            todo = "".join(f"\n--- {n}\n{c[:12000]}\n" for n, c in hechos.items())
            emitir("fase", texto=f"Pasada 1: el revisor lee el código sin correrlo (vuelta {k})…")
            lec = self.ia.paciente(BRAIN.sis_lectura, f"Pedido: {pedido[:3000]}\n{txt_ej}\nPlano:\n{mapa}\n\nArchivos:{todo}", ESQ_LECTURA, 700, "1500")
            if lec:
                emitir("revision", etapa="lectura", ok=lec.get("cumplido") is True, texto=str(lec.get("respuesta", ""))[:800])
            if lec and lec.get("cumplido") is not True:
                ult, culpable = "El revisor leyó el código y encontró: " + str(lec.get("respuesta", ""))[:1500], str(lec.get("archivo") or "")
            else:
                emitir("fase", texto="Pasada 2: corriendo las pruebas y tus ejemplos en la jaula…")
                ult, out = self._pruebas_y_ejemplos(cod, archivos, vent, prs, ejemplos)
                auditar("programa_fallo" if ult else "programa_corrio", out[:2000])
                m = re.match(r"Rechazado sin correrlo \(([^)]+)\)", ult)
                culpable = m.group(1) if m and m.group(1) != "programa.py" else ""
                if not ult:
                    emitir("fase", texto="Pasada 2: el revisor compara los resultados con la cuenta…")
                    v = self.ia.paciente(BRAIN.sis_rev, f"Pedido: {pedido[:3000]}\n\nPrograma (varios archivos):{todo[:24000]}\n\nPruebas y salida real:\n{out[:5000]}",
                                         ESQ_VERIF, 500, "1500")
                    if v:
                        emitir("revision", etapa="pruebas", ok=v.get("cumplido") is True, texto=str(v.get("respuesta", ""))[:800])
                    if not v:
                        listo = 2
                        break
                    if v.get("cumplido") is True:
                        listo = 1
                        break
                    ult = f"corrió e imprimió:\n{out[:1500]}\nPero el revisor encontró: {str(v.get('respuesta', ''))[:1200]}"
            auditar("programa_revision", ult[:2000])
            if k == INTENTOS_PY:
                break
            emitir("fase", texto="Corrigiendo el archivo con el problema…", programa=True)
            fx = self.ia.paciente(BRAIN.sis_arreglo + self._reglas(), comun + f"\nArchivos actuales:{todo}\n\nProblema: {ult[:3000]}"
                                  + (f"\nEl revisor señala: {culpable}" if culpable else ""), ESQ_ARREGLO, 4000, "6000")
            n, c = str((fx or {}).get("archivo") or "").strip().lower(), str((fx or {}).get("codigo") or "")
            if n not in hechos or not c:
                ult += "\n(el corrector no devolvió un archivo válido)"
                continue
            hechos[n] = c
            emitir("codigo", codigo=c, nombre=str(plano.get("nombre", "")), archivo=n, intento=k + 1, renglones=c.count("\n") + 1)
        if not listo:
            print(f"Lo intenté {INTENTOS_PY} veces y no me salió un programa que funcione bien, así que no te ofrezco guardarlo.\n"
                  f"Lo último que pasó: {ult}\nProbá pedirlo más simple o con un ejemplo de lo que esperás.")
            auditar("no_cumplido", pedido)
            return 0
        cod, archivos = hechos["programa.py"], {n: c for n, c in hechos.items() if n != "programa.py"}
        return self._guardar(plano, cod, archivos, vent, ejemplos, out, listo, nom_b,
                             lambda r, cod_, nom, nuevo: self.crear_largo(f"{pedido[:1800]}\nCambio que pide ahora: {r[:1000]}", nom_b=nom if not nuevo else "",
                                                                          base=dict(hechos), ejemplos_extra=ejemplos),
                             pedido)


# ---------------------------------------------------------------- comandos sin IA
ARCHIVO_ELEGIDO = ""


def usar(arg):
    global ARCHIVO_ELEGIDO
    m = re.search(r'\barchivo=("[^"]+"|\S+)', arg)
    ARCHIVO_ELEGIDO = os.path.expanduser(m.group(1).strip('"')) if m else ""
    if m:
        arg = arg[:m.start()] + arg[m.end():]
        if not os.path.isfile(ARCHIVO_ELEGIDO):
            print(f"No encuentro el archivo {ARCHIVO_ELEGIDO}.")
            return 1
        auditar("archivo_elegido", ARCHIVO_ELEGIDO)
    nom, _, resto = arg.strip().partition(" ")
    nom = nombre_limpio(nom)
    if not biblioteca_existe(nom):
        print(f"No tengo ningún programa «{nom}». Escribí programas para ver los que hay.")
        return 1
    v = ventana_guardada(nom)
    ent = entrada_json(v, datos_de_texto(v, resto.strip(" :"))) if v else resto
    rc, out = ejecutar("correr_tentaculo", f"{nom}: {ent}")
    ARCHIVO_ELEGIDO = ""
    print(out.replace("[el tentáculo terminó con código 2]", "").rstrip())
    auditar("programa_fallo" if rc else "programa_usado", nom)
    return rc


def anterior(nom):
    d = ruta("biblioteca", nom)
    if not os.path.exists(os.path.join(d, "programa.anterior.py")):
        print("Este programa no tiene una versión anterior.")
        return 1
    for a, b in (("programa.py", "programa.anterior.py"), ("ventana.json", "ventana.anterior.json"), ("ejemplos.json", "ejemplos.anterior.json")) + ((("interfaz.html", "interfaz.anterior.html"), ("ficha.json", "ficha.anterior.json")) if os.path.exists(os.path.join(d, "ficha.json")) else ()):
        pa, pb, t = os.path.join(d, a), os.path.join(d, b), os.path.join(d, "cambio.tmp")
        ha, hb = os.path.exists(pa), os.path.exists(pb)
        if ha:
            os.replace(pa, t)
        if hb:
            os.replace(pb, pa)
        if ha:
            os.replace(t, pb)
    pa, pv, t = os.path.join(d, "partes"), os.path.join(d, "partes.anterior"), os.path.join(d, "partes.tmp")
    if os.path.isdir(pa):
        os.replace(pa, t)
    if os.path.isdir(pv):
        os.replace(pv, pa)
    if os.path.isdir(t):
        os.replace(t, pv)
    cod, arch = leer(os.path.join(d, "programa.py")), archivos_guardados(nom)
    m = [l for l in leer(os.path.join(d, "tentaculo.manifest")).splitlines() if not l.startswith(("sha256=", "archivos=", "sha256_todo="))]
    m += [f"sha256={sha(cod)}"] + ([f"archivos={','.join(sorted(arch))}", f"sha256_todo={huella(cod, arch)}"] if arch else [])
    escribir(os.path.join(d, "tentaculo.manifest"), "\n".join(m) + "\n")
    auditar("programa_anterior", nom)
    print(f"Listo: volví a la versión anterior de «{nom}» (repetilo para deshacer).")
    return 0


AYUDA = """Banco de pruebas de OCTOPUS — todo queda en la carpeta OCTOPUS.
  Cualquier frase .................. orden para la IA (planea, pide permiso y ejecuta)
  creá un programa que ... ......... la IA escribe Python, lo prueba en la jaula y pide guardarlo
  mejorá NOMBRE: ... ............... cambia un programa; sumá «ejemplo: 15.000; 21 => $ 18.150»
  ejemplo NOMBRE: DATOS => RESULT .. agrega un ejemplo fijo (se prueba en cada mejora)
  ejemplos NOMBRE · probar NOMBRE .. ver los ejemplos · correrlos ahora
  programas · usar NOMBRE DATO; DATO · ver codigo NOMBRE · version anterior NOMBRE · borrar programa NOMBRE
  exportar [CARPETA] [con clave] · importar ARCHIVO.zip ... llevar la IA a un pendrive, disco, nube u OCTOPUS
  diagnostico · comandos · windows COMANDO (lista cerrada; los cambios piden sí) · cambios · deshacer [N] · escanear red
  clave gsk_... (guarda la clave de Groq, una sola vez) · cerebro auto|hp|local|groq · buscar hp · hp clave CLAVE · estado · registro · ayuda · salir
  haceme un control de stock / una lista / una calculadora / un excel con debe y haber ... sin internet y sin ninguna IA
  progreso (lo que aprendí practicando) · practicá · examen · practicar con internet · practicar no
  enciclopedia · bajar enciclopedia · enciclopedia TEMA ... Wikipedia y Python guardados acá
  bibliotecas (depósito offline: documentos, datos, seguridad, interfaz) · bibliotecas bajar GRUPO · bibliotecas instalar
  usar NOMBRE DATOS archivo=RUTA (para programas que leen un archivo tuyo)
  forma de hablar (lo que aprendí de cómo pedís) · olvidá la última · forma de hablar exportar (para entrenar la HP)"""


def preparar():
    global BRAIN, IA_ACTUAL
    for d in (RAIZ, BIBLIO, PROGRAMAS, LIB):
        os.makedirs(d, exist_ok=True)
    escribir(os.path.join(LIB, "_jaula.py"), RUNNER)
    octo_ar = None
    for p in (os.path.join(AQUI, "..", "py", "octo_ar.py"), os.path.join(AQUI, "fuente", "octo_ar.py")):
        if os.path.exists(p):
            octo_ar = leer(p)
            break
    if not octo_ar:
        sys.exit("Falta octo_ar.py (carpeta 'fuente' o el repo).")
    escribir(os.path.join(LIB, "octo_ar.py"), octo_ar)
    if not os.path.exists(ruta("octopus.txt")):
        escribir(ruta("octopus.txt"), "# Pegá acá tu clave de Groq (gsk_...) sola en un renglón, o ia_clave=gsk_...\n"
                                      "# llama_url=http://127.0.0.1:8080\n# cerebro=auto   (auto | hp | local | groq)\n")
    BRAIN = Cerebro()
    if octo_win.activo():                     # Windows real: textos de Windows en vez de los de Linux
        octo_win.iniciar(RAIZ, registrar)
        BRAIN.fmt_plan = octo_win.reglas_plan(BRAIN.fmt_plan)
        for a in BRAIN.catalogo:
            if a["nombre"] in octo_win.DESC:
                a["desc"] = octo_win.DESC[a["nombre"]]
    IA_ACTUAL = IA()
    IA_ACTUAL.elegir()


def por_base(t, si):
    """Listas, calculadoras, planillas, stock, cuentas y presupuestos: los arma y prueba octo_saber, sin que ninguna IA escriba código. False: no es de estos."""
    if len(t) > 900 or "en partes" in t:                # «en partes» es un programa largo a medida: ese lo escribe la IA
        return False
    c = IA_ACTUAL.elegir()
    pensar = cerebro_propio(c) if c in (1, 3) else None
    r = octo_saber.base(RAIZ, t, pensar, lambda x: emitir("fase", texto=x))
    if r is None or ("error" in r and c):              # con una IA conectada, que lo escriba ella
        return False
    if "toque" in r or "error" in r:
        print(r.get("toque") or r["error"])
        return True
    auditar("programa_base", t)
    return ofrecer(r, si)
def ofrecer(r, si):
    if si(octo_saber.propuesta(r) + " (si/no) ") != "si":
        print("Listo, no lo guardé.")
        return True
    print(octo_saber.base_guardar(RAIZ, r, PROGRAMAS)[1])
    return True


def cerebro_propio(c, cortar=None):
    return octo_saber.pensar_en(IA_ACTUAL.cfg.get("hp_url") if c == 3 else IA_ACTUAL.cfg["llama_url"], IA_ACTUAL.cfg.get("hp_clave", "") if c == 3 else "", cortar)


def practica(tl, si):
    """Los comandos de la práctica. False si no es uno de ellos."""
    poner = lambda q: octo_aprende.main(["poner", RAIZ, q])
    if tl in ("progreso", "práctica", "practica", "qué aprendiste", "que aprendiste", "¿qué aprendiste?"):
        print(octo_aprende.progreso(RAIZ, jaula_python))
    elif tl in ("practicar no", "dejá de practicar"):
        poner("practica-no")
        print("Listo: dejé de practicar. Lo que aprendí queda.")
    elif tl in ("practicar si", "practicar sí", "practicar siempre"):
        poner("practica-si")
        print("Listo: practico solo cuando la computadora está libre y enchufada.")
    elif re.match(r"arreglar \w+$", tl) and biblioteca_existe(nombre_limpio(tl.split()[1])):
        nom = nombre_limpio(tl.split()[1])
        if nom not in octo_aprende.propuestas(RAIZ):
            print("No tengo un arreglo listo para ese programa. Escribí: progreso")
        else:
            q = octo_saber.leer_json(ruta("biblioteca", nom, "propuesta.json"))
            if si(f"Hoy «{nom}» falla: {q['motivo']}\nLa versión nueva da bien todos tus ejemplos. ¿La pongo? (si/no) ") == "si":
                auditar("accion", f"arreglo {nom}")
                print(octo_aprende.aplicar(RAIZ, nom)[1])
    elif tl == "practicar sin internet":
        poner("red-no")
        print("Listo: ya no busco en internet por mi cuenta.")
    elif tl == "practicar con internet":
        if si("Cuando me trabe con un error de programación, y no esté en lo aprendido ni en la biblioteca, lo busco solo en internet. Sale nada más que el texto del error, sin tus datos ni tus programas. "
              "Lo que leo es información: igual lo pruebo todo en la jaula. ¿Me dejás? (si/no) ") == "si":
            poner("red-si")
            print("Listo.")
    elif tl in ("practicá", "practicar", "practicá ahora", "examen"):
        c = IA_ACTUAL.elegir()
        if c not in (1, 3):
            print("Para practicar necesito un cerebro propio (este equipo o la HP): con Groq no practico, para no gastarte el límite gratis.")
            return True
        P = cerebro_propio(c)
        if tl == "examen":
            emitir("fase", texto="Haciendo el examen, con y sin lo aprendido…")
            s, n, _ = octo_aprende.examen(RAIZ, P, jaula_python, False)
            k, n, _ = octo_aprende.examen(RAIZ, P, jaula_python, True)
            m = octo_aprende.Memoria(RAIZ)
            e = m.estado()
            e["examenes"] = (e["examenes"] + [{"fecha": time.strftime("%Y-%m-%d"), "sin": s, "con": k, "de": n}])[-50:]
            m.poner_estado(e)
            print(octo_aprende.progreso(RAIZ, jaula_python))
        else:
            ej, r, ok = octo_aprende.una(RAIZ, P, jaula_python, lambda x: emitir("fase", texto=x), _buscar_web)
            print(("Me salió" if ok else "No me salió, lo vuelvo a intentar otro día") + f": {ej['enunciado'].splitlines()[0]}" + (f"\nMe ayudó {', '.join(r['fuentes'])}." if r["fuentes"] else ""))
    else:
        return False
    return True


def practicar_siempre(ocupado):
    """En los ratos libres: enchufada, sin nadie usándola y sin un pedido en curso. Suelta el cerebro apenas el dueño pide algo."""
    ia = IA()
    time.sleep(600)
    while True:
        try:
            if ocupado.locked() or octo_aprende.libre(RAIZ) or ia.elegir() not in (1, 3):
                time.sleep(120)
                continue
            t0 = time.time()
            octo_aprende.una(RAIZ, cerebro_propio(ia.tipo, ocupado.locked), jaula_python, red=_buscar_web)
            time.sleep(min(900, max(60, 4 * (time.time() - t0))))
        except octo_saber.Interrumpido:
            time.sleep(300)
        except Exception as e:
            registrar("practica", "error", str(e))
            time.sleep(600)


def despachar(t, ag, si):
    """Un comando del dueño. Devuelve False para salir."""
    tl = t.lower()
    if tl in ("salir", "exit", "chau"):
        return False
    if tl == "ayuda":
        print(AYUDA)
    elif tl == "estado":
        c = IA_ACTUAL.elegir()
        print({1: "IA local lista.", 2: "IA externa (Groq) lista.", 3: f"IA de la HP lista ({IA_ACTUAL.cfg.get('hp_url')})."}.get(c, "Sin IA: ni llama-server ni clave de Groq. Escribí: clave gsk_TU_CLAVE"))
    elif tl.startswith("clave "):
        k = t.split(None, 1)[1].strip().strip('"\'')
        if not k.startswith("gsk_"):
            print("Esa no parece una clave de Groq: empieza con gsk_ (sacala de console.groq.com → API Keys).")
            return True
        lineas = [l for l in leer(ruta("octopus.txt")).splitlines() if not l.strip().startswith(("gsk_", "ia_clave"))]
        escribir(ruta("octopus.txt"), "\n".join([f"ia_clave={k}"] + lineas) + "\n")
        print("Clave guardada. " + {1: "Uso la IA local.", 2: "IA externa (Groq) lista."}.get(IA_ACTUAL.elegir(), "Pero no la puedo usar: ¿está bien copiada?"))
    elif tl in ("buscar hp", "hp buscar") or tl.startswith("hp clave "):
        if tl.startswith("hp clave "):
            guardar_config("hp_clave", t.split(None, 2)[2].strip().strip('"\''))
        print(buscar_hp())
    elif tl.startswith("cerebro "):
        modo = tl.split()[1]
        if modo == "hp" and len(t.split()) > 2:
            guardar_config("hp_clave", t.split()[2].strip('"\''))
        if modo == "hp" and not config().get("hp_url"):
            print(buscar_hp())
        if modo in ("auto", "local", "groq", "hp"):
            guardar_config("cerebro", modo)
            IA_ACTUAL.elegir()
            print(f"Cerebro: {modo} → ahora uso {IA_ACTUAL.nombre()}.")
        else:
            print("Usá: cerebro auto | hp | local | groq")
    elif tl == "registro":
        print(ejecutar("ver_registro", "")[1])
    elif tl in ("diagnostico", "diagnóstico"):
        print(ejecutar("linux_diagnostico", "")[1])
    elif tl.startswith("exportar"):
        resto = t[8:].strip()
        con = bool(re.match(r"con clave\b", resto, re.I))
        resto = re.sub(r"^con clave\s*", "", resto, flags=re.I)
        if con and si("La copia va a llevar tu clave de Groq: cualquiera que tenga el archivo la puede usar. ¿Sigo? (si/no) ") != "si":
            return True
        arch, n = exportar(resto, con)
        print(f"Copié la IA ({n} archivos: programas, ejemplos, recuerdos, notas, registro) en:\n{arch}\n"
              "Llevalo a un pendrive, otro disco o la nube. En otra PC: «importar RUTA_DEL_ZIP». En OCTOPUS va a OCTODATA/octopus.")
    elif tl.startswith("importar "):
        if si("Importar reemplaza lo que tiene la IA acá (lo de ahora queda guardado aparte). ¿Sigo? (si/no) ") == "si":
            print(importar(t[9:])[1])
    elif tl in ("enciclopedia", "biblioteca", "wikipedia"):
        print(octo_saber.lista(RAIZ))
    elif re.match(r"baj(ar|á|a) (la )?(enciclopedia|wikipedia)", tl):
        g = "grande" if re.search("grande|completa", tl) else "mini"
        if si(f"Bajo Wikipedia en español {'completa y sin fotos (1,1 GB)' if g == 'grande' else 'resumida (217 MB: los artículos más leídos, con su introducción)'} de la página de Kiwix, y compruebo su huella. "
              "Si se corta, sigue desde donde quedó. Después la busco siempre sin internet. ¿La bajo? (si/no) ") == "si":
            vez = [0]

            def av(q, a, b):
                if q != "bajando" or time.time() - vez[0] > 1:
                    vez[0] = time.time()
                    emitir("fase", texto={"bajando": f"Bajando la enciclopedia: {a >> 20} de {b >> 20} MB ({a * 100 // b if b else 0}%)", "esperando": "Se cortó internet: sigo cuando vuelva…"}.get(q, "Comprobando que haya llegado entera…"))
            print(octo_saber.bajar(RAIZ, g, av)[1])
    elif tl.startswith(("buscar en la biblioteca ", "buscá en la biblioteca ", "enciclopedia ")):
        print(ejecutar("buscar_biblioteca", re.sub(r"^(busc\S+ en la biblioteca|enciclopedia) ", "", t, flags=re.I))[1])
    elif tl == "comandos":
        print(ejecutar("linux_comandos", "")[1])
    elif tl == "cambios":
        print(ejecutar("linux_cambios", "")[1])
    elif re.match(r"deshacer( \d+)?$", tl):
        n = tl[9:].strip()
        if si(f"¿Deshago el cambio {n or '(el último)'}? (si/no) ") == "si":
            print(ejecutar("linux_deshacer", n)[1])
    elif tl in ("escanear red", "escaneá la red", "escanea la red"):
        if si("Escaneo tu red privada (equipos, nombres y puertos; solo miro y queda registrado). ¿Sigo? (si/no) ") == "si":
            print(ejecutar("escanear_red", "")[1])
    elif tl.startswith("windows ") and octo_win.activo():
        cmd = t[8:].strip()
        a = octo_win.analizar(cmd)
        if "error" in a:
            print(a["error"])
        elif a["tipo"] == "mirar":
            print(ejecutar("linux_ver", cmd)[1])
        else:
            chq = octo_win.chequeo("linux_cambiar", cmd)
            if chq:
                print(chq)
            elif si(f"Cambio: {cmd}\n{octo_win.explicar(cmd)}\n¿Lo hago? (si/no) ") == "si":
                registrar("dueño", "windows", cmd)
                print(ejecutar("linux_cambiar", cmd)[1])
    elif tl == "programas":
        print(ejecutar("ver_biblioteca", "")[1])
    elif tl.startswith("interfaz ") or tl.startswith("ventana para "):
        nom, _, como = t.split(None, 2 if tl.startswith("ventana") else 1)[-1].partition(":")
        nom = nombre_limpio(nom.strip())
        if not biblioteca_existe(nom):
            print(f"No tengo ningún programa «{nom}». Escribí programas para ver los que hay.")
        elif ag.ia.elegir():
            ag.crear_interfaz(nom, como.strip() or "simple y clara")
        else:
            print("Para diseñar la ventana hace falta una IA (la HP, llama-server o la clave de Groq).")
    elif tl.startswith("forma de hablar") or tl in ("olvidá la última", "olvida la ultima", "olvidá la ultima", "eso no era"):
        print(forma_comando(t))
    elif tl == "bibliotecas" or tl.startswith("bibliotecas "):
        print(bibliotecas(t.strip()))
    elif tl.startswith("usar "):
        usar(t[5:])
    elif re.match(r"ver c[oó]digo ", tl):
        nom = nombre_limpio(t.split(None, 2)[2])
        if not biblioteca_existe(nom):
            print("No tengo ese programa.")
        else:
            for arch, cod in [("programa.py", leer(ruta("biblioteca", nom, "programa.py")))] + list(archivos_guardados(nom).items()):
                _print(f"# --- {arch}\n{cod}")
                emitir("codigo", codigo=cod, nombre=nom, archivo=arch, intento=1, renglones=cod.count("\n") + 1, guardado=True)
    elif re.match(r"versi[oó]n anterior ", tl):
        anterior(nombre_limpio(t.split(None, 2)[2]))
    elif tl.startswith("borrar programa "):
        nom = nombre_limpio(t[16:])
        if si(f"¿Saco «{nom}» de la biblioteca? Queda en la papelera. (si/no) ") == "si":
            print(ejecutar("borrar_tentaculo", nom)[1])
    elif re.match(r"ejemplos? \w+\s*:", tl) and ("=>" in t or "->" in t or "→" in t):
        nom = nombre_limpio(re.match(r"ejemplos? (\w+)", tl).group(1))
        if not biblioteca_existe(nom):
            print("No tengo ese programa.")
            return True
        nuevos = ejemplos_de_texto("ejemplo: " + t.split(":", 1)[1])
        ej = ejemplos_guardados(nom) + [{"entrada": a, "espera": b} for a, b in nuevos]
        escribir(ruta("biblioteca", nom, "ejemplos.json"), json.dumps(ej, ensure_ascii=False, indent=1))
        fallas, inf = correr_ejemplos(leer(ruta("biblioteca", nom, "programa.py")), ventana_guardada(nom) or {"campos": []}, ej, archivos_guardados(nom))
        print(inf + ("\nLos que dan MAL se van a corregir en la próxima mejora: decí «mejorá " + nom + ": que cumpla los ejemplos»." if fallas else "\nTodos dan bien."))
    elif re.match(r"(ejemplos|probar) \w+$", tl):
        nom = nombre_limpio(tl.split()[1])
        ej = ejemplos_guardados(nom)
        if not ej:
            print("Ese programa no tiene ejemplos. Sumá uno: ejemplo " + nom + ": 15.000; 21 => $ 18.150")
        else:
            print(correr_ejemplos(leer(ruta("biblioteca", nom, "programa.py")), ventana_guardada(nom) or {"campos": []}, ej, archivos_guardados(nom))[1])
    elif practica(tl, si) or por_base(t, si):
        pass
    elif re.match(r"^(cre|hac|arm|escrib|program)\w*\s+(me\s+)?(un|una)\s+(programa|herramienta|calculadora|script|app)", tl) or \
            re.match(r"^(mejor|modific|cambi|correg|arregl)\w*\s+(el\s+programa\s+)?\w+", tl) and ag._programa_nombrado(tl):
        ag.crear(t)
    elif octo_saber.es_pregunta(t) and IA_ACTUAL.elegir() in (0, 1) and (r := octo_saber.leible(octo_saber.buscar(RAIZ, t, 1100), 1)):
        print(r)                                 # un dato: sale de la biblioteca, no de la memoria de un cerebro chico
    else:
        ag.orden(t)
    return True


# ---------------------------------------------------------------- llevar la IA a otro lado (pendrive, disco, nube, OCTOPUS)
_EXPORTA = (os.path.join("bibliotecas", "ruedas"), os.path.join("bibliotecas", "catalogo.json"), "biblioteca", "Programas", "notas.txt", "recuerdos.txt", "registro.log", "config.txt", "red", "cambios", "charla_ia.txt", "forma_de_hablar.jsonl", "aprendido")


def exportar(destino="", con_clave=False):
    """Un ZIP con lo que la IA aprendió. Mismo formato que OCTODATA/octopus, con manifiesto y huella de cada archivo."""
    import zipfile
    destino = os.path.abspath(os.path.expanduser(destino.strip().strip('"'))) if destino.strip() else os.path.join(AQUI, "copias")
    os.makedirs(destino, exist_ok=True)
    arch = os.path.join(destino, f"octopus-ia-{datetime.now():%Y%m%d-%H%M}.zip")
    man, n = {"formato": "octopus.ia/1", "origen": f"banco {VERSION} {platform.system()}", "fecha": f"{datetime.now():%Y-%m-%d %H:%M}",
              "con_clave": con_clave, "archivos": {}}, 0
    with zipfile.ZipFile(arch, "w", zipfile.ZIP_DEFLATED) as z:
        for base in _EXPORTA + (("octopus.txt",) if con_clave else ()):
            p0 = ruta(base)
            pp = [p0] if os.path.isfile(p0) else [os.path.join(d, f) for d, _, fs in os.walk(p0) for f in fs] if os.path.isdir(p0) else []
            for p in pp:
                rel = os.path.relpath(p, RAIZ).replace(os.sep, "/")
                if rel.endswith(".tmp") or "/.papelera/" in rel:
                    continue
                datos = open(p, "rb").read()
                if rel == "config.txt" and not con_clave:          # la clave de la HP tampoco viaja
                    datos = b"".join(l for l in datos.splitlines(True) if not l.startswith((b"hp_clave=", b"ia_clave=")))
                man["archivos"][rel] = hashlib.sha256(datos).hexdigest()
                z.writestr("octopus/" + rel, datos)
                n += 1
        z.writestr("octopus/ia.manifest.json", json.dumps(man, ensure_ascii=False, indent=1))
    registrar("banco", "exportar", f"{arch} {n} archivos{' con clave' if con_clave else ''}")
    return arch, n


def importar(archivo):
    """Trae una copia: comprueba cada huella, guarda lo que había en OCTOPUS/.anterior-FECHA y recién ahí reemplaza."""
    import zipfile
    archivo = os.path.abspath(os.path.expanduser(archivo.strip().strip('"')))
    if not os.path.isfile(archivo):
        return 1, "No encuentro ese archivo."
    with zipfile.ZipFile(archivo) as z:
        try:
            man = json.loads(z.read("octopus/ia.manifest.json"))
        except (KeyError, ValueError):
            return 1, "Ese ZIP no es una copia de la IA de OCTOPUS (falta ia.manifest.json)."
        if man.get("formato") != "octopus.ia/1":
            return 1, f"Formato desconocido: {man.get('formato')}"
        datos = {}
        for rel, h in man["archivos"].items():
            if rel.startswith(("/", "\\")) or ".." in rel.replace("\\", "/").split("/") or ":" in rel or \
                    rel.split("/")[0] not in {b.split(os.sep)[0] for b in _EXPORTA} | {"octopus.txt"}:
                return 1, f"Archivo sospechoso en la copia: {rel}. No importo nada."
            b = z.read("octopus/" + rel)
            if hashlib.sha256(b).hexdigest() != h:
                return 1, f"La copia está dañada ({rel} no coincide con su huella). No importo nada."
            datos[rel] = b
    viejo = ruta(f".anterior-{datetime.now():%Y%m%d-%H%M%S}")
    os.makedirs(viejo)
    for base in _EXPORTA + (("octopus.txt",) if "octopus.txt" in datos else ()):
        if os.path.exists(ruta(base)):
            shutil.move(ruta(base), os.path.join(viejo, base))
    for rel, b in datos.items():
        p = ruta(*rel.split("/"))
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, "wb") as f:
            f.write(b)
    registrar("banco", "importar", f"{archivo} {len(datos)} archivos (lo anterior en {os.path.basename(viejo)})")
    return 0, (f"Importé {len(datos)} archivos de {man.get('origen')} ({man.get('fecha')}). Lo que había quedó en OCTOPUS\\{os.path.basename(viejo)}."
               + ("" if man.get("con_clave") else " La clave de la IA no viaja en la copia: si hace falta, «clave gsk_…»."))


def _respuesta_si(r):
    r = r.strip()
    rl = r.lower()
    return "si" if rl in ("si", "sí", "s", "dale", "ok") else "no" if rl in ("no", "n") else "ver codigo" if rl in ("ver codigo", "ver código") else r


def main():
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
        sys.stdin.reconfigure(encoding="utf-8", errors="replace")
    preparar()
    if "--web" in sys.argv:
        return web()
    guion = [l.rstrip("\n") for l in open(sys.argv[2], encoding="utf-8")] if len(sys.argv) > 2 and sys.argv[1] == "--guion" else None

    def entrada(txt):
        if guion is not None:
            if not guion:
                raise EOFError
            r = guion.pop(0)
            print(txt + r)
            return r
        return input(txt)

    si = lambda txt: _respuesta_si(entrada(txt))
    ag = Agente(IA_ACTUAL, si)
    print(f"OCTOPUS banco {VERSION} · cerebro: {IA_ACTUAL.nombre()} · {len(BRAIN.catalogo)} acciones leídas de octo-agent · carpeta: {RAIZ}")
    print("Escribí «ayuda» para ver los comandos. Para la pantalla nueva: iniciar.cmd (o octo-banco.py --web).")
    while True:
        try:
            t = entrada("\nvos> ").strip()
        except (EOFError, KeyboardInterrupt):
            print()
            break
        if not t:
            continue
        try:
            if not despachar(t, ag, si):
                break
        except Exception as e:
            print(f"[banco] error: {e}")
            registrar("banco", "error", str(e))


# ---------------------------------------------------------------- pantalla web (127.0.0.1, con token)
def web():
    import secrets, threading, queue, webbrowser
    from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
    global OYENTE
    token, eventos, cond = secrets.token_hex(16), [], threading.Condition()
    respuestas, ocupado = queue.Queue(), threading.Lock()
    puerto = int(config().get("web_puerto", "7080"))

    def oyente(tipo, d):
        with cond:
            eventos.append({"n": len(eventos), "tipo": tipo, **d})
            if len(eventos) > 3000:
                del eventos[:1000]
                for i, e in enumerate(eventos):
                    e["n"] = i
            cond.notify_all()
    OYENTE = oyente

    def si(txt):
        while not respuestas.empty():
            respuestas.get_nowait()
        emitir("pregunta", texto=txt.strip())
        r = respuestas.get()
        emitir("respondido", texto=r)
        return _respuesta_si(r)

    ag = Agente(IA_ACTUAL, si)

    def trabajar(t):
        try:
            emitir("inicio", texto=t)
            despachar(t, ag, si)
        except Exception as e:
            print(f"[banco] error: {e}")
            registrar("banco", "error", str(e))
        finally:
            emitir("fin")
            ocupado.release()

    def programas():
        r = []
        for n, d, v in biblioteca_listar():
            r.append({"id": n, "descripcion": d, "version": v, "ventana": ventana_guardada(n) or {"titulo": n, "icono": "⌘", "campos": []},
                      "ejemplos": len(ejemplos_guardados(n)), "anterior": os.path.exists(ruta("biblioteca", n, "programa.anterior.py")),
                      "interfaz": os.path.exists(ruta("biblioteca", n, "interfaz.html"))})
        return r

    class H(BaseHTTPRequestHandler):
        def log_message(self, *a):
            pass

        def _ok_host(self):
            return self.headers.get("Host", "") in (f"127.0.0.1:{puerto}", f"localhost:{puerto}")

        def _json(self, cod, obj):
            b = json.dumps(obj, ensure_ascii=False).encode("utf-8")
            self.send_response(cod)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Length", str(len(b)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(b)

        def do_GET(self):
            if not self._ok_host():
                return self._json(403, {"error": "host"})
            u = urllib.parse.urlparse(self.path)
            if u.path == "/":
                html = leer(os.path.join(AQUI, "ui.html")).replace("__TOKEN__", token).replace("__VERSION__", VERSION)
                b = html.encode("utf-8")
                self.send_response(200)
                self.send_header("Content-Type", "text/html; charset=utf-8")
                self.send_header("Content-Length", str(len(b)))
                self.send_header("Content-Security-Policy", "default-src 'self'; img-src 'self' data:; style-src 'self'; script-src 'self'; connect-src 'self'")
                self.end_headers()
                self.wfile.write(b)
            elif u.path in ("/ui.css", "/ui.js", "/tabla.js", "/octo-vivo.js", "/octo-fotos.js", "/logo.svg", "/mascota.svg"):
                b = leer(os.path.join(AQUI, u.path[1:])).encode("utf-8")
                self.send_response(200)
                self.send_header("Content-Type", ("text/css" if u.path.endswith("css") else "image/svg+xml" if u.path.endswith("svg") else "text/javascript") + "; charset=utf-8")
                self.send_header("Content-Length", str(len(b)))
                self.send_header("Cache-Control", "no-store")
                self.end_headers()
                self.wfile.write(b)
            elif u.path.startswith("/app/"):                 # la ventana propia: sin token (la abre un iframe), aislada por CSP sandbox
                nom = nombre_limpio(u.path[5:])
                pag = leer(ruta("biblioteca", nom, "interfaz.html")) if biblioteca_existe(nom) else ""
                if not pag:
                    return self._json(404, {})
                pag = re.sub(r"(<head[^>]*>)", lambda m: m.group(1) + PUENTE_INTERFAZ, pag, 1, re.I) if re.search(r"<head", pag, re.I) else PUENTE_INTERFAZ + pag
                b = pag.encode("utf-8")
                self.send_response(200)
                self.send_header("Content-Type", "text/html; charset=utf-8")
                self.send_header("Content-Length", str(len(b)))
                self.send_header("Content-Security-Policy", CSP_INTERFAZ)
                self.send_header("X-Content-Type-Options", "nosniff")
                self.send_header("Cache-Control", "no-store")
                self.end_headers()
                self.wfile.write(b)
            elif self.headers.get("X-Octo-Token") != token:
                self._json(403, {"error": "token"})
            elif u.path == "/eventos":
                desde = int(urllib.parse.parse_qs(u.query).get("desde", ["0"])[0])
                with cond:
                    if desde >= len(eventos) or (eventos and eventos[0]["n"] > desde):
                        cond.wait(timeout=20)
                    nuevos = [e for e in eventos if e["n"] >= desde]
                self._json(200, {"eventos": nuevos, "total": len(eventos), "ocupado": ocupado.locked()})
            elif u.path == "/estado":
                IA_ACTUAL.elegir()
                self._json(200, {"cerebro": IA_ACTUAL.nombre(), "version": VERSION, "carpeta": RAIZ, "acciones": len(BRAIN.catalogo), "programas": programas()})
            else:
                self._json(404, {})

        def do_POST(self):
            if not self._ok_host() or self.headers.get("X-Octo-Token") != token:
                return self._json(403, {"error": "token"})
            try:
                d = json.loads(self.rfile.read(min(int(self.headers.get("Content-Length", 0)), 4000000)) or b"{}")
            except ValueError:
                return self._json(400, {})
            t = str(d.get("texto", "")).strip()
            if self.path == "/orden":
                if not t:
                    return self._json(400, {})
                if not ocupado.acquire(blocking=False):
                    return self._json(409, {"error": "Estoy trabajando: esperá que termine."})
                threading.Thread(target=trabajar, args=(t,), daemon=True).start()
                self._json(200, {"ok": True})
            elif self.path == "/respuesta":
                respuestas.put(t)
                self._json(200, {"ok": True})
            elif self.path in ("/app/datos", "/app/excel"):     # programas base: cada uno guarda y lee solo lo suyo; el Excel ya lo aprobó el dueño
                nom = nombre_limpio(str(d.get("nombre", "")))
                if not os.path.exists(ruta("biblioteca", nom, "ficha.json")):
                    return self._json(404, {})
                if self.path == "/app/excel":
                    rc, o = octo_saber.guardar_excel(str(d.get("datos", "")), PROGRAMAS)
                    self._json(200, {"ok": not rc, "salida": os.path.basename(o) if not rc else o})
                elif "datos" in d:
                    escribir(ruta("biblioteca", nom, "datos.json"), str(d["datos"]))
                    self._json(200, {"ok": True})
                else:
                    self._json(200, {"ok": True, "salida": leer(ruta("biblioteca", nom, "datos.json"))})
            elif self.path == "/app/usar":                    # lo que pide la ventana propia: solo correr SU programa
                nom = nombre_limpio(str(d.get("nombre", "")))
                if not os.path.exists(ruta("biblioteca", nom, "interfaz.html")):
                    return self._json(404, {})
                v = ventana_guardada(nom)
                datos = "; ".join(str(x).replace(";", ",")[:300] for x in (d.get("datos") or [])[:20])
                ent = entrada_json(v, datos_de_texto(v, datos)) if v else datos
                rc, out = ejecutar("correr_tentaculo", f"{nom}: {ent}")
                auditar("programa_fallo" if rc else "programa_usado", f"{nom} (ventana)")
                self._json(200, {"ok": not rc, "salida": out.replace("[el tentáculo terminó con código 2]", "").rstrip()[:8000]})
            else:
                self._json(404, {})

    threading.Thread(target=practicar_siempre, args=(ocupado,), daemon=True).start()
    srv = ThreadingHTTPServer(("127.0.0.1", puerto), H)
    url = f"http://127.0.0.1:{puerto}/"
    _print(f"OCTOPUS banco {VERSION} · pantalla en {url} · cerebro: {IA_ACTUAL.nombre()} · cerrá esta ventana para apagarlo")
    if "--sin-navegador" not in sys.argv:
        threading.Timer(0.8, lambda: webbrowser.open(url)).start()
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass


BRAIN = None
IA_ACTUAL = None

if __name__ == "__main__":
    main()
