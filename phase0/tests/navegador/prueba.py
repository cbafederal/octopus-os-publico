import base64, http.server, json, os, socket, struct, subprocess, sys, tempfile, threading, time
R, CAP = sys.argv[1:3]; mal = 0
def ok(n, c, d=""):
    global mal; mal += not c; print(("bien  " if c else "MAL   ") + n + ("" if c else f"\n      {str(d)[:700]}"), flush=True)
agentes = set()
class Web(http.server.BaseHTTPRequestHandler):
    def do_GET(s):
        h = s.headers.get("Host", "").split(":")[0]; agentes.add(s.headers.get("User-Agent", "")); s.send_response(200); s.send_header("Content-Type", "text/html; charset=utf-8")
        s.send_header("Set-Cookie", "dueno=nico; Max-Age=99999; Path=/" + ("; SameSite=None" if h == "otro.test" else "")); s.end_headers()
        s.wfile.write(f"<title>{h}</title><h1>{h}</h1><script>try{{localStorage.a=1;document.title+=' guarda'}}catch(e){{document.title+=' no-guarda'}}</script>".encode() + (b"<iframe src='http://otro.test/'></iframe>" if h == "sitio.test" else b""))
    def log_message(s, *a): pass
threading.Thread(target=http.server.ThreadingHTTPServer(("127.0.0.1", 80), Web).serve_forever, daemon=True).start()
async def doh(scope, recibir, mandar):                                   # un Quad9 de mentira (HTTP/2, con hypercorn): malo.test «no existe», lo demás es esta máquina
    if scope["type"] != "http": return
    q = b""
    while True:
        m = await recibir(); q += m.get("body", b"")
        if not m.get("more_body"): break
    if not q: q = base64.urlsafe_b64decode(scope["query_string"].split(b"dns=")[1].split(b"&")[0] + b"===")
    n, i = [], 12
    while q[i]: n.append(q[i + 1:i + 1 + q[i]].decode()); i += q[i] + 1
    t = struct.unpack(">H", q[i + 1:i + 3])[0]; malo = "malo" in n; r = b"" if malo or t != 1 else b"\xc0\x0c\0\1\0\1\0\0\0\x3c\0\4\x7f\0\0\1"; pedidos.append(".".join(n))
    m = q[:2] + (b"\x81\x83" if malo else b"\x81\x80") + b"\0\1" + struct.pack(">H", bool(r)) + b"\0\0\0\0" + q[12:i + 5] + r
    await mandar({"type": "http.response.start", "status": 200, "headers": [(b"content-type", b"application/dns-message"), (b"content-length", str(len(m)).encode())]}); await mandar({"type": "http.response.body", "body": m})
pedidos = []; T = tempfile.mkdtemp(); subprocess.run("""cd %s; openssl req -x509 -newkey rsa:2048 -nodes -keyout ck -out ca -days 2 -subj '/CN=Prueba OCTOPUS' -addext basicConstraints=critical,CA:TRUE -addext keyUsage=critical,keyCertSign
openssl req -newkey rsa:2048 -nodes -keyout k -out r -subj /CN=localhost; printf 'subjectAltName=DNS:localhost\nextendedKeyUsage=serverAuth\nbasicConstraints=CA:FALSE\n' > e; openssl x509 -req -in r -CA ca -CAkey ck -CAcreateserial -days 2 -extfile e -out c""" % T, shell=True, check=True, capture_output=True)
import asyncio, hypercorn.asyncio, hypercorn.config; cf = hypercorn.config.Config(); cf.bind = ["127.0.0.1:8098"]; cf.certfile, cf.keyfile, cf.errorlog = T + "/c", T + "/k", None
threading.Thread(target=lambda: asyncio.run(hypercorn.asyncio.serve(doh, cf, shutdown_trigger=lambda: asyncio.Event().wait())), daemon=True).start()
def dns():                                                              # la red de la prueba no tiene internet: contesta enseguida «no existe», para que Firefox no quede esperando
    u = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); u.bind(("127.0.0.53", 53))
    while True:
        q, a = u.recvfrom(1500); si = b"octoprueba" in q                      # los nombres de la prueba sí existen para la red de la casa
        u.sendto(q[:2] + (b"\x81\x80" if si else b"\x81\x83") + q[4:6] + (b"\0\1\0\0\0\0" + q[12:] + b"\xc0\x0c\0\1\0\1\0\0\0\x3c\0\4\x7f\0\0\1" if si and q[-3] == 1 or si and q[-4:-2] == b"\0\1" else b"\0\0\0\0\0\0" + q[12:]), a)
threading.Thread(target=dns, daemon=True).start()
class Zorro:
    def __init__(s, url=""):
        s.p = subprocess.Popen(["env", "-i", "PATH=/octopus/bin:/usr/bin:/bin", "HOME=/home/persona", "MOZ_HEADLESS=1", "MOZ_HEADLESS_WIDTH=1280", "MOZ_HEADLESS_HEIGHT=800", "MOZ_MARIONETTE=1", "MOZ_REMOTE_ALLOW_SYSTEM_ACCESS=1", "/usr/sbin/chroot", "--userspec=1002:1002", R, "/octopus/bin/octo-web", *([url] if url else [])], stdout=open(CAP + "/firefox.log", "a"), stderr=subprocess.STDOUT)
        for _ in range(180):
            try: s.s = socket.create_connection(("127.0.0.1", 2828), 60); break
            except OSError: time.sleep(.5)
        s.n = 0; s.leer(); s("WebDriver:NewSession", {"capabilities": {"alwaysMatch": {"acceptInsecureCerts": True}}}); s("Marionette:SetContext", {"value": "chrome"})
    def leer(s):
        n = b""
        while (b := s.s.recv(1)) != b":": n += b
        d = b""
        while len(d) < int(n): d += s.s.recv(int(n) - len(d))
        return json.loads(d)
    def __call__(s, c, a={}):
        s.n += 1; m = json.dumps([0, s.n, c, a]); s.s.sendall(f"{len(m.encode())}:{m}".encode()); r = s.leer()
        if r[2]: raise RuntimeError(r[2])
        return r[3]
    def js(s, t, *a): return s("WebDriver:ExecuteScript", {"script": t, "args": list(a), "newSandbox": True})["value"]
    def ir(s, u): s.js("gBrowser.selectedBrowser.fixupAndLoadURIString(arguments[0],{triggeringPrincipal:Services.scriptSecurityManager.getSystemPrincipal()})", u); time.sleep(3); return s.js("return gBrowser.contentTitle")
    def foto(s, n): open(f"{CAP}/{n}.png", "wb").write(base64.b64decode(s("WebDriver:TakeScreenshot", {"full": False})["value"]))
    def boton(s): return s.js("return document.getElementById('octo-cookies')?.getAttribute('label')")
    def tocar(s, x): s.js("document.getElementById('octo-cookies').click()"); time.sleep(1); r = s.js("const b=[...document.querySelectorAll('#octo-caja button')].find(b=>b.textContent===arguments[0]);if(b)b.click();return !!b||[...document.querySelectorAll('#octo-caja *')].map(e=>e.textContent).join('|')", x); time.sleep(2.5); return r
    def galletas(s): return s.js("return Services.cookies.cookies.map(c=>c.host)")
    def cerrar(s):
        try: s.js("Services.startup.quit(Ci.nsIAppStartup.eAttemptQuit)")
        except Exception: pass
        try: s.p.wait(40)
        except subprocess.TimeoutExpired: s.p.kill()
SIN = "Services.prefs.setBoolPref('dom.security.https_only_mode',false);Services.prefs.setIntPref('network.trr.mode',5)"
z = Zorro(); time.sleep(4); ok("abre en la pantalla de OCTOPUS", z.js("return gBrowser.currentURI.spec").endswith("navegador/inicio.html"), z.js("return gBrowser.currentURI.spec")); ok("tiene el botón de OCTO", z.boton() == "OCTO", z.boton()); z.foto("1-inicio")
ok("bloquea avisos, rastreadores, y pide HTTPS", z.js("const p=Services.prefs;return p.getIntPref('permissions.default.desktop-notification')==2&&p.getBoolPref('privacy.trackingprotection.enabled')&&p.getBoolPref('dom.security.https_only_mode')&&p.getStringPref('network.trr.uri').includes('quad9')"))
ok("las reglas de Firefox entran sin errores (y pide uBlock Origin)", z.js("return Services.policies.status!==2&&!!Services.policies.getActivePolicies().ExtensionSettings['uBlock0@raymondhill.net']"), z.js("return [Services.policies.status,JSON.stringify(Services.policies.getActivePolicies())]"))
z.js("BrowserCommands.openTab()"); time.sleep(2); ok("la pestaña nueva también es la de OCTOPUS", z.js("return gBrowser.currentURI.spec").endswith("inicio.html"), z.js("return gBrowser.currentURI.spec"))
z.js(SIN); t = z.ir("http://sitio.test/"); ok("abre un sitio", "sitio.test" in t, z.js("return [gBrowser.currentURI.spec,gBrowser.selectedBrowser.documentURI.spec]")); ok("el sitio que ves puede guardar", "sitio.test guarda" in t and "sitio.test" in z.galletas(), (t, z.galletas())); ok("los de terceros, no", "otro.test" not in z.galletas(), z.galletas()); ok("el botón lo dice", z.boton() == "Se borra al cerrar", z.boton())
z.js("document.getElementById('octo-cookies').click()"); time.sleep(1.2); z.foto("2-sitio"); z.js("document.getElementById('octo-panel').hidePopup()")
z.cerrar(); z = Zorro(); time.sleep(3); ok("al cerrar se borró", z.galletas() == [], z.galletas())
z.js(SIN); z.ir("http://sitio.test/"); r = z.tocar("Que me recuerde"); ok("«Que me recuerde»", r is True and z.boton() == "Te recuerda", (r, z.boton())); z.ir("http://otro.test/"); z.cerrar(); z = Zorro(); time.sleep(3); ok("ese queda y los demás se borran", z.galletas() == ["sitio.test"], z.galletas())
z.js(SIN); z.ir("http://sitio.test/"); r = z.tocar("Que no guarde nada"); t = z.js("return gBrowser.contentTitle"); ok("«Que no guarde nada» borra lo que había y no deja más", r is True and "no-guarda" in t and z.galletas() == [] and z.boton() == "Sin cookies", (r, t, z.galletas(), z.boton()))
z.ir("http://otro.test/"); r = z.tocar("Modo estricto: ningún sitio guarda nada"); t = z.ir("http://otro.test/x"); ok("modo estricto: ningún sitio guarda", r is True and "no-guarda" in t and z.boton() == "Sin cookies", (r, t, z.boton())); r = z.tocar("Permitir hasta que cierre"); t = z.js("return gBrowser.contentTitle"); ok("y se puede habilitar uno", r is True and "otro.test guarda" in t, (r, t))
r = z.tocar("Borrar todo ahora"); ok("«Borrar todo ahora»", r is True and z.boton() == "Sin cookies" and z.galletas() == [], (r, z.boton(), z.galletas())); z.cerrar(); z = Zorro(); time.sleep(3); ok("el modo estricto sigue puesto después de cerrar", z.js("return Services.prefs.getIntPref('network.cookie.cookieBehavior')") == 2)
z.js("Cc['@mozilla.org/security/x509certdb;1'].getService(Ci.nsIX509CertDB).addCertFromBase64(arguments[0],'C,,')", "".join(open(T + "/ca").read().split("\n")[1:-2])); z.cerrar()
U = R + "/usr/share/octopus/navegador/user.js"; u = open(U).read().replace("https://dns.quad9.net/dns-query", "https://localhost:8098/dns-query").replace("9.9.9.9", "127.0.0.1"); assert "8098" in u
open(U, "w").write(u + 'user_pref("dom.security.https_only_mode", false);\nuser_pref("network.trr.builtin-excluded-domains", "");\nuser_pref("network.trr.allow-rfc1918", true);\n')
z = Zorro(); time.sleep(5); t = z.ir("http://bueno.octoprueba.com/"); ok("pone el filtro solo cuando contesta", z.js("return Services.prefs.getIntPref('network.trr.mode')") == 3); ok("con el filtro puesto las demás páginas abren", "bueno.octoprueba.com" in t, t); t = z.ir("http://malo.octoprueba.com/")
print("filtro:", z.js("return [Services.dns.currentTrrMode,Services.dns.currentTrrURI,Services.dns.currentTrrConfirmationState]")); ok("consulta el filtro de páginas", "malo.octoprueba.com" in pedidos, pedidos); ok("una página peligrosa no abre, aunque la red sí la conozca", "malo.octoprueba" not in t, t); z.js("Services.prefs.setStringPref('network.trr.uri','https://localhost:8097/dns-query');Services.obs.notifyObservers(null,'network:link-status-changed','changed')"); time.sleep(5); t = z.ir('http://bueno.octoprueba.com/2'); ok('si la red bloquea el filtro, avisa y seguís navegando', 'bueno.octoprueba' in t and z.js("return Services.prefs.getIntPref('network.trr.mode')") == 5, t); z.js("document.getElementById('octo-cookies').click()"); time.sleep(1); ok('el aviso está en el botón', 'no lo deja andar' in z.js("return document.getElementById('octo-caja').textContent")); z.foto("3-aviso"); print("DNS:", sorted(set(pedidos))); z.cerrar()
ok("se presenta como OCTOPUS sin dejar de ser Firefox", all("Firefox/" in a and " OCTOPUS/" in a for a in agentes) and agentes, agentes); print(*agentes)
print("HAY FALLAS" if mal else "TODO OK"); sys.exit(bool(mal))
