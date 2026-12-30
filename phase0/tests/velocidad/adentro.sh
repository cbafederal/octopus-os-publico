#!/bin/sh
# Lo que corre adentro de OCTOPUS en tests/velocidad/medir.sh (por la salida serie). «abrir» termina cuando aparece la ventana.
export PATH=/octopus/bin:/usr/sbin:/usr/bin:/sbin:/bin
up() { cut -d' ' -f1 /proc/uptime; }; mem() { awk '/MemAvailable/{print int($2/1024)}' /proc/meminfo; }
D=$(sed -n 's# /medio .*##p;s# /mnt/medio .*##p' /proc/mounts | head -1); D=${D##*/}; case $D in sd??*) D=${D%%[0-9]*};; esac; [ -b /dev/$D ] || D=sda
leido() { awk -v d=$D '$3==d{print int($6/2048)}' /proc/diskstats; }
P() { su -s /bin/sh persona -c "export XDG_RUNTIME_DIR=/run/persona WAYLAND_DISPLAY=wayland-0; $1"; }
echo "M empieza $(up) disco=$D"; i=0; while [ ! -S /run/persona/wayland-0 ] && [ $i -lt 900 ]; do sleep .5; i=$((i+1)); done; echo "M escritorio $(up)"
i=0; while [ ! -s /run/persona/panel.token ] && [ $i -lt 240 ]; do sleep .5; i=$((i+1)); done; echo "M panel $(up)"
sleep 45; echo "M reposo libre=$(mem)MB leido=$(leido)MB firefox=$(pgrep -c firefox)"
abrir() { a=$(up); l=$(leido); P "octo-ventana $2" >/dev/null 2>&1; b=$(up); echo "M $1 $2 $(awk "BEGIN{print $b-$a}") s leido=$(( $(leido) - l ))MB libre=$(mem)MB"; }
cerrar() { pkill firefox; i=0; while pgrep firefox >/dev/null && [ $i -lt 40 ]; do sleep .5; i=$((i+1)); done; sleep 3; }
frio() { sync; echo 3 > /proc/sys/vm/drop_caches; sleep 2; }
abrir primera ia; sleep 10; cerrar; abrir segunda ia; sleep 10; abrir con_otra_abierta brazos; sleep 5; cerrar
frio; abrir fria ia; cerrar; frio; a=$(up); cat /usr/lib/firefox/libxul.so /usr/lib/firefox/omni.ja > /dev/null; echo "M leer_firefox $(awk "BEGIN{print $(up)-$a}") s"
echo FIN
