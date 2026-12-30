#!/usr/bin/env python3
"""LA PRUEBA DE CIERRE DE LA 0.18, adentro de la ISO de verdad en QEMU: un pendrive con OCTODATA, una impresora USB enchufada (USB/IP) y el pedido
«instalame la impresora» por la pantalla de la IA, SIN ninguna IA conectada. Después reinicia SIN internet y todo tiene que seguir ahí.
Requiere build-alpine.sh hecho. Uso: tests/resolver/qemu.py [REPO]"""
import gzip, os, re, shutil, socket, subprocess, sys, time
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../.."))
T = "/tmp/octo-qemu-resolver"; ISO = "out-alpine/octopus-alpine-x86_64.iso"; PEN = T + "/pen.img"; REPO = sys.argv[1] if len(sys.argv) > 1 else "/tmp/repo18"
shutil.rmtree(T, ignore_errors=True); os.makedirs(T + "/x"); mal = 0; aux = []
def ok(t, c, d=""):
    global mal; mal += not c; print(("  OK    " if c else "  FALLA ") + t + ("" if c else "\n" + str(d)[-1500:]), flush=True)
def correr(nombre, script, red=True, seg=900, memoria=2560):
    cab = """#!/bin/sh
export PATH=/octopus/bin:/usr/sbin:/usr/bin:/sbin:/bin
sleep 4
cat > /tmp/py <<'W'
#!/bin/sh
R=/octopus/python
PYTHONHOME=$R/usr exec $R/lib64/ld-linux-x86-64.so.2 --library-path $R/lib/x86_64-linux-gnu $R/usr/bin/python3 "$@"
W
chmod 755 /tmp/py
"""
    for f in filter(None, os.environ.get("PARCHE", "").split(",")):       # para probar un arreglo sin rearmar la ISO: PARCHE=archivo,archivo
        import base64; cab += f"base64 -d > /octopus/bin/{os.path.basename(f)}.n <<'B' && chmod 755 /octopus/bin/{os.path.basename(f)}.n && mv /octopus/bin/{os.path.basename(f)}.n /octopus/bin/{os.path.basename(f)}\n{base64.encodebytes(open(f, 'rb').read()).decode()}B\n"
    open(T + "/x/prueba.sh", "w").write(cab + script + "\nsync; echo PR_FIN; poweroff -f\n"); os.chmod(T + "/x/prueba.sh", 0o755)
    c = subprocess.run(["cpio", "-o", "-H", "newc", "--quiet"], input=b"prueba.sh\n", cwd=T + "/x", stdout=subprocess.PIPE).stdout
    open(T + "/ini", "wb").write(open("out-alpine/base/initrd.xz", "rb").read() + gzip.compress(c)); log = f"{T}/{nombre}.log"
    a = ["qemu-system-x86_64", "-m", str(memoria), "-smp", "2", "-display", "none", "-vga", "std", "-no-reboot", "-serial", "file:" + log, "-kernel", "out-alpine/base/vmlinuz", "-initrd", T + "/ini", "-append", "console=ttyS0 loglevel=3",
         "-drive", f"if=none,id=u,format=raw,file={PEN}", "-device", "qemu-xhci", "-device", "usb-storage,drive=u", "-monitor", f"unix:{T}/mon,server=on,wait=off"]
    a += ["-netdev", "user,id=n0", "-device", "e1000,netdev=n0"] if red else ["-nic", "none"]
    p = subprocess.Popen(a, stderr=subprocess.DEVNULL); fin = time.time() + seg
    while time.time() < fin and p.poll() is None:
        t = open(log, "rb").read() if os.path.exists(log) else b""
        if b"FOTO_YA" in t and not os.path.exists(f"{T}/{nombre}.ppm"):
            k = socket.socket(socket.AF_UNIX); k.connect(T + "/mon"); k.sendall(f"screendump {T}/{nombre}.ppm\n".encode()); time.sleep(2); k.close()
        if b"PR_FIN" in t: time.sleep(3); break
        time.sleep(1)
    p.kill(); p.wait(); return open(log, "rb").read().decode("utf8", "replace").replace("\r", "")
PEDIR = """
K=$(cat /run/persona/panel.token 2>/dev/null); U=http://127.0.0.1:7070; H="X-Octopus-Token: $K"; J="Content-Type: application/json"
i=0; while [ -z "$K" ] && [ $i -lt 90 ]; do sleep 1; K=$(cat /run/persona/panel.token 2>/dev/null); H="X-Octopus-Token: $K"; i=$((i+1)); done
EV=/run/octopus/ia/eventos.jsonl
orden() { n=$(grep -c . $EV 2>/dev/null); n=${n:-0}; wget -qO- --header "$H" --header "$J" --post-data "{\\"texto\\":\\"$1\\"}" $U/api/ia/${3:-orden} >/dev/null || echo "PEDIDO_FALLO $1"; i=0
  while ! tail -n +$((n+1)) $EV 2>/dev/null | grep -q '"tipo":"'$2'"' && [ $i -lt 600 ]; do sleep 1; i=$((i+1)); done; tail -n +$((n+1)) $EV | grep -E '"tipo":"(texto|pregunta|paso|avance)"'; }
"""
try:
    shutil.copy(ISO, PEN); os.truncate(PEN, os.path.getsize(ISO) + (3 << 30))
    aux.append(subprocess.Popen([sys.executable, "-m", "http.server", "8090", "--bind", "127.0.0.1"], cwd=REPO, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
    aux.append(subprocess.Popen([sys.executable, "tests/resolver/impresora_usb.py", "servir", T + "/papel.bin"], stdout=open(T + "/usb.log", "w")))
    r = correr("0-octodata", "octo-persist crear; ls -d /data/octopus && echo CREADA"); ok("el pendrive tiene OCTODATA", "CREADA" in r, r)
    print("Primer arranque: enchufo la impresora y pido «instalame la impresora», sin IA")
    datos = open("tests/resolver/impresora_usb.py").read(); bt = open("tests/resolver/bt_falso.py").read()
    r = correr("1-instalar", f"cat > /tmp/usb.py <<'P'\n{datos}\nP\ncat > /tmp/bt.py <<'P'\n{bt}\nP\n" + PEDIR + """
printf 'http://10.0.2.2:8090/main\\nhttp://10.0.2.2:8090/community\\n' > /etc/apk/repositories
i=0; while ! ip route | grep -q ^default && [ $i -lt 60 ]; do sleep 1; i=$((i+1)); done
modprobe vhci-hcd; /tmp/py /tmp/usb.py enchufar 10.0.2.2 & sleep 5; echo "P_USB $(octo-linux ver 'impresora buscar' | tr '\\n' '|')"
command -v cupsd && echo P_YA_ESTABA || echo P_NO_HAY_CUPS
echo "P_IA $(octo-agent estado)"
echo P_PEDIDO; orden "instalame la impresora" pregunta
echo P_SI; orden si fin respuesta
echo "P_LISTA $(octo-equipo impresora lista | tr '\\n' '|')"; echo "P_PREDET $(lpstat -d)"
sleep 2; echo FOTO_YA; sleep 5
echo P_HOJA; orden "imprimí una prueba" pregunta; orden si fin respuesta; sleep 3
echo "P_DATA $(cat /data/octopus/paquetes/lista.txt | tr '\\n' ' ') $(ls /data/octopus/paquetes/cache | wc -l)"
echo P_BT; modprobe hci_vhci; /tmp/py /tmp/bt.py & sleep 2; orden "prendé el bluetooth" pregunta; orden si fin respuesta; timeout 10 bluetoothctl show | head -8
i=0; while pgrep -f 'octo-equipo' >/dev/null && [ $i -lt 20 ]; do sleep 1; i=$((i+1)); done; echo "P_REGISTRO"; grep 'linux\\.' /run/octopus/registro.log | tail -14; free -m | head -2""", seg=1500)
    ok("el kernel la ve como una impresora USB de verdad", "Brother HL-2030 series — por cable USB" in r, r)
    ok("al empezar no había nada para imprimir", "P_NO_HAY_CUPS" in r); ok("no hay ninguna IA conectada", "P_IA Sin IA" in r, r)
    a = r.split("P_PEDIDO")[-1].split("P_SI")[0]; ok("la busca sola y pide un permiso", "impresora instalar auto" in a and '"tipo":"pregunta"' in a, a)
    b = r.split("P_SI")[-1].split("P_LISTA")[0]; ok("la instala: programas, controlador, cola y predeterminada", "Impresora lista: Brother HL-2030 series" in b and "Ya podés imprimir" in b, b)
    ok("quedó lista", re.search(r"P_LISTA .*Brother HL-2030 series — lista", r) and "P_PREDET system default destination: Brother_HL-2030_series" in r.replace("Brother_HL_2030", "Brother_HL-2030"), r.split("P_LISTA")[-1][:400])
    papel = open(T + "/papel.bin", "rb").read(); ok("la hoja de prueba salió por el cable, en el idioma de esa impresora", len(papel) > 1500 and b"@PJL" in papel, (len(papel), papel[:80], r.split("P_HOJA")[-1][:1500]))
    ok("los paquetes quedan bajados en el pendrive", re.search(r"P_DATA .*cups.* (\d+)", r) and int(re.search(r"P_DATA .* (\d+)\n", r).group(1)) > 15, r.split("P_DATA")[-1][:300])
    ok("Bluetooth: instala lo que falta y prende la placa", "Bluetooth prendido" in r.split("P_BT")[-1], r.split("P_BT")[-1][:2500])
    print("Reinicio SIN internet")
    r = correr("2-reinicio", PEDIR + """
i=0; while pgrep -f 'octo-equipo paquetes' >/dev/null && [ $i -lt 240 ]; do sleep 1; i=$((i+1)); done
echo "P_RED $(ip route | wc -l)"; cat /run/octopus/reponer.txt /run/octopus/reponer.log; command -v cupsd && echo P_CUPS; echo "P_LISTA $(octo-equipo impresora lista | tr '\\n' '|')"; lpstat -d
octo-linux cambios | head -5; printf 'hola' | lp 2>&1; lpstat -o
echo P_OTRA; orden "instalame la impresora" fin""", red=False)
    ok("arranca sin red", "P_RED 0" in r, r[-800:]); ok("repone los paquetes solo, sin internet", "P_CUPS" in r and "Repuse sin internet" in r, r)
    ok("con la impresora desenchufada lo dice claro, no inventa", "No encuentro ninguna impresora" in r.split("P_OTRA")[-1], r.split("P_OTRA")[-1][:900])
    ok("la impresora sigue instalada", re.search(r"P_LISTA .*Brother HL-2030 series — ", r) and "sin cargar" not in r.split("P_LISTA")[-1][:200], r.split("P_LISTA")[-1][:400])
finally:
    for x in aux: x.kill()
print("TODO BIEN" if not mal else f"{mal} FALLAS"); sys.exit(bool(mal))
