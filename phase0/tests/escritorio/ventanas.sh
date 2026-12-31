#!/bin/bash
# Las ventanas y la barra en el escritorio de una ISO ya armada, sin pantalla (labwc headless): tamaño, clics repetidos en una PC lenta y «Sin guardar».
# Uso (root): tests/escritorio/ventanas.sh RAIZ [CAPTURAS]     RAIZ = octopus.sfs desarmado (la «raiz» de tools/remendar-iso.sh). No correrlo dos veces a la vez.
R=$(realpath "$1"); O=${2:-/tmp/octo-ventanas}; mkdir -p "$O"; MAL=0
ok() { if [ "$2" = 0 ]; then echo "OK   $1"; else echo "MAL  $1"; MAL=1; fi; }
p() { chroot "$R" su -s /bin/sh persona -c "export XDG_RUNTIME_DIR=/run/persona WAYLAND_DISPLAY=wayland-0; $1"; }
foto() { p 'grim /tmp/f.png'; cp "$R/tmp/f.png" "$O/$1.png"; }
aviso() { foto barra; python3 -W ignore -I -c "
from PIL import Image; import sys
im=Image.open(sys.argv[1]).convert('RGB'); w,h=im.size; sys.exit(0 if sum(abs(q[0]-232)<20 and abs(q[1]-178)<25 and abs(q[2]-90)<30 for q in im.crop((w-380,h-48,w,h-8)).getdata())>800 else 1)" "$O/barra.png"; }
ancho() { python3 -W ignore -I -c "
from PIL import Image; import sys
im=Image.open(sys.argv[1]).convert('RGB'); w,h=im.size; b=im.getpixel((60,20)); print(max([x for x in range(w) if all(abs(i-j)<4 for i,j in zip(im.getpixel((x,20)),b))]+[0])*100//w)" "$O/$1.png"; }
cuantas() { p lswt | grep -c '^octopus-ia '; }
clic() { p "wlrctl pointer move -4000 -4000; wlrctl pointer move $1 $2; wlrctl pointer click left"; }
lento() { chroot "$R" pkill -STOP -x octo-panel; ( sleep "$1"; chroot "$R" pkill -CONT -x octo-panel ) & }      # la página tarda: el título llega después que la ventana
fin() { chroot "$R" pkill -CONT -x octo-panel; for k in TERM KILL; do for q in octo-escritorio octo-ventana octo-barra labwc octo-panel octo-shell-gui waybar swaybg yad firefox dbus-daemon; do chroot "$R" pkill -$k -x "$q"; done; chroot "$R" pkill -$k -f '[-]-name octopus-ia'; sleep 1; done; } 2>/dev/null      # nunca «pkill -f NOMBRE» suelto: se mata a sí mismo y queda el escritorio viejo andando
trap fin EXIT; fin
for d in proc sys; do mountpoint -q "$R/$d" || mount --bind /$d "$R/$d"; done; mountpoint -q "$R/dev" || { mount --bind /dev "$R/dev"; mount -t tmpfs shm "$R/dev/shm"; }
for d in run tmp; do mountpoint -q "$R/$d" || mount -t tmpfs $d "$R/$d"; done; chmod 1777 "$R/tmp"
rm -rf "$R/run/octopus" "$R/run/persona" "$R/home/persona/.octopus-ia"; B=$R/run/octopus/biblioteca/precio_iva; mkdir -p "$B"; echo 'print(1)' > "$B/programa.py"
printf 'nombre=precio_iva\nversion=1\ndescripcion=Precio con IVA\n' > "$B/tentaculo.manifest"; echo '{"titulo":"Precio con IVA","icono":"$","campos":[]}' > "$B/ventana.json"; echo "estado=sin_particion disco=sda libre_mb=5000" > "$R/run/octopus/persist.txt"
chroot "$R" sh -c 'cd /; WLR_BACKENDS=headless setsid /octopus/bin/octo-escritorio >/dev/null 2>&1 </dev/null &'
for i in $(seq 100); do [ -S "$R/run/persona/wayland-0" ] && break; sleep .2; done; sleep 12
aviso; ok "arranca con el aviso «Sin guardar»" $?
lento 25; for i in 1 2 3 4 5; do p '/octopus/bin/octo-ventana ia' >/dev/null 2>&1 & sleep .7; done; for i in $(seq 90); do [ "$(cuantas)" -gt 0 ] && break; sleep 1; done; sleep 30
n=$(cuantas); [ "$n" = 1 ]; ok "5 clics mientras abre: 1 sola ventana (hay $n)" $?
foto ia; a=$(ancho ia); [ "$a" -ge 97 ]; ok "OCTOPUS IA ocupa todo el ancho ($a %)" $?
for v in panel brazos programas "programa precio_iva"; do
    m=$(cuantas); lento 8; for i in 1 2 3; do p "/octopus/bin/octo-ventana $v" >/dev/null 2>&1 & sleep .5; done; sleep 22; n=$(cuantas); [ $((n-m)) = 1 ]; ok "3 clics en «$v»: 1 ventana nueva (hay $((n-m)))" $?
    foto "${v// /-}"; a=$(ancho "${v// /-}"); [ "$a" -ge 97 ]; ok "  «$v» ocupa todo el ancho ($a %)" $?
done
m=$(cuantas); for v in ia programas; do p "/octopus/bin/octo-ventana $v" >/dev/null 2>&1 & done; sleep 8; [ "$(cuantas)" = "$m" ]; ok "con todo abierto, otro clic no repite ventanas" $?
p '/octopus/bin/octo-mostrar-escritorio'; sleep 2; foto antes; x=$(python3 -W ignore -I -c "
from PIL import Image; import sys
im=Image.open(sys.argv[1]).convert('RGB'); w,h=im.size; c=[x for x in range(w-380,w) for y in (h-38,h-18) if abs(im.getpixel((x,y))[0]-232)<20 and abs(im.getpixel((x,y))[2]-90)<30]; print(sum(c)//len(c), h-28)" "$O/antes.png")
clic $x; sleep 4; chroot "$R" pgrep -x yad >/dev/null; ok "tocar «Sin guardar» abre la pregunta" $?
echo "estado=montado disco=sda particion=sda3 libre_mb=5000" > "$R/run/octopus/persist.txt"; t=0; while aviso && [ $t -lt 60 ]; do sleep 2; t=$((t+2)); done
[ $t -le 14 ]; ok "ya guardado y con la ventana abierta, el aviso se va solo (${t} s)" $?; chroot "$R" pkill -x yad; sleep 13
echo "estado=sin_particion disco=sda" > "$R/run/octopus/persist.txt"; sleep 13; echo "estado=montado disco=sda" > "$R/run/octopus/persist.txt"; chroot "$R" pkill -RTMIN+9 -x waybar; sleep 2; ! aviso; ok "con la señal de octo-equipo, el aviso se va en 2 s" $?
[ "$(chroot "$R" pgrep -x waybar | wc -l)" = 2 ]; ok "la barra y los íconos siguen vivos" $?
[ $MAL = 0 ] && echo "TODO OK" || echo "HAY FALLAS"; exit $MAL
