#!/usr/bin/env python3
"""LA PRUEBA DE CIERRE DE LA 0.19, adentro de la ISO de verdad en QEMU: 4 GB de RAM, un procesador sin SSE4 ni AVX (peor que cualquier Celeron) y SIN placa de red. El cerebro viaja adentro de la ISO y tiene que cargar,
medirse, contestar y hacer lo que se le pide. Después reinicia (el menú ya leído queda guardado) y al final baja un modelo con el wget de la ISO.
El modelo es uno chico de verdad (SmolLM2 135M) con el nombre del definitivo: prueba el mecanismo, NO la calidad de las respuestas. La velocidad tampoco: QEMU va sin aceleración.
Uso: qemu.py ISO_CON_CEREBRO [ARCHIVO.gguf para la bajada]"""
import gzip, hashlib, json, os, re, shutil, socket, subprocess, sys, threading, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
ISO, GG = os.path.realpath(sys.argv[1]), os.path.realpath(sys.argv[2]) if len(sys.argv) > 2 else None; os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../..")); T = "/tmp/octo-qemu-cerebro"; PEN = T + "/pen.img"
shutil.rmtree(T, ignore_errors=True); os.makedirs(T + "/x"); mal = 0
def ok(t, c, d=""):
    global mal; mal += not c; print(("  OK    " if c else "  FALLA ") + t + ("" if c else "\n" + str(d)[-1800:]), flush=True)
def correr(n, script, red=False, seg=1500):
    open(T + "/x/prueba.sh", "w").write("#!/bin/sh\nexport PATH=/octopus/bin:/usr/sbin:/usr/bin:/sbin:/bin\nsleep 4\n" + script + "\nsync; echo PR_FIN; poweroff -f\n"); os.chmod(T + "/x/prueba.sh", 0o755)
    c = subprocess.run(["cpio", "-o", "-H", "newc", "--quiet"], input=b"prueba.sh\n", cwd=T + "/x", stdout=subprocess.PIPE).stdout; open(T + "/ini", "wb").write(open("out-alpine/base/initrd.xz", "rb").read() + gzip.compress(c)); log = f"{T}/{n}.log"
    a = ["qemu-system-x86_64", "-m", "4096", "-smp", "2", "-cpu", "qemu64", "-display", "none", "-vga", "std", "-no-reboot", "-serial", "file:" + log, "-kernel", "out-alpine/base/vmlinuz", "-initrd", T + "/ini", "-append", "console=ttyS0 loglevel=3", "-drive", f"if=none,id=u,format=raw,file={PEN}",
         "-device", "qemu-xhci", "-device", "usb-storage,drive=u", "-monitor", f"unix:{T}/mon,server=on,wait=off"] + (["-netdev", "user,id=n0", "-device", "e1000,netdev=n0"] if red else ["-nic", "none"])
    p = subprocess.Popen(a, stderr=subprocess.DEVNULL); fin = time.time() + seg; fotos = 0
    while time.time() < fin and p.poll() is None:
        t = open(log, "rb").read() if os.path.exists(log) else b""
        if t.count(b"FOTO_YA") > fotos: fotos += 1; k = socket.socket(socket.AF_UNIX); k.connect(T + "/mon"); k.sendall(f"screendump {T}/{n}-{fotos}.ppm\n".encode()); time.sleep(2); k.close()
        if b"PR_FIN" in t: time.sleep(3); break
        time.sleep(1)
    p.kill(); p.wait(); return open(log, "rb").read().decode("utf8", "replace").replace("\r", "")
ESP = 'esperar() { i=0; while ! grep -q "^estado=lista" /run/octopus/ia-local.txt 2>/dev/null && [ $i -lt ${1:-2400} ]; do sleep 1; i=$((i+1)); done; echo "P_TARDO $i"; sed "s/^/P_L /" /run/octopus/ia-local.txt; }\n'
shutil.copy(ISO, PEN); os.truncate(PEN, os.path.getsize(ISO) + (3 << 30))
r = correr("0", "octo-persist crear; ls -d /data/octopus && echo CREADA"); ok("el pendrive tiene OCTODATA (con el cerebro adentro de la ISO)", "CREADA" in r, r)
print("Primer arranque, sin red")
r = correr("1", ESP + """ls -la /mnt/medio/modelos; esperar
echo "P_ESCUCHA $(netstat -ltn | grep 8080)"; echo "P_NICE $(awk '{print $19}' /proc/$(pidof llama-server)/stat)"
echo "P_PLACA $(llama-server --list-devices 2>&1 | tr '\\n' '|')"; ls /lib/firmware/nvidia/ga107/gsp/gsp-570.144.bin.zst && modinfo nouveau >/dev/null && ls /usr/share/vulkan/icd.d/ | grep nouveau && echo P_NVIDIA_LISTA
echo "P_ESTADO $(octo-agent estado)"; octo-agent decir 'cuánta memoria tengo' | sed 's/^/P_MEM /'; date +%s > /tmp/a
OCTO_EVENTOS=/tmp/ev octo-agent decir 'contame que podes hacer vos en esta compu' | sed 's/^/P_PIENSA /'; echo "P_SEG $(($(date +%s) - $(cat /tmp/a)))"
octo-agent decir 'creá una lista de precios con IVA' | sed 's/^/P_PROG /'; octo-agent decir si | sed 's/^/P_GUARDA /'; octo-agent decir 'quién fue José de San Martín' | sed 's/^/P_SABE /'; octo-agent decir biblioteca | sed 's/^/P_BIB /'; octo-agent decir progreso | sed 's/^/P_PROGRESO /'; octo-agent decir cerebros | sed 's/^/P_CER /'; ls /data/octopus/cerebro-cache /data/octopus/cerebros-medidos.txt | sed 's/^/P_C /'
i=0; while ! pidof waybar >/dev/null && [ $i -lt 200 ]; do sleep 1; i=$((i+1)); done
su -s /bin/sh persona -c 'XDG_RUNTIME_DIR=/run/persona WAYLAND_DISPLAY=wayland-0 octo-ventana ia' >/tmp/v.log 2>&1 & i=0; while ! su -s /bin/sh persona -c "XDG_RUNTIME_DIR=/run/persona WAYLAND_DISPLAY=wayland-0 lswt" | grep -q octopus-ia && [ $i -lt 500 ]; do sleep 2; i=$((i+2)); done; sleep 90
echo "P_RAM $(free -m | awk '/^Mem/ {print $3, $7}')"; echo FOTO_YA; sleep 6
printf 'alerta\\tNecesito tu permiso\\n' > /run/octopus/octo.txt; su -s /bin/sh persona -c 'XDG_RUNTIME_DIR=/run/persona WAYLAND_DISPLAY=wayland-0 octo-lado' >/dev/null 2>&1 & sleep 25; echo FOTO_YA; sleep 5""", seg=6500)
L = dict(re.findall(r"^P_L (\w+)=(.*)$", r, re.M)); ok("carga solo el cerebro que viene en la ISO, sin red", L.get("estado") == "lista" and "qwen" in L.get("modelo", ""), r[-3000:]); ok("el motor calcula en un procesador sin SSE4 ni AVX", float(L.get("escribe") or 0) > 0, L)
ok("escucha solo en esta máquina y con baja prioridad", "127.0.0.1:8080" in r and "0.0.0.0:8080" not in r and re.search(r"P_NICE [5-9]", r), re.findall("P_(?:ESC|NICE).*", r)); ok("todo listo para la placa NVIDIA y no molesta donde no hay", "P_NVIDIA_LISTA" in r, re.findall("P_PLACA.*", r))
ok("«cuánta memoria tengo» sin pensar", "P_MEM RAM total" in r, re.findall("P_MEM.*", r)); ok("contesta un pedido libre con el motor de verdad, siempre con la forma pedida", re.search("P_PIENSA .", r) and "no devolvió un plan" not in r and "No tengo IA" not in r, re.findall("P_PIENSA.*", r)); print("       tardó", re.findall("P_SEG (.*)", r), "s ·", L.get("lee"), "/", L.get("escribe"), "por segundo (QEMU sin aceleración) · dijo:", re.findall("P_PIENSA (.*)", r)[:2])
ok("arma un programa probado, sin Groq", "¿Lo guardo?" in r and re.search("P_GUARDA .", r), re.findall("P_(?:PROG|GUARDA) .*", r)); ok("contesta de la biblioteca de la ISO", re.search("P_SABE .*Mart", r), re.findall("P_(?:SABE|BIB) .*", r)); ok("cuenta cómo viene aprendiendo", "P_PROGRESO " in r and "Traceback" not in r, r[-1500:]); ok("guarda el menú leído y la velocidad", "P_C menu-" in r and "cerebros-medidos" in r, re.findall("P_C .*", r)); m = re.search(r"P_RAM (\d+) (\d+)", r); ok("con el cerebro y OCTOPUS IA abiertos sobra más de 1,5 GB", m and int(m[2]) > 1500, m and m[0]); print("      ", m and m[0], "· tardó en estar listo:", re.findall("P_TARDO (.*)", r))
t1 = int((re.findall(r"P_TARDO (\d+)", r) or [0])[0])
print("Segundo arranque"); r = correr("2", ESP + "esperar; octo-agent decir 'cuánta memoria tengo' | sed 's/^/P_MEM /'; grep -c 'slot.*restor\\|restored' /run/octopus/ia-motor.log | sed 's/^/P_REST /'"); t2 = int((re.findall(r"P_TARDO (\d+)", r) or [9999])[0]); ok(f"vuelve a estar listo y no lee el menú de nuevo ({t1} s → {t2} s)", "estado=lista" in r and t2 < t1, r[-1500:])
if GG:
    B = open(GG, "rb").read(); ped = []
    class W(BaseHTTPRequestHandler):
        def do_GET(s):
            x = s.headers.get("Range"); ped.append(x); i = int(re.search(r"\d+", x)[0]) if x else 0; b = B[i:]; b = b[:30 << 20] if len(ped) < 3 else b; s.send_response(206 if x else 200); x and s.send_header("Content-Range", f"bytes {i}-{len(B)-1}/{len(B)}"); s.send_header("Content-Length", str(len(B) - i)); s.end_headers(); s.wfile.write(b)
        def log_message(s, *a): pass
    sv = ThreadingHTTPServer(("127.0.0.1", 18095), W); threading.Thread(target=sv.serve_forever, daemon=True).start(); cat = f"mini\\t{len(B) >> 20}\\t1000\\tx\\tbajado.gguf\\t{hashlib.sha256(B).hexdigest()}\\thttp://10.0.2.2:18095/m\\tde prueba\\n"
    print("Bajar otro, con cortes"); r = correr("3", ESP + f"esperar; i=0; while ! ip route | grep -q ^default && [ $i -lt 90 ]; do sleep 1; i=$((i+1)); done; printf '{cat}' > /tmp/c.txt; export OCTO_CEREBROS=/tmp/c.txt; octo-agent decir 'bajar cerebro mini' | sed 's/^/P_B /'; octo-agent responder si | sed 's/^/P_B /'; sha256sum /data/modelos/bajado.gguf; octo-agent decir 'cerebro usar mini' | sed 's/^/P_U /'; sleep 8; esperar", red=True)
    ok("lo baja con el wget de la ISO, retomando, y llega idéntico", hashlib.sha256(B).hexdigest() + "  /data" in r and any(ped), (ped, r[-1800:])); ok("y cambia de cerebro sin reiniciar", "P_L modelo=bajado.gguf" in r, r[-1500:])
print("TODO BIEN" if not mal else f"{mal} FALLAS"); sys.exit(bool(mal))
