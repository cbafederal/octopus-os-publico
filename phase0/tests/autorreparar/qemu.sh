#!/bin/bash
# Rompe OCTOPUS de 30 maneras y cuenta cuántas arregla solo. QEMU, 4 GB, sin KVM. Deja registro y fotos reales en CARPETA/pruebas.
# Uso (root): tests/autorreparar/qemu.sh CARPETA_ISO(la «iso» de remendar-iso.sh) [CARPETA] [vivo] [disco]
cd "$(dirname "$0")/../.." || exit 1; ISO=$(realpath "$1"); T=${2:-/tmp/octo-romper}; shift 2; que=${*:-vivo disco}; mkdir -p "$T/pruebas"; R=$T/pruebas
armar() { # GUION SALIDA
    local I=$T/iso; rm -rf "$I" "$T/x"; cp -a "$ISO" "$I"; mkdir "$T/x"; install -m755 "$1" "$T/x/prueba.sh"; [ -z "$SOLO" ] || sed -i "2i SOLO=\"$SOLO\"" "$T/x/prueba.sh"
    while [ $(( $(stat -c %s "$I/boot/initrd.xz") % 4 )) -ne 0 ]; do printf '\0' >> "$I/boot/initrd.xz"; done; ( cd "$T/x"; echo prueba.sh | cpio -o -H newc --quiet ) >> "$I/boot/initrd.xz"
    sed -i 's/quiet loglevel=3/console=ttyS0 loglevel=3/; s/^set timeout=10/set timeout=1/' "$I/boot/grub/grub.cfg"; sbattach --remove "$I/boot/vmlinuz" 2>/dev/null
    rm -rf "$I/boot/grub/i386-pc" "$I/boot/efi.img" "$I/boot/boot.cat" "$I"/octopus.firma*; OCTO_VERSION=prueba sh tools/armar-iso.sh "$I" "$2" >"$T/iso.log" 2>&1 || { tail -3 "$T/iso.log"; exit 1; }; rm -rf "$I"; truncate -s 8G "$2"
}
foto() { python3 -I - "$T/mon" "$T/f.ppm" <<'P'
import socket, sys, time
s = socket.socket(socket.AF_UNIX); s.connect(sys.argv[1]); time.sleep(.3); s.send(f"screendump {sys.argv[2]}\n".encode()); time.sleep(1.5)
P
python3 -I -c "from PIL import Image; import sys; Image.open(sys.argv[1]).convert('RGB').save(sys.argv[2])" "$T/f.ppm" "$R/$1.png"; }
correr() { # NOMBRE IMAGEN USB(si|no) SEGUNDOS
    local L=$R/$1.log d=(-device qemu-xhci -device usb-storage,drive=u) n=0; [ "$3" = si ] || d=(-device ahci,id=a -device ide-hd,drive=u,bus=a.0); rm -f "$L" "$T/mon"
    timeout "$4" qemu-system-x86_64 -m 4096 -smp 2 -cpu Nehalem -display none -vga std -no-reboot -serial "file:$L" -monitor "unix:$T/mon,server,nowait" -nic user,model=e1000 -drive if=none,id=u,format=raw,file="$2" "${d[@]}" & local Q=$!
    while kill -0 $Q 2>/dev/null; do m=$(grep -ac '^FOTO' "$L" 2>/dev/null); while [ "${m:-0}" -gt $n ]; do n=$((n+1)); foto "$1-$(grep -a '^FOTO' "$L" | sed -n "${n}p" | tr -d '\r' | cut -d' ' -f2)"; done; grep -aq '^FIN' "$L" 2>/dev/null && break; sleep 1; done
    sleep 1; kill $Q 2>/dev/null; wait $Q 2>/dev/null; grep -a '^R\(ES\)\? ' "$L" | tr -d '\r'
}
case " $que " in *" vivo "*) armar tests/autorreparar/adentro.sh "$T/vivo.img"; correr vivo "$T/vivo.img" si 3400;; esac
case " $que " in *" disco "*) # 20: instalado en el disco, con el programa que arranca todo dañado: antes, pantalla muerta para siempre
    cat > "$T/disco.sh" <<'P'
#!/bin/sh
i=0; while [ ! -S /run/persona/wayland-0 ] && [ $i -lt 300 ]; do sleep 1; i=$((i+1)); done; sleep 75; echo "FOTO escritorio"; sleep 4; sed 's/^/R /' /run/octopus/reparaciones.txt
[ -S /run/persona/wayland-0 ] && cmp /octopus/bin/octo-init /mnt/base/octopus/bin/octo-init && [ "$(cat /mnt/capa/disco/arranques)" = 0 ] && [ "$(cat /home/persona/mio.txt)" = "lo mío" ] && echo "RES 20 P SI 0 No arranca: se dañó el programa que prende todo" || echo "RES 20 P NO 0 No arranca: se dañó el programa que prende todo"; sync; echo FIN
P
    armar "$T/disco.sh" "$T/disco.img"; python3 -I -c "import struct,sys; f=open(sys.argv[1],'r+b'); f.seek(478); f.write(struct.pack('<B3sB3sII',0,b'\xfe\xff\xff',0x83,b'\xfe\xff\xff',8388608,8388608))" "$T/disco.img"; l=$(losetup -f --show -o $((8388608*512)) "$T/disco.img"); mkfs.ext4 -q -F -L OCTOSISTEMA "$l"; mkdir -p "$T/m"; mount "$l" "$T/m"
    mkdir -p "$T/m/arriba/octopus/bin" "$T/m/arriba/home/persona"; echo "$(sed -n s/^VERSION=//p build-alpine.sh)-alpine-x86_64" > "$T/m/version"; head -c 900000 /dev/urandom > "$T/m/arriba/octopus/bin/octo-init"; chmod 755 "$T/m/arriba/octopus/bin/octo-init"; echo "lo mío" > "$T/m/arriba/home/persona/mio.txt"; umount "$T/m"; losetup -d "$l"
    correr disco "$T/disco.img" no 700;; esac
echo "== $(cat "$R"/*.log | tr -d '\r' | grep -a '^RES [1-9]' | grep -c ' SI ') de $(cat "$R"/*.log | grep -ac '^RES [1-9]') roturas arregladas solo"
