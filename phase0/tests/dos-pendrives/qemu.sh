#!/bin/bash
# Dos pendrives de OCTOPUS enchufados: arranca, guarda y avisa siempre sobre el que eligió la PC, y el otro queda igual byte por byte. BIOS y UEFI, 4 GB, sin KVM.
# Uso (root): tests/dos-pendrives/qemu.sh CARPETA_ISO_NUEVA(la «iso» de remendar-iso.sh) ISO_VIEJA [CARPETA] [CASO...]      Casos: a b c d e f g (d, e y f usan lo que deja a)
cd "$(dirname "$0")/../.." || exit 1; T=${3:-/tmp/octo-dos}; mkdir -p "$T"; V=$(realpath "$2"); casos=${*:4}; mal=0
if [ ! -f "$T/n.iso" ]; then
    rm -rf "$T/iso" "$T/x"; cp -a "$1" "$T/iso"; I=$T/iso; mkdir "$T/x"; install -m755 tests/dos-pendrives/adentro.sh "$T/x/prueba.sh"
    while [ $(( $(stat -c %s "$I/boot/initrd.xz") % 4 )) -ne 0 ]; do printf '\0' >> "$I/boot/initrd.xz"; done; ( cd "$T/x"; echo prueba.sh | cpio -o -H newc --quiet ) >> "$I/boot/initrd.xz"
    sed -i 's/quiet loglevel=3/console=ttyS0 loglevel=3/; s/^set timeout=10/set timeout=1/' "$I/boot/grub/grub.cfg"; sbattach --remove "$I/boot/vmlinuz" 2>/dev/null
    rm -rf "$I/boot/grub/i386-pc" "$I/boot/efi.img" "$I/boot/boot.cat" "$I"/octopus.firma*; OCTO_VERSION=prueba sh tools/armar-iso.sh "$I" "$T/n.iso" >"$T/iso.log" 2>&1 || { tail -3 "$T/iso.log"; exit 1; }
fi
nuevo() { cp --sparse=always "$2" "$T/$1.img"; truncate -s "$3" "$T/$1.img"; printf %s "$4" | dd of="$T/$1.img" bs=1 seek=440 conv=notrunc status=none; }
# correr NOMBRE bios|uefi PUERTO1 PUERTO2 ARRANCA(1|2) QUIEN
correr() {
    local o; [ "$5" = 1 ] && o=$4 || o=$3; local h=$(sha256sum < "$T/$o.img") L=$T/$1.log b1= b2= f=(); rm -f "$L"; [ "$5" = 1 ] && b1=,bootindex=0 b2=,bootindex=1 || b2=,bootindex=0 b1=,bootindex=1
    [ "$2" = uefi ] && { cp /usr/share/OVMF/OVMF_VARS_4M.fd "$T/vars.fd"; f=(-machine q35 -drive if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd -drive if=pflash,format=raw,file="$T/vars.fd"); }
    timeout 1200 qemu-system-x86_64 "${f[@]}" -m 4096 -smp 2 -cpu Nehalem -display none -vga std -no-reboot -serial "file:$L" -nic none -device qemu-xhci,id=x -drive if=none,id=p,format=raw,file="$T/$3.img" -device usb-storage,bus=x.0,port=1,drive=p$b1 -drive if=none,id=q,format=raw,file="$T/$4.img" -device usb-storage,bus=x.0,port=2,drive=q$b2 & local Q=$!
    while kill -0 $Q 2>/dev/null && ! grep -aq '^FIN' "$L" 2>/dev/null; do sleep 2; done; sleep 2; kill $Q 2>/dev/null; wait $Q 2>/dev/null
    echo "== $1: $2, arranca del puerto $5 ($6)"; grep -a '^R ' "$L" | cut -c1-420
    dice() { if eval "$2"; then echo "OK   $1"; else echo "MAL  $1"; mal=$((mal+1)); fi; }
    if [ "$6" = IGUALES ]; then dice "avisa y no escribe en ninguno" "grep -aq '^R crear Hay dos pendrives iguales' '$L' && [ '$h' = \"\$(sha256sum < '$T/$3.img')\" ] && [ '$h' = \"\$(sha256sum < '$T/$4.img')\" ]"; return; fi
    dice "arrancó del $6" "grep -aq '^R arranco $6' '$L'"; dice "guarda en el $6" "grep -aq '^R guarda $6' '$L'"; dice "Brazos explica el otro" "grep -a '^R ' '$L' | grep -q 'otro pendrive de OCTOPUS'"
    dice "el otro quedó igual, byte por byte" "[ '$h' = \"\$(sha256sum < '$T/$o.img')\" ]"
}
quiere() { [ -z "$casos" ] || [[ " $casos " = *" $1 "* ]]; }
[ -f "$T/dos.img" ] || { nuevo uno "$V" 4G UNO.; nuevo dos "$T/n.iso" 8G DOS.; nuevo tres "$T/n.iso" 8G TRES; nuevo cuatro "$T/n.iso" 8G CUAT; }
quiere a && correr a bios uno dos 2 DOS.          # el nuevo todavía no guarda; al lado, uno viejo
quiere b && correr b bios tres uno 1 TRES         # y al revés, también sin preparar
quiere c && correr c uefi uno dos 2 DOS.
quiere d && correr d bios tres dos 2 DOS.         # la misma versión en los dos: los distingue el número de OCTODATA
quiere e && correr e uefi dos cuatro 1 DOS.; quiere f && correr f bios dos cuatro 2 CUAT         # e: al lado, uno igual y limpio; f: arranca el que no tiene nada guardado
quiere g && { cp --sparse=always "$T/n.iso" "$T/cinco.img"; truncate -s 8G "$T/cinco.img"; cp --sparse=always "$T/cinco.img" "$T/seis.img"; correr g bios cinco seis 2 IGUALES; }      # dos iguales sin preparar
[ $mal = 0 ] && echo "TODO OK" || echo "$mal MAL"; exit $mal
