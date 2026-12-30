#!/bin/sh
# Prueba el escritorio y la pantalla de inicio (octo-panel) en un Alpine 3.25 sin pantalla (labwc headless, 1366x768).
# Uso: tests/escritorio/run.sh [RAIZ]   (por omisión /tmp/chroot-esc). La primera vez arma la raíz con apk.static:
#   labwc waybar fuzzel swaybg foot pcmanfm firefox font-dejavu mesa-dri-gallium dbus wlrctl wtype lswt grim wlr-randr
#   sdl2 build-base sdl2-dev linux-headers curl gtk+3.0-dev gtk-layer-shell-dev font-inter alsa-utils
# Deja capturas en /tmp/octo-escritorio. Necesita root (chroot) y red a dl-cdn.alpinelinux.org la primera vez.
set -eu
cd "$(dirname "$0")/../.."
R=${1:-/tmp/chroot-esc}; O=/tmp/octo-escritorio; CACHE=${CACHE:-/tmp/octo-alpine-cache}; M=https://dl-cdn.alpinelinux.org/alpine/v3.25
mkdir -p $O $CACHE/apk; RES=0
ok() { if [ "$2" = 0 ]; then echo "  OK    $1"; else echo "  FALLA $1"; RES=1; fi; }
if [ ! -x $R/usr/bin/labwc ]; then
    [ -x $CACHE/apk.static ] || { echo "falta $CACHE/apk.static (lo baja tools/armar-alpine.sh)"; exit 1; }
    $CACHE/apk.static --arch x86_64 -X $M/main -X $M/community -U --allow-untrusted --root $R --initdb --cache-dir $CACHE/apk add \
        alpine-base labwc waybar fuzzel swaybg foot pcmanfm firefox font-dejavu mesa-dri-gallium dbus wlrctl wtype lswt grim \
        wlr-randr sdl2 build-base sdl2-dev linux-headers curl gtk+3.0-dev gtk-layer-shell-dev font-inter alsa-utils >/dev/null
fi
for d in proc sys dev; do mountpoint -q $R/$d || mount --rbind /$d $R/$d; done
mountpoint -q $R/dev/shm || mount -t tmpfs shm $R/dev/shm
gcc -m64 -O2 -static -s -Wno-format-truncation -o $O/octo-panel panel/octo-panel.c agent/cJSON.c common/acciones.c 2>/dev/null
chroot $R sh -c 'pkill -x octo-escritorio; pkill -x labwc; pkill -x octo-panel; pkill -x octo-shell-gui; pkill -x firefox; sleep 2; pkill -9 -x octo-shell-gui' 2>/dev/null || true
sleep 1
tests/escritorio/preparar.sh $R $O/octo-panel >/dev/null
rm -rf $R/run/octopus $R/run/persona $R/home/persona/.octopus-ia; mkdir -p $R/run/octopus
# un programa ya guardado: tiene que salir como ícono y en Inicio
B=$R/run/octopus/biblioteca/precio_iva; mkdir -p $B; echo 'print(1)' > $B/programa.py
printf 'nombre=precio_iva\nversion=1\ndescripcion=Precio con IVA y ganancia\n' > $B/tentaculo.manifest
echo '{"titulo":"Precio con IVA","icono":"$","categoria":"Cálculos","texto_boton":"Calcular","campos":[{"id":"precio","tipo":"plata","etiqueta":"Precio de costo","ejemplo":"15.000","obligatorio":true},{"id":"iva","tipo":"porcentaje","etiqueta":"IVA","ejemplo":"21","obligatorio":true}]}' > $B/ventana.json
chroot $R sh -c 'cd /; WLR_BACKENDS=headless setsid /octopus/bin/octo-escritorio >/dev/null 2>&1 </dev/null &'
P='su -s /bin/sh persona -c'; E='XDG_RUNTIME_DIR=/run/persona WAYLAND_DISPLAY=wayland-0'
for i in $(seq 50); do [ -S $R/run/persona/wayland-0 ] && break; sleep 0.2; done
chroot $R $P "$E wlr-randr --output HEADLESS-1 --custom-mode 1366x768"
for i in $(seq 40); do chroot $R pgrep -x waybar 2>/dev/null | wc -l | grep -q '^2$' && break; sleep 1; done
sleep 5
set +e
echo "Escritorio"
[ -z "$(chroot $R $P "$E lswt" | grep -v '^app-id')" ]; ok "arranca al escritorio limpio, sin ninguna ventana abierta" $?
[ "$(chroot $R pgrep -x waybar | wc -l)" = 2 ]; ok "barra de tareas e íconos del escritorio" $?
chroot $R $P "$E grim /tmp/escritorio-limpio.png"; cp $R/tmp/escritorio-limpio.png $O/
python3 -c "from PIL import Image; im=Image.open('$O/escritorio-limpio.png').convert('RGB'); n=sum(1 for x in range(12,112) for y in range(10,90) if im.getpixel((x,y))[2]>180 and im.getpixel((x,y))[0]<160); exit(0 if n>300 else 1)"; ok "el ícono de OCTOPUS está en el escritorio" $?
grep -q 'prog-precio_iva' $R/home/persona/.config/waybar/iconos.json && grep -q '^Name=Precio con IVA' $R/home/persona/.local/share/applications/octopus-prog-precio_iva.desktop; ok "el programa creado tiene ícono y entrada en Inicio" $?
mkdir -p $R/run/octopus/biblioteca/otro; cp $B/* $R/run/octopus/biblioteca/otro/; sed -i 's/Precio con IVA/Otro <b>raro/' $R/run/octopus/biblioteca/otro/ventana.json; sleep 9
grep -q 'prog-otro' $R/home/persona/.config/waybar/iconos.json && [ "$(chroot $R pgrep -x waybar | wc -l)" = 2 ]; ok "un programa nuevo aparece solo en el escritorio" $?
chroot $R $P "$E /octopus/bin/octo-menu" >/dev/null 2>&1 & sleep 3
chroot $R $P "$E grim /tmp/menu-inicio.png"; cp $R/tmp/menu-inicio.png $O/; chroot $R pkill -x octo-lado; sleep 1
chroot $R $P "$E /octopus/bin/octo-ventana ia" >/dev/null 2>&1 &
for i in $(seq 60); do chroot $R $P "$E lswt" 2>/dev/null | grep -q '^octopus-ia .*OCTOPUS IA' && break; sleep 1; done; sleep 4
chroot $R $P "$E lswt" | grep -q '^octopus-ia .*OCTOPUS IA'; ok "OCTOPUS IA abre en su ventana (octo-ventana ia)" $?
chroot $R $P "$E grim /tmp/ventana-ia.png"; cp $R/tmp/ventana-ia.png $O/
chroot $R $P "$E /octopus/bin/octo-ventana programa precio_iva" >/dev/null 2>&1 &
for i in $(seq 30); do chroot $R $P "$E lswt" 2>/dev/null | grep -q 'Precio con IVA' && break; sleep 1; done; sleep 2
chroot $R $P "$E lswt" | grep -q '^octopus-ia .*Precio con IVA'; ok "el programa abre su propia ventana" $?
chroot $R $P "$E grim /tmp/ventana-programa.png"; cp $R/tmp/ventana-programa.png $O/
n=$(chroot $R $P "$E lswt" | grep -c '^octopus-ia '); chroot $R $P "$E /octopus/bin/octo-ventana ia"; sleep 2
[ "$(chroot $R $P "$E lswt" | grep -c '^octopus-ia ')" = "$n" ]; ok "si la ventana ya está abierta, la trae en vez de repetirla" $?
ps ax -o args | grep -v grep | grep -q -- "$(cat $R/run/persona/panel.token)"; [ $? = 1 ]; ok "la clave del panel no aparece en la lista de procesos" $?
chroot $R $P "$E lswt" | grep -q '^octopus '; [ $? = 1 ]; ok "el asistente arranca oculto" $?
cat > $R/tmp/prueba-api.sh <<'EOF'
T=$(cat /run/persona/panel.token); U=http://127.0.0.1:7070; J="Content-Type: application/json"
c() { curl -s -o /tmp/r -w '%{http_code}' "$@"; }
r() { echo "$1=$2"; }
r sin_token $(c $U/api/system)
r token_malo $(c -H "X-Octopus-Token: 00000000000000000000000000000000" $U/api/system)
r host_ajeno $(c -H "Host: evil.com:7070" -H "X-Octopus-Token: $T" $U/api/system)
r origen_ajeno $(c -H "Origin: http://evil.com" -H "X-Octopus-Token: $T" -H "$J" -d '{"message":"hola"}' $U/api/chat)
r cross_site $(c -H "Sec-Fetch-Site: cross-site" -H "X-Octopus-Token: $T" $U/api/system)
r sin_json $(c -H "X-Octopus-Token: $T" -d '{"message":"x"}' $U/api/chat)
r traversal $(c --path-as-is "$U/../../etc/passwd")
r app_libre $(c -H "X-Octopus-Token: $T" -H "$J" -d '{"app":"/bin/sh"}' $U/api/apps/launch)
r grande $(head -c 20000 /dev/zero | tr '\0' a | c -H "X-Octopus-Token: $T" -H "$J" --data-binary @- $U/api/chat)
r sistema $(c -H "X-Octopus-Token: $T" $U/api/system); grep -q '"ram":{"percent":' /tmp/r && r ram_real 200
r escucha_solo_local $(netstat -ltn | grep ':7070 ' | grep -c '127.0.0.1:7070')
r charla $(c -H "X-Octopus-Token: $T" -H "$J" -d '{"message":"us"}' $U/api/chat); sleep 2
r charla2 $(c -H "X-Octopus-Token: $T" -H "$J" -d '{"message":"memoria"}' $U/api/chat); sleep 2
c -H "X-Octopus-Token: $T" "$U/api/chat?since=0" >/dev/null; grep -q 'RAM: [0-9]* MB en uso' /tmp/r && r respuesta 200
mkdir -p /run/octopus/mcp/pendientes; chmod 700 /run/octopus/mcp /run/octopus/mcp/pendientes
printf 'cliente=Claude Desktop (ssh 192.168.0.20)\naccion=escanear_red\ntitulo=Escanear la red\ndato=192.168.0.0/24\n' > /run/octopus/mcp/pendientes/abcdef0123456789.pedido
sleep 3; c -H "X-Octopus-Token: $T" $U/api/permissions/pending >/dev/null; grep -q '"id":"mcp:abcdef0123456789"' /tmp/r && r pedido_visible 200
r decision_vieja $(c -H "X-Octopus-Token: $T" -H "$J" -d '{"id":"mcp:0000000000000000","decision":"allow"}' $U/api/permissions/decision)
r decision $(c -H "X-Octopus-Token: $T" -H "$J" -d '{"id":"mcp:abcdef0123456789","decision":"allow"}' $U/api/permissions/decision); sleep 2
[ -f /run/octopus/mcp/pendientes/abcdef0123456789.si ] && r broker_recibe_si 200; rm -f /run/octopus/mcp/pendientes/*; sleep 3
c -H "X-Octopus-Token: $T" -H "$J" -d '{"message":"no"}' $U/api/chat >/dev/null; sleep 2
r diag $(c -H "X-Octopus-Token: $T" -H "$J" -d '{"message":"diagnostico"}' $U/api/chat); sleep 5
c -H "X-Octopus-Token: $T" "$U/api/chat?since=0" >/dev/null; grep -q 'DIAGN.STICO DE OCTOPUS' /tmp/r && r diag_ok 200
c -H "X-Octopus-Token: $T" -H "$J" -d '{"message":"linux apk add nano"}' $U/api/chat >/dev/null; sleep 4
c -H "X-Octopus-Token: $T" $U/api/permissions/pending >/dev/null; cp /tmp/r /tmp/linux-pend.json
grep -q '"id":"linux"' /tmp/r && grep -q 'apk add nano' /tmp/r && grep -q 'apk del nano' /tmp/r && r linux_tarjeta 200
r linux_no $(c -H "X-Octopus-Token: $T" -H "$J" -d '{"id":"linux","decision":"deny"}' $U/api/permissions/decision)
r linux_doble $(c -H "X-Octopus-Token: $T" -H "$J" -d '{"id":"linux","decision":"allow"}' $U/api/permissions/decision); sleep 3
c -H "X-Octopus-Token: $T" "$U/api/chat?since=0" >/dev/null; grep -q 'Cancelado. No cambi' /tmp/r && r linux_cancelado 200
c -H "X-Octopus-Token: $T" -H "$J" -d '{"message":"linux rm -rf /"}' $U/api/chat >/dev/null; sleep 3
c -H "X-Octopus-Token: $T" "$U/api/chat?since=0" >/dev/null; grep -q 'prohibido para cualquier IA: borrar archivos' /tmp/r && r linux_prohibido 200
c -H "X-Octopus-Token: $T" -H "$J" -d '{"message":"linux uname -r"}' $U/api/chat >/dev/null; sleep 3
c -H "X-Octopus-Token: $T" "$U/api/chat?since=0" >/dev/null; grep -q '\$ uname -r' /tmp/r && r linux_mira 200
r abrir_terminal $(c -H "X-Octopus-Token: $T" -H "$J" -d '{"app":"terminal"}' $U/api/apps/launch)
grep -c 'Escanear la red' /run/octopus/registro.log >/dev/null; r registro_sin_token $(grep -c "$T" /run/octopus/registro.log)
EOF
chroot $R sh /tmp/prueba-api.sh > $O/api.txt 2>&1
v() { grep -q "^$1=$2\$" $O/api.txt; }
echo "Seguridad de octo-panel"
v sin_token 401; ok "sin token: 401" $?
v token_malo 403; ok "token equivocado: 403" $?
v host_ajeno 403; ok "Host ajeno (DNS rebinding): 403" $?
v origen_ajeno 403; ok "otro origen: 403" $?
v cross_site 403; ok "pedido de otro sitio (Sec-Fetch-Site): 403" $?
v sin_json 415; ok "POST sin JSON: 415" $?
v traversal 404; ok "no sale de la carpeta de la página" $?
v app_libre 400; ok "no abre programas fuera de la lista" $?
v grande 413; ok "pedido de 20 KB: 413" $?
v escucha_solo_local 1; ok "escucha solo en 127.0.0.1" $?
v registro_sin_token 0; ok "el token no queda en el registro" $?
echo "Datos y charla"
v ram_real 200; ok "datos reales del equipo (RAM)" $?
v charla 202; ok "mensaje al asistente: 202" $?
v respuesta 200; ok "el asistente contesta en la charla (memoria)" $?
v pedido_visible 200; ok "un pedido de permiso MCP aparece en la página" $?
v decision_vieja 409; ok "no se puede contestar un pedido que no es el pendiente: 409" $?
v broker_recibe_si 200; ok "Permitir llega al broker (.si)" $?
echo "Mantenimiento (octo-linux)"
v diag_ok 200; ok "diagnostico en la charla" $?
v linux_tarjeta 200; ok "linux apk add: tarjeta de permiso con el comando y cómo volver atrás" $?
v linux_cancelado 200; ok "rechazar en la tarjeta: no cambia nada" $?
v linux_doble 409; ok "un segundo clic en la misma tarjeta no cuenta (409)" $?
v linux_prohibido 200; ok "linux rm -rf /: prohibido" $?
v linux_mira 200; ok "linux uname -r: mira sin pedir permiso" $?
v abrir_terminal 202; ok "abre la terminal como persona" $?
sleep 3
chroot $R $P "$E lswt" | grep -q '^foot '; ok "la terminal (foot) abre" $?
chroot $R $P "$E wlrctl toplevel close app_id:octopus" 2>/dev/null || true
chroot $R sh -c 'T=$(cat /run/persona/panel.token); curl -s -H "X-Octopus-Token: $T" -H "Content-Type: application/json" -d "{\"app\":\"assistant\"}" http://127.0.0.1:7070/api/apps/launch' >/dev/null
sleep 2; chroot $R $P "$E lswt" | grep -q '^octopus '; ok "el asistente se muestra desde la página" $?
chroot $R $P "$E wlrctl toplevel close app_id:octopus"; sleep 2
chroot $R $P "$E lswt" | grep -q '^octopus '; [ $? = 1 ] && chroot $R pgrep -x octo-shell-gui >/dev/null; ok "cerrar el asistente lo oculta pero sigue corriendo" $?
chroot $R $P "$E /octopus/bin/octo-mostrar-escritorio"; sleep 1; chroot $R $P "$E grim /tmp/escritorio.png"; cp $R/tmp/escritorio.png $O/
python3 -c "from PIL import Image; im=Image.open('$O/escritorio.png').convert('RGB'); p=im.getpixel((600,400)); exit(0 if p[2] > p[0] + 5 else 1)"; ok "mostrar escritorio deja a la vista el fondo (ventanas minimizadas)" $?
chroot $R $P "$E /octopus/bin/octo-menu" >/dev/null 2>&1 & sleep 2
chroot $R pgrep -x octo-lado >/dev/null; ok "el menú abre" $?
chroot $R $P "$E wlrctl pointer move -3000 -3000; $E wlrctl pointer move 800 300; $E wlrctl pointer click left"; sleep 1
chroot $R pgrep -x octo-lado >/dev/null; [ $? = 1 ]; ok "el menú se cierra al hacer clic en una ventana (no se queda con el teclado)" $?
chroot $R sh -c 'pkill -x labwc; pkill -x octo-escritorio; pkill -x octo-panel; pkill -x octo-shell-gui' 2>/dev/null || true
echo "capturas en $O"
exit $RES
