#!/bin/bash
# Pendrives, «Algo anda mal» y sudo, adentro de una ISO en QEMU, con pendrives USB emulados. Uso (root): qemu.sh ISO [GB del pendrive]
A=$(dirname "$(realpath "$0")"); ISO=$(realpath "$1"); GB=${2:-4}; T=${TMP_PEN:-/tmp/octo-pen}; mkdir -p $T; rm -f $T/*
truncate -s ${GB}G $T/uno.img; echo 'start=2048,type=c' | /usr/sbin/sfdisk -q $T/uno.img; mkfs.vfat -F 32 --offset 2048 -n VIEJO $T/uno.img $(( (GB<<20) - 1024 )) >/dev/null; echo gato > $T/a; mcopy -i $T/uno.img@@1M $T/a ::/foto.jpg; mcopy -i $T/uno.img@@1M $T/a ::/planilla.xlsx
truncate -s 1G $T/interno.img; echo 'start=2048,type=c' | /usr/sbin/sfdisk -q $T/interno.img; h=$(sha256sum < $T/interno.img)
MEM=${MEM:-3000} EXTRA="-drive if=none,id=u,format=raw,file=$ISO,snapshot=on -device qemu-xhci -device usb-storage,drive=u,removable=on -drive if=none,id=v,format=raw,file=$T/uno.img -device usb-storage,drive=v,removable=on,serial=ABC123 -nic user,model=e1000" python3 $A/../disco-ia/correr.py adentro $ISO $T/interno.img $A/adentro.sh 2400 > $T/salida.txt 2>&1; echo "rc $?"
grep -a '^R ' $T/salida.txt; [ "$h" = "$(sha256sum < $T/interno.img)" ] && echo "OK   el disco interno quedó igual, byte por byte" || echo "MAL  cambió el disco interno"
