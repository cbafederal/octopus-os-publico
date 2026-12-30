#!/usr/bin/env python3
"""Pruebas de la puerta SSH de OCTOPUS (octo-ssh + dropbear + octo-mcp puente).
Uso: python3 prueba_ssh.py CARPETA   (la arma tests/ssh/run.sh; en la imagen la usa tests/qemu-ssh).
Variables: SSH_HOST (127.0.0.1), SSH_PUERTO (2222), SOLO_CLIENTE=1 si el servidor corre en otra máquina (QEMU)."""
import glob, json, os, socket, subprocess, sys, threading, time

T = sys.argv[1]
HOST = os.environ.get("SSH_HOST", "127.0.0.1")
PUERTO = os.environ.get("SSH_PUERTO", "2222")
SOLO_CLIENTE = os.environ.get("SOLO_CLIENTE") == "1"
PEND = "/run/octopus/mcp/pendientes"
ENV = {**os.environ, "OCTO_SSH_DROPBEAR": f"{T}/bin/dropbearmulti", "OCTO_SSH_PUERTO": PUERTO,
       "OCTO_SSH_DATOS": f"{T}/datos", "OCTO_SSH_RAIZ": f"{T}/raiz", "OCTO_MCP_ESPERA": "5"}
ok = fallas = 0


def chequear(nombre, cond, extra=""):
    global ok, fallas
    if cond:
        ok += 1; print(f"  OK    {nombre}")
    else:
        fallas += 1; print(f"  FALLA {nombre} {extra}")


def octo_ssh(*args, env=None):
    r = subprocess.run([f"{T}/bin/octo-ssh", *args], capture_output=True, text=True, env=env or ENV, timeout=30)
    return r.returncode, r.stdout + r.stderr


def ssh(llave="llave", usuario="octopus", extra=(), comando=(), entrada="", tiempo=20):
    cmd = ["ssh", "-p", PUERTO, "-i", f"{T}/{llave}", "-o", "BatchMode=yes", "-o", "StrictHostKeyChecking=no",
           "-o", "UserKnownHostsFile=/dev/null", "-o", "IdentitiesOnly=yes", "-o", "LogLevel=ERROR",
           "-o", "ConnectTimeout=10", *extra, f"{usuario}@{HOST}", *comando]
    try:
        r = subprocess.run(cmd, input=entrada, capture_output=True, text=True, timeout=tiempo)
        return r.returncode, r.stdout, r.stderr
    except subprocess.TimeoutExpired as e:
        return -9, e.stdout or "", e.stderr or ""


def msg(i, metodo, params=None):
    m = {"jsonrpc": "2.0", "id": i, "method": metodo}
    if params is not None:
        m["params"] = params
    return json.dumps(m) + "\n"


INIT = {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "prueba-ssh", "version": "1"}}


def respuestas(texto):
    out = []
    for l in texto.splitlines():
        try:
            out.append(json.loads(l))
        except ValueError:
            pass
    return {m.get("id"): m for m in out}


def contestar(respuesta, guardar):
    def h():
        for _ in range(100):
            p = glob.glob(PEND + "/*.pedido")
            if p:
                guardar.append(open(p[0]).read())
                open(p[0][:-7] + "." + respuesta, "w").close()
                return
            time.sleep(0.1)
    th = threading.Thread(target=h); th.start(); return th


def puerto_abierto():
    try:
        socket.create_connection((HOST, int(PUERTO)), 2).close(); return True
    except OSError:
        return False


servir = None
if not SOLO_CLIENTE:
    print("octo-ssh: prender y apagar")
    rc, o = octo_ssh("prender", env={**ENV, "OCTO_SSH_RAIZ": f"{T}/vacio"})
    chequear("sin llaves no prende", rc == 1 and "ninguna PC autorizada" in o and not puerto_abierto(), o)
    servir = subprocess.Popen([f"{T}/bin/octo-mcp", "servir"], env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(50):
        if os.path.exists("/run/octopus/mcp.sock"):
            break
        time.sleep(0.1)
    st = os.stat("/run/octopus/mcp.sock")
    chequear("socket MCP 0660 con grupo octopus", oct(st.st_mode & 0o777) == "0o660" and st.st_gid == 4242, oct(st.st_mode))
    rc, o = octo_ssh("prender")
    chequear("prende con la llave .pub del pendrive", rc == 0 and "prendido" in o and "1 llave" in o, o)
    chequear("crea la llave del equipo", os.path.exists(f"{T}/datos/clave_equipo_ed25519"))
    ak = open("/run/octopus/ssh/authorized_keys").read()
    chequear("authorized_keys con restrict y comando forzado", ak.startswith('restrict,command="octo-mcp puente" ssh-ed25519 '), ak[:60])
    rc, o = octo_ssh("estado")
    chequear("estado prendido", "estado=prendido" in o and "llaves=1" in o and "huella=SHA256:" in o, o)
    huella1 = [l for l in o.splitlines() if l.startswith("huella=")][0]

print("MCP por SSH")
pedidos = []
th = None if SOLO_CLIENTE else contestar("no", pedidos)
entrada = msg(1, "initialize", INIT) + json.dumps({"jsonrpc": "2.0", "method": "notifications/initialized"}) + "\n" \
    + msg(2, "tools/list") + msg(3, "tools/call", {"name": "ver_memoria", "arguments": {}})
entrada += msg(4, "tools/call", {"name": "buscar_web", "arguments": {"dato": "clima córdoba"}})
rc, o, e = ssh(entrada=entrada, tiempo=40)
r = respuestas(o)
chequear("entra con llave y habla MCP", r.get(1, {}).get("result", {}).get("serverInfo", {}).get("name") == "octopus-os", (rc, o[:200], e[:200]))
nombres = [t["name"] for t in r.get(2, {}).get("result", {}).get("tools", [])]
chequear("ve las herramientas (sin 'apagar')", "ver_memoria" in nombres and "apagar" not in nombres, nombres)
chequear("usa una herramienta libre", "RAM total" in r.get(3, {}).get("result", {}).get("content", [{}])[0].get("text", ""))
if not SOLO_CLIENTE:
    th.join()
    chequear("lo delicado se pregunta en la pantalla, con la IP", bool(pedidos) and "cliente=prueba-ssh (ssh 127.0.0.1)" in pedidos[0], pedidos)
chequear("si el dueño dice no, no se hace", r.get(4, {}).get("result", {}).get("isError") is True and "dijo que no" in r[4]["result"]["content"][0]["text"])

print("No hay otra cosa que MCP")
for nombre, cmd in [("pedir un comando (cat /etc/passwd)", ["cat", "/etc/passwd"]), ("pedir una consola (sh -i)", ["sh", "-i"])]:
    rc, o, e = ssh(comando=cmd, entrada=msg(1, "initialize", INIT))
    chequear(nombre + " -> igual es MCP", "octopus-os" in o and "root:" not in o, (o[:120], e[:120]))
rc, o, e = ssh(extra=["-tt"], entrada=msg(1, "initialize", INIT) + "exit\n")
chequear("pedir terminal (-tt): se niega, no hay consola", "PTY allocation request failed" in e and "$ " not in o and "# " not in o, (o[:160], e[:160]))
rc, o, e = ssh(extra=["-s"], comando=["sftp"])
chequear("sftp no existe", "octopus-os" not in o and ("subsystem request failed" in e.lower() or rc != 0 or o == ""), (rc, o[:80], e[:120]))
fw = subprocess.Popen(["ssh", "-p", PUERTO, "-i", f"{T}/llave", "-o", "BatchMode=yes", "-o", "StrictHostKeyChecking=no",
                       "-o", "UserKnownHostsFile=/dev/null", "-o", "IdentitiesOnly=yes", "-o", "LogLevel=QUIET", "-N",
                       "-L", f"127.0.0.1:2299:{HOST}:{PUERTO}", f"octopus@{HOST}"], stdin=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
time.sleep(2.5)
dato = b""
try:
    c = socket.create_connection(("127.0.0.1", 2299), 3); c.settimeout(3); dato = c.recv(100); c.close()
except OSError:
    pass
fw.terminate(); fw.wait(5)
chequear("túneles (-L) bloqueados", not dato.startswith(b"SSH-"), dato)

print("Quién entra")
rc, o, e = ssh(llave="otra", entrada=msg(1, "initialize", INIT))
chequear("otra llave no entra", rc == 255 and "octopus-os" not in o, (rc, e[:120]))
rc, o, e = ssh(usuario="root", entrada=msg(1, "initialize", INIT))
chequear("root no entra", rc == 255 and "octopus-os" not in o, (rc, e[:120]))
rc, o, e = ssh(extra=["-o", "PubkeyAuthentication=no", "-o", "PreferredAuthentications=password,keyboard-interactive"])
chequear("sin contraseñas", rc == 255 and "publickey" in e, e[:160])

if not SOLO_CLIENTE:
    reg = open("/run/octopus/registro.log").read()
    chequear("registro: prender", "ssh.prender\tpuerto 2222, 1 llave(s), huella SHA256:" in reg)
    chequear("registro: entrada con IP", "mcp.ssh_entra\tia-sin-nombre (ssh 127.0.0.1): ssh 127.0.0.1" in reg)
    chequear("registro: acciones con nombre e IP", "mcp.accion\tprueba-ssh (ssh 127.0.0.1): ver_memoria ok" in reg)
    chequear("registro: permiso denegado", "mcp.denegado\tprueba-ssh (ssh 127.0.0.1): buscar_web" in reg)

    print("Llaves y apagado")
    rc, o = octo_ssh("llave", "esto no es una llave")
    chequear("rechaza texto que no es llave", rc == 1)
    rc, o = octo_ssh("llave", *open(f"{T}/otra.pub").read().split())
    chequear("agrega una llave nueva", rc == 0 and "agregada" in o and "llaves=2" in octo_ssh("estado")[1], o)
    rc, o = octo_ssh("llave", *open(f"{T}/otra.pub").read().split())
    chequear("no repite llaves", "ya estaba" in o, o)
    abierta = subprocess.Popen(["ssh", "-p", PUERTO, "-i", f"{T}/llave", "-o", "BatchMode=yes", "-o", "StrictHostKeyChecking=no",
                                "-o", "UserKnownHostsFile=/dev/null", "-o", "IdentitiesOnly=yes", "-o", "LogLevel=QUIET",
                                f"octopus@{HOST}"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    abierta.stdin.write(msg(1, "initialize", INIT)); abierta.stdin.flush()
    chequear("sesión abierta", "octopus-os" in abierta.stdout.readline())
    chequear("estado cuenta la sesión", "sesiones=0" not in octo_ssh("estado")[1])
    rc, o = octo_ssh("apagar")
    try:
        fin = abierta.stdout.readline() == "" and abierta.wait(10) is not None
    except subprocess.TimeoutExpired:
        fin = False; abierta.kill()
    chequear("apagar corta las sesiones abiertas", fin)
    time.sleep(0.5)
    chequear("apagado: puerto cerrado", not puerto_abierto() and "estado=apagado" in octo_ssh("estado")[1])
    rc, o = octo_ssh("prender")
    chequear("al prender de nuevo, la llave del equipo es la misma", rc == 0 and huella1 in octo_ssh("estado")[1], o)
    rc, o, e = ssh(llave="otra", entrada=msg(1, "initialize", INIT))
    chequear("la llave agregada ya entra", "octopus-os" in o, (rc, e[:120]))
    octo_ssh("apagar")
    servir.terminate()

print(f"\n{ok} OK, {fallas} fallas")
sys.exit(1 if fallas else 0)
