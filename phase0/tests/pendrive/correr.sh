#!/bin/bash
# Arranca una ISO tal cual (sin modificarla) desde un USB en QEMU, con GUION metido en el initrd. Registro y fotos en $Q. ISO = carpeta «iso» de remendar-iso.sh.
# Uso (root): Q=CARPETA ISO=CARPETA_ISO correr.sh NOMBRE GUION IMAGEN SEGUNDOS [opciones del kernel]
# IMAGEN: cp LA.iso usb.img; truncate -s 6G usb.img. Con danio.sh: 1) la rompe dos veces; 2) la misma imagen de nuevo: reinicio con el pendrive dañado; 3) otra vez con octopus.limpio.
N=$1 G=$2 I=$3 T=$4 K=$5; : ${Q:?} ${ISO:?}; W=$ISO; L=$Q/$N.log; mkdir -p $Q/$N.x; install -m755 $G $Q/$N.x/prueba.sh;
cp $W/boot/initrd.xz $Q/$N.ini; while [ $(( $(stat -c %s $Q/$N.ini) % 4 )) -ne 0 ]; do printf '\0' >> $Q/$N.ini; done; (cd $Q/$N.x; ls | cpio -o -H newc --quiet) >> $Q/$N.ini
: > $L; timeout $T qemu-system-x86_64 -m 4096 -smp 2 -cpu Nehalem -display none -vga std -no-reboot -kernel $W/boot/vmlinuz -initrd $Q/$N.ini -append "console=ttyS0 loglevel=4 $K" -serial file:$L -monitor unix:$Q/$N.mon,server,nowait -nic user,model=e1000 -device intel-hda -device hda-duplex,audiodev=n -audiodev none,id=n -drive if=none,id=u,format=raw,file=$I -device qemu-xhci -device usb-storage,drive=u & P=$!
n=0; while kill -0 $P 2>/dev/null; do m=$(grep -ac '^FOTO' $L); if [ "${m:-0}" -gt $n ]; then n=$((n+1)); f=$(grep -a '^FOTO' $L | sed -n ${n}p | tr -d '\r' | cut -d' ' -f2)
python3 -I -c "
import socket,time; s=socket.socket(socket.AF_UNIX); s.connect('$Q/$N.mon'); time.sleep(.1); s.send(b'screendump $Q/$N.ppm\n'); time.sleep(1.5)
from PIL import Image; Image.open('$Q/$N.ppm').convert('RGB').save('$Q/$N-$f.png')"; fi; grep -aq '^FIN' $L && break; sleep .5; done; kill $P 2>/dev/null; wait $P 2>/dev/null; echo termino >> $L
