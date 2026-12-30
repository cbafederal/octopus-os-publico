#!/usr/bin/env python3
"""Pruebas de octo-mcp (puerta MCP). Uso: python3 prueba_mcp.py RUTA/octo-mcp [socket]
Corre en la PC de desarrollo como root (usa /run/octopus) o dentro de OCTOPUS.
Contesta los pedidos de permiso como lo haría octo-shell (archivos .si / .no)."""
import json, os, socket, subprocess, sys, threading, time, glob

BIN = sys.argv[1]
PEND = "/run/octopus/mcp/pendientes"
ok = fallas = 0
avisos = []          # notificaciones del servidor (sin id)
vio_codigo = []      # si el dueño tuvo el programa a la vista al contestar
pedidos = []         # texto de cada pedido de permiso


def chequear(nombre, cond, extra=""):
    global ok, fallas
    if cond:
        ok += 1; print(f"  OK    {nombre}")
    else:
        fallas += 1; print(f"  FALLA {nombre} {extra}")


def contestar(respuesta, demora=0.5, alterar=False):
    """Simula al dueño: espera el próximo pedido y lo contesta. alterar: alguien cambia el programa antes del sí."""
    def h():
        for _ in range(50):
            p = glob.glob(PEND + "/*.pedido")
            if p:
                time.sleep(demora)
                vio_codigo.append(os.path.exists(p[0][:-7] + ".codigo"))
                pedidos.append(open(p[0]).read())
                if alterar:
                    open(p[0][:-7] + ".codigo", "a").write("\nimport os  # agregado a escondidas\n")
                open(p[0][:-7] + "." + respuesta, "w").close()
                return
            time.sleep(0.1)
    threading.Thread(target=h, daemon=True).start()


class Sesion:
    def __init__(self, env=None):
        self.p = subprocess.Popen([BIN], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True,
                                  env={**os.environ, **(env or {})})
        self.n = 0

    def crudo(self, linea):
        self.p.stdin.write(linea + "\n"); self.p.stdin.flush()
        while True:
            m = json.loads(self.p.stdout.readline())
            if "id" in m or "method" not in m:
                return m
            avisos.append(m["method"])

    def pedir(self, metodo, params=None):
        self.n += 1
        m = {"jsonrpc": "2.0", "id": self.n, "method": metodo}
        if params is not None:
            m["params"] = params
        return self.crudo(json.dumps(m))

    def avisar(self, metodo):
        self.p.stdin.write(json.dumps({"jsonrpc": "2.0", "method": metodo}) + "\n"); self.p.stdin.flush()

    def llamar(self, nombre, args=None):
        return self.pedir("tools/call", {"name": nombre, "arguments": args or {}})

    def cerrar(self):
        self.p.stdin.close(); self.p.wait(5)


INIT = {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "prueba-claude", "version": "1"}}

print("octo-mcp por stdio")
s = Sesion({"OCTO_MCP_ESPERA": "3"})
r = s.pedir("initialize", INIT)["result"]
chequear("initialize negocia 2025-06-18", r["protocolVersion"] == "2025-06-18")
chequear("serverInfo octopus-os", r["serverInfo"]["name"] == "octopus-os")
chequear("anuncia tools", "tools" in r["capabilities"])
s.avisar("notifications/initialized")
chequear("ping", s.pedir("ping")["result"] == {})

t = s.pedir("tools/list")["result"]["tools"]
nombres = {x["name"] for x in t}
chequear("publica 25 herramientas", len(t) == 26, str(len(t)))
chequear("'apagar' (prohibido) no se publica", "apagar" not in nombres)
chequear("buscar_web marcada [pide permiso]", any(x["name"] == "buscar_web" and "[pide permiso]" in x["description"] for x in t))
chequear("guardar_nota exige 'dato'", any(x["name"] == "guardar_nota" and x["inputSchema"].get("required") == ["dato"] for x in t))

r = s.llamar("ver_memoria")["result"]
chequear("ver_memoria (libre) responde", not r["isError"] and "RAM total" in r["content"][0]["text"], str(r))
r = s.llamar("guardar_nota", {"dato": "nota de prueba MCP"})["result"]
chequear("guardar_nota (libre) guarda", not r["isError"] and "nota de prueba MCP" in r["content"][0]["text"], str(r))
r = s.llamar("guardar_nota")["result"]
chequear("guardar_nota sin dato -> isError", r["isError"])

# terminal con broker (octo-linux, aporte 12)
import glob
r = s.llamar("linux_ver", {"dato": "cat /proc/version"})["result"]
chequear("linux_ver: comando que solo mira corre", not r["isError"] and "Linux" in r["content"][0]["text"], str(r)[:200])
antes = set(glob.glob("/run/octopus/mcp/pendientes/*"))
for cmd in ["rm -rf /", "lspci; reboot", "cat /etc/shadow", "mkfs.ext4 /dev/sda", "sh -c id", "cat /proc/../etc/shadow"]:
    r = s.llamar("linux_ver", {"dato": cmd})["result"]
    chequear("linux_ver rechaza: " + cmd, r["isError"] and "PROHIBIDO" in r["content"][0]["text"], str(r)[:160])
for cmd in ["rm -rf /", "octo-instalar", "grub-install /dev/sda", "apk add `id`"]:
    r = s.llamar("linux_cambiar", {"dato": cmd})["result"]
    chequear("linux_cambiar rechaza sin molestar al dueño: " + cmd, r["isError"] and "PROHIBIDO" in r["content"][0]["text"], str(r)[:160])
r = s.llamar("linux_cambiar", {"dato": "lspci"})["result"]
chequear("linux_cambiar con un comando que solo mira -> usar linux_ver", r["isError"] and "linux_ver" in r["content"][0]["text"])
r = s.llamar("linux_ver", {"dato": "apk add nano"})["result"]
chequear("linux_ver con un comando que cambia -> usar linux_cambiar", r["isError"] and "linux_cambiar" in r["content"][0]["text"])
chequear("ningún pedido de permiso por comandos prohibidos", set(glob.glob("/run/octopus/mcp/pendientes/*")) == antes)
r = s.llamar("ver_capacidades")["result"]
try: m = json.loads(r["content"][0]["text"])
except Exception: m = {}
chequear("ver_capacidades: manifiesto octopus.nodo/1 con capacidades", m.get("contrato") == "octopus.nodo/1" and len(m.get("capacidades", [])) > 10, str(r)[:200])
r = s.llamar("linux_diagnostico")["result"]
chequear("linux_diagnostico responde", not r["isError"] and "DIAGNÓSTICO" in r["content"][0]["text"])

e = s.llamar("apagar").get("error", {})
chequear("apagar -> error -32602", e.get("code") == -32602)
e = s.llamar("borrar_todo").get("error", {})
chequear("herramienta inventada -> error -32602", e.get("code") == -32602)
chequear("método desconocido -> -32601", s.pedir("resources/list").get("error", {}).get("code") == -32601)
chequear("JSON roto -> -32700", s.crudo("{roto").get("error", {}).get("code") == -32700)

contestar("no")
r = s.llamar("buscar_web", {"dato": "clima córdoba"})["result"]
chequear("buscar_web: el dueño dice NO -> no se hace", r["isError"] and "dijo que no" in r["content"][0]["text"], str(r))
contestar("si")
r = s.llamar("avisar_celular", {"dato": "hola desde MCP"})["result"]
txt = r["content"][0]["text"]
chequear("avisar_celular: el dueño dice SÍ -> se ejecuta", "dijo que no" not in txt and "no contestó" not in txt, txt)
r = s.llamar("escanear_red")["result"]
chequear("escanear_red: nadie contesta -> vence y no se hace", r["isError"] and "no contestó" in r["content"][0]["text"], str(r))
chequear("no quedan pedidos colgados", not glob.glob(PEND + "/*"))

print("tentáculo Python (jaula + biblioteca)")
herr = {x["name"]: x for x in t}
chequear("probar_python exige 'codigo'", herr["probar_python"]["inputSchema"].get("required") == ["codigo"])
chequear("guardar_tentaculo exige codigo y dato, pide permiso",
         herr["guardar_tentaculo"]["inputSchema"].get("required") == ["codigo", "dato"] and "[pide permiso]" in herr["guardar_tentaculo"]["description"])
IVA = "import sys\nx = float(sys.stdin.read() or 0)\nprint(round(x * 1.21, 2))\n"
r = s.llamar("probar_python", {"codigo": IVA, "dato": "100"})["result"]
chequear("probar_python corre y devuelve lo impreso", not r["isError"] and r["content"][0]["text"].strip() == "121.0", str(r))
r = s.llamar("probar_python", {"codigo": "import socket\nsocket.create_connection(('1.1.1.1', 80), timeout=2)"})["result"]
chequear("probar_python: sin red, devuelve el error", r["isError"] and "Error" in r["content"][0]["text"], str(r))
r = s.llamar("probar_python", {"codigo": "print(open('/run/octopus/registro.log').read())"})["result"]
chequear("probar_python: no ve el registro del sistema", r["isError"] and "FileNotFoundError" in r["content"][0]["text"], str(r))
r = s.llamar("probar_python", {})["result"]
chequear("probar_python sin codigo -> isError", r["isError"])
r = s.llamar("guardar_tentaculo", {"codigo": "print(1", "dato": "roto: no anda"})["result"]
chequear("guardar con error de sintaxis: ni le pregunta al dueño", r["isError"] and "tiene errores" in r["content"][0]["text"] and not glob.glob(PEND + "/*"), str(r))
r = s.llamar("guardar_tentaculo", {"codigo": IVA, "dato": "Mal Nombre!: algo"})["result"]
chequear("guardar con nombre inválido -> isError", r["isError"] and "nombre inválido" in r["content"][0]["text"], str(r))
contestar("no")
r = s.llamar("guardar_tentaculo", {"codigo": IVA, "dato": "iva: suma el 21% de IVA al número que le pasás"})["result"]
chequear("guardar: el dueño dice NO -> no se guarda", r["isError"] and "dijo que no" in r["content"][0]["text"], str(r))
chequear("el dueño tuvo el programa a la vista", vio_codigo[-1] is True and not any(vio_codigo[:-1]), str(vio_codigo))
chequear("el pedido trae huella, renglones y tamaño", "sha256=" in pedidos[-1] and "renglones=3" in pedidos[-1], pedidos[-1])
contestar("si", alterar=True)
r = s.llamar("guardar_tentaculo", {"codigo": IVA, "dato": "iva: suma el 21% de IVA al número que le pasás"})["result"]
chequear("si el programa cambia después de mostrarlo, no se guarda", r["isError"], str(r))
chequear("biblioteca vacía", "vacía" in s.llamar("ver_biblioteca")["result"]["content"][0]["text"])
contestar("si")
r = s.llamar("guardar_tentaculo", {"codigo": IVA, "dato": "iva: suma el 21% de IVA al número que le pasás"})["result"]
chequear("guardar: el dueño dice SÍ -> se guarda v1", not r["isError"] and "versión 1" in r["content"][0]["text"], str(r))
t2 = {x["name"]: x for x in s.pedir("tools/list")["result"]["tools"]}
chequear("avisa que cambió la lista de herramientas", "notifications/tools/list_changed" in avisos, str(avisos))
chequear("se publica como py_iva", "py_iva" in t2 and "21% de IVA" in t2["py_iva"]["description"], str(list(t2)))
r = s.llamar("py_iva", {"dato": "200"})["result"]
chequear("py_iva funciona", not r["isError"] and r["content"][0]["text"].strip() == "242.0", str(r))
r = s.llamar("correr_tentaculo", {"dato": "iva: 10"})["result"]
chequear("correr_tentaculo 'iva: 10'", not r["isError"] and r["content"][0]["text"].strip() == "12.1", str(r))
contestar("si")
r = s.llamar("guardar_tentaculo", {"codigo": IVA.replace("1.21", "1.105"), "dato": "iva: suma el 10,5% de IVA"})["result"]
chequear("versión 2 con respaldo de la anterior", not r["isError"] and "versión 2" in r["content"][0]["text"] and "respaldo" in r["content"][0]["text"], str(r))
chequear("py_iva usa la versión nueva", s.llamar("py_iva", {"dato": "100"})["result"]["content"][0]["text"].strip() == "110.5")
chequear("ver_biblioteca la lista", "iva (v2)" in s.llamar("ver_biblioteca")["result"]["content"][0]["text"])
e = s.llamar("py_noexiste").get("error", {})
chequear("py_ inventado -> error -32602", e.get("code") == -32602)
contestar("si")
r = s.llamar("borrar_tentaculo", {"dato": "iva"})["result"]
chequear("borrar_tentaculo (con permiso) -> a la papelera", not r["isError"] and "papelera" in r["content"][0]["text"], str(r))
chequear("py_iva ya no se publica", "py_iva" not in {x["name"] for x in s.pedir("tools/list")["result"]["tools"]})
chequear("no quedan pedidos ni programas colgados", not glob.glob(PEND + "/*") and not glob.glob("/run/octopus/py-*.py"))
r = s.crudo(json.dumps({"jsonrpc": "2.0", "id": 99, "method": "ping", "params": {"x": "a" * (2 << 20)}}))
chequear("mensaje de 2 MB -> rechazado", r.get("error", {}).get("code") == -32600, str(r)[:200])
chequear("la sesión sigue viva después", s.pedir("ping")["result"] == {})
s.cerrar()

reg = open("/run/octopus/registro.log").read()
chequear("registro con nombre de la IA", "mcp.accion\tprueba-claude: ver_memoria ok" in reg)
chequear("registro de permiso denegado", "mcp.denegado\tprueba-claude: buscar_web" in reg)
chequear("registro de rechazo", "mcp.rechazado\tprueba-claude: apagar" in reg)
chequear("registro de la jaula", "python.probar" in reg and "python.revisar" in reg)
chequear("registro con la huella del código aprobado", "mcp.permitido\tprueba-claude: guardar_tentaculo sha256=" in reg)
chequear("registro del código alterado", "mcp.codigo_alterado" in reg)

if len(sys.argv) > 2:
    print("octo-mcp por socket")
    c = socket.socket(socket.AF_UNIX); c.connect(sys.argv[2]); f = c.makefile("rw")
    f.write(json.dumps({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {**INIT, "clientInfo": {"name": "por-socket"}}}) + "\n")
    f.write(json.dumps({"jsonrpc": "2.0", "id": 2, "method": "tools/call", "params": {"name": "ver_memoria", "arguments": {}}}) + "\n"); f.flush()
    a, b = json.loads(f.readline()), json.loads(f.readline())
    chequear("socket: initialize", a["result"]["serverInfo"]["name"] == "octopus-os")
    chequear("socket: ver_memoria", "RAM total" in b["result"]["content"][0]["text"])
    chequear("socket: permisos 0600", oct(os.stat(sys.argv[2]).st_mode & 0o777) == "0o600")
    c2 = socket.socket(socket.AF_UNIX); c2.connect(sys.argv[2]); time.sleep(0.3)
    c3 = socket.socket(socket.AF_UNIX); c3.connect(sys.argv[2]); c3.settimeout(3)
    chequear("socket: tope de sesiones (2)", b"demasiadas sesiones" in c3.recv(500))
    c3.close(); c.close()
    c2.settimeout(8); t0 = time.time()
    chequear("socket: sesión callada se cierra sola", c2.recv(100) == b"" and time.time() - t0 < 7)
    c2.close()

print(f"\n{ok} OK, {fallas} fallas")
sys.exit(1 if fallas else 0)
