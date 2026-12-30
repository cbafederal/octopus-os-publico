#!/bin/bash
# El buscador en el sistema entero de una ISO ya armada, en QEMU: 4 GB, procesador sin AVX, pendrive de OCTOPUS (se crea OCTODATA), otro pendrive FAT32, disco NVMe con Windows (NTFS sucio) y otro con BitLocker.
# Uso (root): tests/archivos/qemu.sh ISO [CARPETA]     Cambia en una copia solo octo-archivos, octo-lado, octo-agent y arranque.sh (LADO = octo-lado compilado en Alpine). La ISO original no se toca.
cd "$(dirname "$0")/../.." || exit 1; ISO=$(realpath "$1"); T=${2:-/tmp/octo-archivos-qemu}; LADO=${LADO:-/tmp/chroot-esc/octopus/bin/octo-lado}; mkdir -p "$T/iso"; rm -rf "$T"/{m,p.img,w.img,pantalla.ppm}; mkdir "$T/m"; E="$T/iso/extra.cpio"
if [ ! -d "$T/raiz" ]; then xorriso -osirrox on -indev "$ISO" -extract / "$T/iso" 2>/dev/null; chmod -R u+w "$T/iso"; unsquashfs -q -n -d "$T/raiz" "$T/iso/octopus.sfs" >/dev/null; fi
R=$T/raiz; C="-m64 -O2 -static -s -Wno-format-truncation"; gcc $C -o "$R/octopus/bin/octo-archivos" archivos/octo-archivos.c; gcc $C -o "$R/octopus/bin/octo-agent" agent/octo-agent.c agent/cJSON.c common/acciones.c; install -m755 "$LADO" "$R/octopus/bin/octo-lado"; install -m755 alpine/arranque.sh "$R/etc/octopus/arranque.sh"
python3 -c "import cairosvg; cairosvg.svg2png(url='alpine/escritorio/iconos/l-documento.svg', write_to='$R/usr/share/octopus/iconos/l-documento.png', output_width=96, output_height=96)"
install -m755 tests/archivos/adentro.sh "$R/etc/octopus/prueba.sh"; rm -f "$T/iso/octopus.sfs" "$E"; mksquashfs "$R" "$T/iso/octopus.sfs" -comp lz4 -noappend -quiet -no-progress >/dev/null
cat > "$T/iso/boot/grub/grub.cfg" <<'G'
set timeout=0
menuentry x { linux /boot/vmlinuz console=ttyS0 loglevel=3
initrd /boot/initrd.xz }
G
rm -rf "$T/iso/boot/grub/i386-pc" "$T/iso/boot/efi.img" "$T/iso/boot/boot.cat"; OCTO_VERSION=prueba tools/armar-iso.sh "$T/iso" "$T/u.iso" >"$T/grub.log" 2>&1 || { tail -3 "$T/grub.log"; exit 1; }; truncate -s +2G "$T/u.iso"
truncate -s 300M "$T/p.img"; echo 'start=2048,type=c' | sfdisk -q "$T/p.img"; L=$(losetup -f --show -o 1048576 "$T/p.img"); mkfs.vfat -F32 -n FOTOS "$L" >/dev/null; export MTOOLS_SKIP_CHECK=1; mmd -i "$L" ::/OCTOPUS ::/Viaje; echo x > "$T/x"; mcopy -i "$L" "$T/x" "::/OCTOPUS/interno del brazo.txt"; mcopy -i "$L" "$T/x" "::/Viaje/Glaciar Perito Moreno.jpg"; for i in $(seq 60); do mmd -i "$L" "::/d$i"; done; losetup -d "$L"
truncate -s 5G "$T/w.img"; printf 'label: gpt\nstart=2048,size=2200M,type=EBD0A0A2-B9E5-4433-87C0-68B6B72699C7\ntype=EBD0A0A2-B9E5-4433-87C0-68B6B72699C7\n' | sfdisk -q "$T/w.img"; L=$(losetup -f --show -o 1048576 --sizelimit 2306867200 "$T/w.img"); mkntfs -Q -q -L Windows "$L"; ntfs-3g "$L" "$T/m"
python3 -I - "$T/m" <<'P'
import os, sys
m = sys.argv[1]
for d in ("Windows/System32", "Users/Nico/Documents/Contabilidad", "Users/Nico/AppData/Local", "Program Files/Cosa"): os.makedirs(f"{m}/{d}")
for f in ("Windows/System32/factura_interna.dll", "Users/Nico/AppData/Local/factura_cache.txt", "Program Files/Cosa/factura.exe"): open(f"{m}/{f}", "w").close()
open(f"{m}/Users/Nico/Documents/Contabilidad/Factura Epson Córdoba.pdf", "w").write("contenido de windows")
for d in range(200):
    os.makedirs(f"{m}/Users/Nico/Documents/c{d}")
    for i in range(100): open(f"{m}/Users/Nico/Documents/c{d}/planilla {d}-{i}.xlsx", "w").close()
P
umount "$T/m"; ntfsfix "$L" >/dev/null; losetup -d "$L"; printf '\xeb\x58\x90-FVE-FS-' | dd of="$T/w.img" bs=1 seek=2307915776 conv=notrunc status=none; H=$(sha256sum < "$T/w.img")
rm -f "$T/serie.log"; qemu-system-x86_64 -m 4096 -smp 2 -cpu Nehalem -display none -vga std -no-reboot -serial "file:$T/serie.log" -monitor "unix:$T/mon,server,nowait" -device qemu-xhci -drive if=none,id=u,format=raw,file="$T/u.iso" -device usb-storage,drive=u,bootindex=0 \
    -drive if=none,id=p,format=raw,file="$T/p.img" -device usb-storage,drive=p -drive if=none,id=w,format=raw,file="$T/w.img" -device nvme,serial=win,drive=w -nic none & Q=$!
for i in $(seq 900); do grep -aq FOTO "$T/serie.log" 2>/dev/null && [ ! -e "$T/pantalla.ppm" ] && { sleep 1; python3 -c "
import socket,time; s=socket.socket(socket.AF_UNIX); s.connect('$T/mon'); time.sleep(.5); s.send(b'screendump $T/pantalla.ppm\n'); time.sleep(3)"; }; grep -aq '^FIN' "$T/serie.log" 2>/dev/null && break; kill -0 $Q 2>/dev/null || break; sleep 1; done
sleep 10; kill $Q 2>/dev/null; wait $Q 2>/dev/null; grep -aE '^(OK|MAL|     )|^FIN' "$T/serie.log"
[ "$H" = "$(sha256sum < "$T/w.img")" ] && echo "OK   el disco de Windows quedó igual, byte por byte" || echo "MAL  cambió el disco de Windows"
! grep -aqE '^MAL' "$T/serie.log" && grep -aq '^FIN' "$T/serie.log"
