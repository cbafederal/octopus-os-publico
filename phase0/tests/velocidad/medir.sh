#!/bin/bash
# Cuánto tardan el escritorio y OCTOPUS IA en QEMU: 4 GB, 2 núcleos sin AVX, pendrive a 30 MB/s, sin KVM. Sirve para comparar antes y después, no como tiempo real.
# Uso (root): tests/velocidad/medir.sh ETIQUETA CARPETA_ISO(la «iso» de remendar-iso.sh) [OTRO.sfs]
ISO=$(realpath "$2"); S=${3:+$(realpath "$3")}; cd "$(dirname "$0")/../.." || exit 1; T=/tmp/octo-velocidad/$1; rm -rf $T; mkdir -p $T; cp -a "$ISO" $T/iso; I=$T/iso; [ -z "$S" ] || cp "$S" $I/octopus.sfs
while [ $(( $(stat -c %s $I/boot/initrd.xz) % 4 )) -ne 0 ]; do printf '\0' >> $I/boot/initrd.xz; done; cp tests/velocidad/adentro.sh $T/prueba.sh; (cd $T; echo prueba.sh | cpio -o -H newc --quiet) >> $I/boot/initrd.xz
sed -i 's/quiet loglevel=3/console=ttyS0 loglevel=3/; s/^set timeout=10/set timeout=1/' $I/boot/grub/grub.cfg; sbattach --remove $I/boot/vmlinuz 2>/dev/null
rm -rf $I/boot/grub/i386-pc $I/boot/efi.img $I/boot/boot.cat $I/octopus.firma*; OCTO_VERSION=prueba sh tools/armar-iso.sh $I $T/p.img >/dev/null 2>&1; rm -rf $T/iso; truncate -s 8G $T/p.img
timeout 1500 qemu-system-x86_64 -m 4096 -smp 2 -cpu Nehalem -display none -vga std -no-reboot -serial file:$T/log -nic none -device qemu-xhci -drive if=none,id=u,format=raw,file=$T/p.img,cache=none,throttling.bps-read=30000000 -device usb-storage,drive=u & Q=$!
while kill -0 $Q 2>/dev/null && ! grep -aq '^FIN' $T/log 2>/dev/null; do sleep 2; done; kill $Q 2>/dev/null; rm -f $T/p.img; echo "== $1"; grep -a '^M' $T/log
