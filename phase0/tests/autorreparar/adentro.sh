#!/bin/sh
# Corre ADENTRO de OCTOPUS en QEMU (lo mete tests/autorreparar/qemu.sh). Rompe el sistema a propósito y mira si se arregla SIN que nadie lo toque: esta prueba nunca llama a octo-cuida ni a octo-equipo.
# Las 20 primeras se eligieron antes de escribir el arreglador (2026-12-29). P = prevista; S = sorpresa: no se le preparó ningún arreglo.
# Vuelta 1: de las 5 sorpresas (15 a 19) arregló 1. Esas pasaron a previstas y entraron 5 sorpresas nuevas (21 a 25), elegidas sin tocar más el arreglador.
# Vuelta 2: 19 de 19 previstas y 0 de 5 sorpresas. Se agregaron arreglos por familia; 21 a 25 pasaron a previstas y entraron 26 a 30, elegidas en ese momento y sin arreglo propio.
# Vuelta 3: 5 de 6 previstas (falló la 22) y 2 de 5 sorpresas. 26, 27 y 28 pasaron a previstas.
# SOLO="26 27" corre algunas.
export PATH=/octopus/bin:/usr/sbin:/usr/bin:/sbin:/bin; B=/mnt/base
up() { cut -d' ' -f1 /proc/uptime; }
vivo() { for p in /proc/[0-9]*; do [ "${p#/proc/}" = $$ ] && continue; c=$(tr '\0' ' ' < $p/cmdline 2>/dev/null); case "$c" in *"$1"*) case "$(cut -d')' -f2 $p/stat 2>/dev/null)" in " Z"*|" T"*) ;; *) return 0;; esac;; esac; done; return 1; }
pid() { for p in /proc/[0-9]*; do c=$(tr '\0' ' ' < $p/cmdline 2>/dev/null); case "$c" in *"$1"*) echo ${p#/proc/}; return;; esac; done; }
web() { [ -n "$(printf 'GET / HTTP/1.0\r\n\r\n' | timeout 5 nc 127.0.0.1 7070 2>/dev/null | head -c 8)" ]; }
cual() { eval "$1" >/dev/null 2>&1; }
# rotura N TIPO "qué se rompe" "cómo" "cómo se sabe que está bien"
rotura() {
    [ -z "$SOLO" ] || case " $SOLO " in *" $1 "*) ;; *) return;; esac
    if ! cual "$5"; then echo "RES $1 $2 NOVALE 0 $3 (antes de romper ya no estaba bien)"; return; fi
    LN=$(cat /run/octopus/reparaciones.txt 2>/dev/null | wc -l); eval "$4" >/dev/null 2>&1; sleep 1; if cual "$5"; then case "$4" in kill\ -9*) echo "RES $1 $2 SI 1 $3";; *) if [ "$(wc -l < /run/octopus/reparaciones.txt)" -gt ${LN:-0} ]; then echo "RES $1 $2 SI 1 $3"; else echo "RES $1 $2 NOVALE 0 $3 (no se llegó a romper)"; fi;; esac; return; fi
    a=$(up); n=0; while [ $n -lt ${TOPE:-60} ]; do if cual "$5"; then sleep 2; if cual "$5"; then echo "RES $1 $2 SI $(awk "BEGIN{printf \"%.0f\", $(up)-$a}") $3"; [ -z "$6" ] || { sleep 11; echo "FOTO $6"; sleep 5; }; return; fi; fi; sleep 2; n=$((n+1)); done
    echo "RES $1 $2 NO $(awk "BEGIN{printf \"%.0f\", $(up)-$a}") $3"
}
i=0; while [ ! -S /run/persona/wayland-0 ] && [ $i -lt 300 ]; do sleep 1; i=$((i+1)); done
[ -d /data/octopus ] || octo-persist crear >/dev/null 2>&1; echo "R guarda $(grep ' /data ' /proc/mounts | cut -d' ' -f1-3)"; sleep 100
echo "FOTO antes"; sleep 4; echo "R sin romper nada, reparó: $(cat /run/octopus/reparaciones.txt 2>/dev/null | cut -f2,4 | tr '\n' ';')"
# lo que cambia el dueño no se toca
P=$(for p in $(cat /etc/apk/world); do case $p in *=*|*@*|*-*|linux*|firefox*) ;; tree|nano|htop|less|file|usbutils|pciutils) echo ${p%%[<>=~]*};; esac; done | head -1); [ -n "$P" ] || P=less
F=$(apk info -qL $P 2>/dev/null | grep bin/ | head -1); apk del $P >/dev/null 2>&1; echo "R dueño: saqué el programa $P (/$F)"; sleep 45; [ -e "/$F" ] || apk info -e $P >/dev/null 2>&1; [ -n "$F" ] && [ ! -e "/$F" ] && echo "RES 0 D SI 0 Respeta un programa que sacó el dueño" || echo "RES 0 D NO 0 Respeta un programa que sacó el dueño"

rotura 1 P "Se cae la conexión a la red" 'kill -9 $(pid "octo-net daemon")' 'vivo "octo-net daemon"' red
rotura 2 P "Se cae el Wi-Fi" 'kill -9 $(pid "/usr/libexec/iwd")' 'vivo "/usr/libexec/iwd"'
rotura 3 P "Se cae la puerta para otras IA" 'kill -9 $(pid "octo-mcp servir")' 'vivo "octo-mcp servir"'
rotura 4 P "Se cierran las pantallas de OCTOPUS" 'kill -9 $(pid octo-panel)' web
rotura 5 P "Las pantallas quedan congeladas" 'kill -STOP $(pid octo-panel)' web
rotura 6 P "Se borra el control de volumen" 'rm -f /octopus/bin/octo-volumen' 'cmp /octopus/bin/octo-volumen $B/octopus/bin/octo-volumen'
rotura 7 P "Se daña el programa de la IA" 'dd if=/dev/urandom of=/octopus/bin/octo-agent bs=4096 seek=20 count=8 conv=notrunc' 'cmp /octopus/bin/octo-agent $B/octopus/bin/octo-agent' ia
rotura 8 P "La terminal pierde los permisos" 'chmod 000 /usr/bin/foot' 'su -s /bin/sh persona -c "test -x /usr/bin/foot"'
rotura 9 P "Desaparece la carpeta de las pantallas" 'rm -rf /usr/share/octopus/panel' 'diff -r /usr/share/octopus/panel $B/usr/share/octopus/panel' carpeta
L=$(cd /usr/lib; ls libgtk-3.so.0.* | head -1); rotura 10 P "Queda cortada una pieza de Linux (libgtk)" "head -c 100000 $B/usr/lib/$L > /usr/lib/$L" "cmp /usr/lib/$L $B/usr/lib/$L"
rotura 11 P "Se llena la memoria de trabajo" 'dd if=/dev/zero of=/run/octopus/escritorio-viejo.log bs=1M' '[ $(df -k /run | awk "NR==2{print \$4}") -gt 20000 ]'
rotura 12 P "El pendrive se cierra para escritura" 'mount -o remount,ro /data' 'touch /data/x.txt'
echo '{"nombre":"Nico","n":1}' > /data/octopus/prueba-cuida.json; sleep 50
rotura 13 P "Se rompe un archivo guardado (corte de luz)" 'dd if=/dev/zero of=/data/octopus/prueba-cuida.json bs=25 count=1; sleep 4' 'grep -q Nico /data/octopus/prueba-cuida.json' archivo
rotura 14 P "Matan al que repara" 'kill -9 $(pid "octo-cuida servicio")' 'vivo "octo-cuida servicio"'
rotura 15 P "Se cierra la barra de abajo" 'kill -9 $(pidof waybar)' '[ $(pidof waybar | wc -w) -ge 2 ]'
rotura 16 P "Se pierde la salida a internet (la ruta)" 'ip route del default' 'ip route | grep ^default'
rotura 17 P "Se vacía la libreta de direcciones de internet (DNS)" ': > /etc/resolv.conf' 'grep nameserver /etc/resolv.conf'
rotura 18 P "Desaparece una pieza básica de Linux (/dev/null)" 'rm -f /dev/null; echo x > /dev/null' '[ -c /dev/null ]'
rotura 19 P "El reloj salta a 2010" 'date -s "2010-01-01 00:00:00"' '[ $(date +%Y) -ge 2026 ]'
rotura 21 P "Se apaga la red interna (lo)" 'ip link set lo down' 'ip addr show lo | grep -q "UP" && ip addr show lo | grep 127.0.0.1'
rotura 22 P "Se congela el escritorio (las ventanas)" 'kill -STOP $(pidof labwc)' '! grep -q ") T" /proc/$(pidof labwc)/stat'
rotura 23 P "Se desmonta la memoria compartida (/dev/shm)" 'umount -l /dev/shm' 'grep -q " /dev/shm " /proc/mounts'
rotura 24 P "Se borra la configuración de la barra" 'rm -rf /home/persona/.config/waybar; killall waybar' '[ -s /home/persona/.config/waybar/config ] && [ $(pidof waybar | wc -w) -ge 2 ]'
rotura 25 P "Se borra el usuario del escritorio" 'grep -v "^persona:" /etc/passwd > /tmp/pw; cat /tmp/pw > /etc/passwd' 'grep "^persona:" /etc/passwd'
rotura 26 P "Se borra la zona horaria" 'rm -f /etc/localtime' '[ -e /etc/localtime ]'
rotura 27 P "Se suelta el pendrive donde guarda" 'umount -l /data' 'grep -q " /data " /proc/mounts'
rotura 28 P "Se apaga la memoria comprimida" 'swapoff /dev/zram0' 'grep -q zram0 /proc/swaps'
rotura 29 S "Se cae el escritorio entero" 'kill -9 $(pidof labwc); sleep 1; rm -f /run/persona/wayland-0' '[ -S /run/persona/wayland-0 ] && [ $(pidof waybar | wc -w) -ge 2 ]'
rotura 30 S "Se borra toda la carpeta del usuario" 'rm -rf /home/persona' '[ "$(stat -c %U /home/persona)" = persona ] && [ -s /home/persona/.config/waybar/config ]'
echo "FOTO despues"; sleep 5; echo "R ---- lo que dice OCTOPUS:"; octo-agent decir "¿qué reparaste?" 2>&1 | sed 's/^/R /'; sed "s/^/R registro /" /run/octopus/reparaciones.txt; echo "R memoria del que repara: $(awk '/VmRSS/{print $2}' /proc/$(pid 'octo-cuida servicio')/status) kB, procesador: $(cut -d' ' -f14,15 /proc/$(pid 'octo-cuida servicio')/stat) centésimas en $(up) s"
sync; echo FIN
