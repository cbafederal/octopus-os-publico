#!/bin/sh
# Python en criollo y cambios del escritorio DENTRO de la ISO Alpine real en QEMU: la jaula (bwrap + cgroup), el agente y el asistente del escritorio,
# con una IA de guion. Requiere build-alpine.sh hecho.
set -u
cd "$(dirname "$0")/../.."
T=/tmp/octo-qemu-criollo; rm -rf $T; mkdir -p $T/x
{ cat <<'P'
#!/bin/sh
export PATH=/octopus/bin:/usr/sbin:/usr/bin:/sbin:/bin
sleep 8; echo CR_INICIO; mkdir -p /tmp/c; cd /tmp/c
sed '1,/^__DATOS__$/d' "$0" | base64 -d | tar xz
cat > /usr/bin/python3 <<'W'
#!/bin/sh
R=/octopus/python
PYTHONHOME=$R/usr exec $R/lib64/ld-linux-x86-64.so.2 --library-path $R/lib/x86_64-linux-gnu $R/usr/bin/python3 "$@"
W
chmod 755 /usr/bin/python3
bwrap --version
echo "== jaula"; PRUEBA_CGROUP=1 PRUEBA_FACTOR=6 python3 tests/py/prueba_py.py /octopus/bin/octo-py
echo "== agente"; OCTO_AGENT=/octopus/bin/octo-agent python3 tests/criollo/prueba.py
echo "== partes"; OCTO_AGENT=/octopus/bin/octo-agent python3 tests/criollo/prueba_partes.py; mv /tmp/partes-eventos.jsonl /tmp/ev.keep 2>/dev/null
echo "== 0.16.4"; i=0; while ! ip -4 -o addr show scope global | grep -q 10.0.2 && [ $i -lt 60 ]; do sleep 1; i=$((i+1)); done
PRUEBA_RED=10.0.2.2:18070 OCTO_AGENT=/octopus/bin/octo-agent OCTO_PANEL=/octopus/bin/octo-panel python3 tests/criollo/prueba_164.py; [ -f /octopus/bin/octo-cloud.real ] || true
echo "== asistente"
cp /octopus/bin/octo-cloud /octopus/bin/octo-cloud.real; rm /octopus/bin/octo-cloud; cp tests/criollo/nube_falsa.py /octopus/bin/octo-cloud; sed -i 's/os.environ\["GUION"\]/"\/tmp\/c\/guion.json"/' /octopus/bin/octo-cloud; chmod 755 /octopus/bin/octo-cloud
cp tests/criollo/guion-asistente.json guion.json
E=/run/octopus/panel/entrada; C=/run/octopus/panel/charla.jsonl
i=0; while ! pidof octo-shell-gui >/dev/null && [ $i -lt 90 ]; do sleep 1; i=$((i+1)); done
decir() { n=$((${n:-0}+1)); : > $C; mkdir -p $E; printf '%s' "$1" > $E/t; mv $E/t "$E/9999999999999999999-$n.msg"; j=0; while ! grep -q "$2" $C && [ $j -lt 90 ]; do sleep 1; j=$((j+1)); done; cat $C; }
grep -q . $C 2>/dev/null; decir "us" "eclado" >/dev/null; decir "ia clave prueba-prueba-prueba" "lave guardada" >/dev/null
decir "Creá un programa que le sume el IVA a un precio" "Lo guardo"
cat /run/octopus/panel/espera /run/octopus/panel/pedido.txt
decir "ver codigo" "Lo guardo"; decir "si" "Guardado"; decir "usar precio_iva 15.000" "18.150"; decir "programas" "v1"; decir "poné la barra de tareas arriba, con segundos y en verde" "Los hago"; decir "si" "quedó como"; cat /data/octopus/aspecto.txt /run/octopus/aspecto.txt 2>/dev/null; grep -h "position\|clock\":" /home/persona/.config/waybar/config; pidof waybar && echo CR_BARRA_VIVA; echo CR_FOTO; sleep 25; decir "deshacer" "si/no"; decir "si" "eshecho\|azul"; octo-aspecto ver tema; octo-linux aplicar "hora zona America/Mexico_City" | tail -2; date +CR_ZONA%Z; echo "nameserver 10.0.2.2" > /etc/resolv.conf; date -s "2026-01-01 10:00" >/dev/null; octo-linux aplicar "hora sincronizar" | tail -3; date -u +CR_HORA%Y-%m-%d; decir "ia modelo openai/gpt-oss-120b el programa no anda" "Modelo"; sleep 2; cat $C
echo "== pantalla IA"; K=$(cat /run/persona/panel.token); H="X-Octopus-Token: $K"; U=http://127.0.0.1:7070
wget -qO- $U/ia.html | grep -q 'ui.js' && echo CR_IA_HTML
wget -qO- --header "$H" --header "Content-Type: application/json" --post-data '{"texto":"usar precio_iva 1.000"}' $U/api/ia/orden; echo
j=0; while ! wget -qO- --header "$H" "$U/api/ia/eventos?desde=0" | grep -q '1.210,00' && [ $j -lt 60 ]; do sleep 1; j=$((j+1)); done
wget -qO- --header "$H" "$U/api/ia/eventos?desde=0" | grep -q '1.210,00' && echo CR_IA_USAR
wget -qO- --header "$H" $U/api/ia/estado | grep -q '"precio_iva"' && echo CR_IA_ESTADO
echo CR_FIN; exit 0
__DATOS__
P
tar czf - tests/py/prueba_py.py tests/criollo | base64; } > $T/x/prueba.sh
chmod 755 $T/x/prueba.sh
( cd $T/x && echo prueba.sh | cpio -o -H newc --quiet ) | gzip > $T/x.gz; cat out-alpine/base/initrd.xz $T/x.gz > $T/ini
# internet de mentira para la hora: DNS y HTTP en esta PC (10.0.2.2 desde la virtual)
python3 - <<'PY' &
import http.server, os, socket, threading, time
u = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); u.bind(("127.0.0.1", 53))
def dns():
    while True:
        q, a = u.recvfrom(512); u.sendto(q[:2] + b"\x81\x80\0\1\0\1\0\0\0\0" + q[12:] + b"\xc0\x0c\0\1\0\1\0\0\0\x3c\0\4\x0a\0\2\2", a)
threading.Thread(target=dns, daemon=True).start()
def vecino():
    s = socket.socket(); s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); s.bind(("127.0.0.1", 18070)); s.listen()
    while True:
        c, _ = s.accept(); c.sendall(b"OCTO"); c.close()
threading.Thread(target=vecino, daemon=True).start()
threading.Timer(3600, lambda: os._exit(0)).start()
http.server.HTTPServer(("127.0.0.1", 80), http.server.SimpleHTTPRequestHandler).serve_forever()
PY
N=$!
qemu-system-x86_64 -m 2560 -smp 2 -display none -vga std -serial file:$T/serie.log -no-reboot -kernel out-alpine/base/vmlinuz -initrd $T/ini \
    -append "console=ttyS0 loglevel=3" -drive if=none,id=u,format=raw,file=out-alpine/octopus-alpine-x86_64.iso,snapshot=on \
    -device qemu-xhci -device usb-storage,drive=u -device usb-tablet -monitor unix:$T/mon,server=on,wait=off & Q=$!
(while ! grep -aq CR_FOTO $T/serie.log 2>/dev/null; do sleep 1; done; sleep 6; python3 -c "import socket,time;s=socket.socket(socket.AF_UNIX);s.connect('$T/mon');s.sendall(b'screendump $T/foto.ppm\n');time.sleep(3)") &
for i in $(seq 3000); do grep -aq CR_FIN $T/serie.log 2>/dev/null && break; sleep 1; done
kill $Q $N; wait $Q 2>/dev/null
sed -n '/CR_INICIO/,/CR_FIN/p' $T/serie.log | tr -d '\r' > $T/cr.txt
grep -E '^(MAL|==|[0-9]+/[0-9]+ OK|TODO|[0-9]+ FALLAS|bubble)' -A4 $T/cr.txt | grep -v '^OK\|^--'
R=0; ok() { if grep -aq "$1" $T/cr.txt; then echo "  OK    $2"; else echo "  FALLA $2"; R=1; fi; }
grep -aq '^MAL' $T/cr.txt && R=1
ok CR_FIN "la prueba terminó"; ok "TODO BIEN" "agente"; [ "$(grep -ac 'TODO BIEN' $T/cr.txt)" -ge 3 ] && echo "  OK    ejemplos fijos, código largo en partes y lo nuevo de la 0.16.4 (en la ISO)" || { echo "  FALLA ejemplos fijos y código largo en partes (en la ISO)"; R=1; }; ok "¿Lo guardo" "asistente: ofrece guardar"; ok "^agente" "asistente: queda esperando el permiso"
ok "^codigo=1" "tarjeta de permiso con botón para ver el código"; ok "sumar_iva(d\[" "asistente: ver codigo"; ok "Guardado" "asistente: guarda con sí"; ok "Total: \$ 18.150,00" "asistente: 15.000 es quince mil"; ok "^barra=arriba" "por texto: barra arriba"; ok "^reloj=segundos" "por texto: reloj con segundos"; ok '"position": "top"' "la barra recibió el cambio"; ok CR_BARRA_VIVA "la barra sigue viva"; ok "^azul" "deshacer: vuelve el color"; ok CR_ZONACST "zona horaria"; ok "CR_HORA$(date -u +%Y-%m-%d)" "hora sincronizar pone en hora el reloj"; ok 'Modelo: openai/gpt-oss-120b\.' "ia modelo: toma solo el nombre"
ok "probando: ni internet, ni este equipo" "red local cercada por el kernel"; ok CR_IA_HTML "el panel sirve la pantalla de la IA (ia.html)"; ok CR_IA_USAR "pantalla IA: /api/ia/orden y /eventos dentro de la ISO"; ok CR_IA_ESTADO "pantalla IA: Mis programas"
if grep -aq 'en uso de' $T/cr.txt; then echo "  FALLA «programa» no es una pregunta sobre la RAM"; R=1; fi
exit $R
