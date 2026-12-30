#!/bin/sh
# Arma la ISO híbrida x86_64 de OCTOPUS para que arranque en la mayor cantidad de configuraciones de BIOS:
#   - BIOS/Legacy/CSM (GRUB i386-pc, como CD y como pendrive)
#   - UEFI de 64 bits con Secure Boot APAGADO o PRENDIDO: shim firmado por Microsoft -> GRUB firmado por Canonical ->
#     kernel firmado con la llave de OCTOPUS. Con Secure Boot prendido, la primera vez aparece MokManager (pantalla azul)
#     para registrar OCTOPUS.cer una sola vez.
#   - UEFI de 32 bits con CPU de 64 bits (Atom/Celeron Bay Trail y similares): BOOTIA32.EFI (GRUB i386-efi)
# Tabla de particiones MBR (sin GPT): 1 = la ISO, 2 = partición EFI; así octo-persist agrega OCTODATA como 3.
# Requiere: grub-pc-bin grub-efi-ia32-bin grub-efi-amd64-signed shim-signed sbsigntool openssl xorriso mtools dosfstools
# Uso: tools/armar-iso.sh CARPETA_ISO SALIDA.iso      (CARPETA_ISO con boot/vmlinuz, boot/initrd.xz, boot/grub/grub.cfg)
# Llave de firma: $OCTO_FIRMA (por omisión ~/.octopus-firma). Se crea una vez; GUARDALA y no la subas al repo:
# con otra llave, quien ya registró OCTOPUS.cer tiene que registrar la nueva.
set -eu
I=$1; SALIDA=$2
F=${OCTO_FIRMA:-$HOME/.octopus-firma}
G=/usr/lib/grub
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
if [ ! -f "$F/octopus.key" ]; then
    mkdir -p "$F"; chmod 700 "$F"
    openssl req -new -x509 -newkey rsa:2048 -nodes -sha256 -days 36500 -subj "/CN=OCTOPUS OS - Nicolas Bergese/" \
        -keyout "$F/octopus.key" -out "$F/octopus.crt" 2>/dev/null
    openssl x509 -in "$F/octopus.crt" -outform DER -out "$F/OCTOPUS.cer"
    echo "llave de firma nueva en $F (guardala: sin ella, otra compilación pide registrar una llave nueva)"
fi
# kernel firmado (shim lo verifica con Secure Boot prendido; sin Secure Boot la firma no molesta)
sbsign --key "$F/octopus.key" --cert "$F/octopus.crt" --output "$T/vmlinuz" "$I/boot/vmlinuz" 2>/dev/null
mv "$T/vmlinuz" "$I/boot/vmlinuz"
cp "$F/OCTOPUS.cer" "$I/OCTOPUS.cer"
: > "$I/.octopus-x64"                                   # marca para que cada GRUB encuentre la ISO
mkdir -p "$I/.disk" "$I/EFI/ubuntu"; echo "OCTOPUS OS x86_64" > "$I/.disk/info"
# el GRUB firmado de Canonical (gcdx64) busca su grub.cfg en /EFI/ubuntu o en /boot/grub del medio: le damos los dos
cat > "$T/puente.cfg" <<'EOF'
search --no-floppy --set=root --file /.octopus-x64
set prefix=($root)/boot/grub
configfile ($root)/boot/grub/grub.cfg
EOF
cp "$T/puente.cfg" "$I/EFI/ubuntu/grub.cfg"
# BIOS: núcleo El Torito + módulos
mkdir -p "$I/boot/grub/i386-pc"
cp $G/i386-pc/*.mod $G/i386-pc/*.lst "$I/boot/grub/i386-pc/"
grub-mkimage -O i386-pc-eltorito -p /boot/grub -c "$T/puente.cfg" -o "$I/boot/grub/i386-pc/eltorito.img" \
    biosdisk iso9660 part_msdos search search_fs_file configfile normal linux echo
# UEFI 32 bits: GRUB i386-efi autónomo (módulos adentro)
grub-mkstandalone -O i386-efi -o "$T/BOOTIA32.EFI" --modules="part_msdos part_gpt iso9660 fat search search_fs_file configfile normal linux echo all_video efi_gop efi_uga gfxterm" \
    "boot/grub/grub.cfg=$T/puente.cfg"
# lista firmada de lo que cambia entre versiones: octo-actualizar no instala nada que no la cumpla
{ echo "version=${OCTO_VERSION:?falta OCTO_VERSION}"; for f in boot/vmlinuz boot/initrd.xz octopus.sfs; do echo "$(sha256sum < "$I/$f" | cut -d' ' -f1)  ${f##*/}"; done; } > "$I/octopus.firma"
openssl dgst -sha256 -sign "$F/octopus.key" -out "$I/octopus.firma.sig" "$I/octopus.firma"
# partición EFI
mkdir -p "$T/esp/EFI/BOOT"
cp /usr/lib/shim/shimx64.efi.signed.latest "$T/esp/EFI/BOOT/BOOTX64.EFI"
cp /usr/lib/shim/mmx64.efi "$T/esp/EFI/BOOT/mmx64.efi"
cp $G/x86_64-efi-signed/gcdx64.efi.signed "$T/esp/EFI/BOOT/grubx64.efi"
cp "$T/BOOTIA32.EFI" "$T/esp/EFI/BOOT/BOOTIA32.EFI"
mkdir -p "$T/esp/EFI/ubuntu"; cp "$T/puente.cfg" "$T/esp/EFI/ubuntu/grub.cfg"
cp "$F/OCTOPUS.cer" "$T/esp/OCTOPUS.cer"
KB=$(( $(du -sk "$T/esp" | cut -f1) + 1024 ))
mkfs.fat -C -n OCTO_EFI "$T/efi.img" $KB >/dev/null
mcopy -s -i "$T/efi.img" "$T/esp/EFI" "$T/esp/OCTOPUS.cer" ::/
cp "$T/efi.img" "$I/boot/efi.img"
xorriso -as mkisofs -quiet -r -J -V OCTOPUS_X64 -o "$SALIDA" \
    --grub2-mbr $G/i386-pc/boot_hybrid.img -iso_mbr_part_type 0x17 \
    -append_partition 2 0xef "$T/efi.img" \
    -c boot/boot.cat -b boot/grub/i386-pc/eltorito.img -no-emul-boot -boot-load-size 4 -boot-info-table --grub2-boot-info \
    -eltorito-alt-boot -e boot/efi.img -no-emul-boot \
    "$I"
