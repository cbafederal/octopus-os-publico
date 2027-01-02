#!/bin/sh
# Servicios de la base Alpine. Lo corre octo-init: "antes" (dispositivos, antes de octo-hal y la shell) y
# "despues" (cuando ya está montada la persistencia OCTODATA, si hay).
case "$1" in
antes)
    mkdir -p /run/octopus /run/dbus /run/udev /dev/shm
    mount -t tmpfs -o mode=1777,nosuid,nodev shm /dev/shm 2>/dev/null   # memoria compartida (Wayland, Firefox)
    mkdir -p /dev/pts; mount -t devpts -o nosuid,noexec,gid=5,mode=620,ptmxmode=666 devpts /dev/pts 2>/dev/null   # terminales (foot)
    /sbin/udevd --daemon
    udevadm trigger --type=subsystems --action=add
    udevadm trigger --type=devices --action=add
    udevadm settle --timeout=20
    modprobe -q evdev; modprobe -q battery; modprobe -q ac
    # el procesador baja la velocidad cuando no hace falta: menos calor y más corriente para cargar la batería
    for g in /sys/devices/system/cpu/cpu*/cpufreq; do [ "$(cat $g/scaling_governor 2>/dev/null)" = performance ] && grep -qw ondemand $g/scaling_available_governors && echo ondemand > $g/scaling_governor; done 2>/dev/null
    # poca RAM (Celeron con 4 GB, una PC vieja con 3): mitad de la memoria comprimida como intercambio. No gasta el disco y evita que Firefox deje todo trabado.
    R=$(awk '/^MemTotal/ {print $2}' /proc/meminfo)
    if [ "$R" -lt 8000000 ] && modprobe -q zram num_devices=1 && [ -b /dev/zram0 ]; then
        echo lz4 > /sys/block/zram0/comp_algorithm 2>/dev/null; echo $((R / 2))K > /sys/block/zram0/disksize
        mkswap /dev/zram0 >/dev/null && swapon -p 100 /dev/zram0 && echo 100 > /proc/sys/vm/swappiness
    fi
    grep -q ' / overlay .*upperdir=/capa/disco/' /proc/mounts && : > /run/octopus/instalado
    dbus-uuidgen --ensure 2>/dev/null; dbus-daemon --system
    seatd -g seat -l silent >/dev/null 2>&1 &
    # instalador: solo se entra desde el menú de arranque, delante del equipo (la IA no puede llamarlo).
    # Con ventanas (cage + yad); si no abren, el de texto.
    if grep -q 'octopus.instalar' /proc/cmdline; then
        t=$(sed -n 's/.*octopus.instalar=\([a-zA-Z0-9]*\).*/\1/p' /proc/cmdline)
        if [ -z "$t" ] && command -v cage >/dev/null && command -v yad >/dev/null; then
            sleep 1; pkill -USR1 -x octo-logo; sleep 1; pkill -x octo-logo; mkdir -p -m 700 /run/octopus/xdg-instalar
            XDG_RUNTIME_DIR=/run/octopus/xdg-instalar LIBSEAT_BACKEND=seatd GDK_BACKEND=wayland \
                setsid -c cage -s -- /octopus/bin/octo-instalar-gui </dev/tty1 >/run/octopus/instalar-gui.log 2>&1
        fi
        [ -f /run/octopus/instalar-gui.ok ] || { pkill -x octo-logo; /octopus/bin/octo-logo texto; }
        [ -f /run/octopus/instalar-gui.ok ] || setsid -c /octopus/bin/octo-instalar </dev/${t:-tty1} >/dev/${t:-tty1} 2>&1
    fi
    ;;
despues)
    /octopus/bin/octo-admin arranque      # la contraseña de sudo; sin una elegida, root queda cerrado
    if [ -d /data/octopus ]; then                 # redes Wi-Fi guardadas en el pendrive
        mkdir -p -m 700 /var/lib/iwd; cp -p /data/octopus/wifi/*.psk /data/octopus/wifi/*.open /data/octopus/wifi/*.8021x /var/lib/iwd/ 2>/dev/null; : > /var/lib/iwd/.copiado      # iwd trabaja en memoria: si lo guardado está dañado, el Wi-Fi anda igual. octo-cuida copia los cambios al pendrive
    fi
    if [ -d /data/octopus ]; then                 # lo que se instala con apk queda bajado en OCTODATA
        mkdir -p /data/octopus/paquetes/cache; rm -rf /etc/apk/cache; ln -s /data/octopus/paquetes/cache /etc/apk/cache
    fi
    [ -d /data/octopus ] && : > /run/octopus/reponiendo
    ( nice -n 10 /octopus/bin/octo-equipo paquetes reponer; rm -f /run/octopus/reponiendo ) >/run/octopus/reponer.txt 2>&1 &
    /usr/libexec/iwd >/run/octopus/iwd.log 2>&1 &
    ( sleep 2; /octopus/bin/octo-volumen encender; k=$(cat /proc/asound/cards 2>/dev/null)      # las Intel nuevas tardan en aparecer: se mira medio minuto más
      i=0; while [ $i -lt 10 ]; do sleep 3; n=$(cat /proc/asound/cards 2>/dev/null); [ "$n" = "$k" ] || { k=$n; sleep 1; /octopus/bin/octo-volumen encender; /octopus/bin/octo-volumen avisar; }; i=$((i+1)); done ) >/dev/null 2>&1 &
    [ -f /data/octopus/reloj-local ] && [ ! -f /run/octopus/instalado ] && hwclock -s -l 2>/dev/null      # el Windows de esta PC guarda la hora local (lo anotó octo-cloud): sin internet también queda bien
    ( i=0; while [ $i -lt 720 ]; do ip route | grep -q ^default && /octopus/bin/octo-cloud hora auto && break; sleep 5; i=$((i+1)); done ) >/run/octopus/hora.log 2>&1 &   # al conectarse, en hora solo
    /octopus/bin/octo-archivos servicio >/run/octopus/archivos.log 2>&1 &      # buscador de archivos: presta OCTODATA sin claves y abre el disco de Windows si el dueño lo pide
    ( sleep 20; exec /octopus/bin/octo-brazos servicio ) >/run/octopus/brazos.log 2>&1 &      # los pendrives del hub: cerebros, bases y Python para usar sin internet
    ( sleep 900; exec nice -n 15 /octopus/bin/octo-agent practica siempre ) >/run/octopus/practica.log 2>&1 &      # practica en los ratos libres; octo_aprende decide cuándo
    [ -x /etc/octopus/prueba.sh ] && /etc/octopus/prueba.sh >/dev/ttyS0 2>&1 &   # solo en pruebas
    ;;
esac
exit 0
