#!/bin/sh
# Construye octopus-fase0.iso (i686, BIOS legacy). Requiere: gcc-multilib, xz-utils, cpio,
# grub-pc-bin, grub-common, xorriso, mtools, y un bzImage en $KERNEL (ver kernel/README).
set -eu
cd "$(dirname "$0")"
KERNEL=${KERNEL:-kernel/bzImage}
CF="-m32 -march=i686 -mtune=pentium-m -Os -static -s -Wno-format-truncation"
python3 tools/gen_font.py shell/font.h
mkdir -p out
gcc $CF -o out/octo-init  init/octo-init.c
gcc $CF -o out/octo-hal   hal/octo-hal.c
gcc $CF -o out/octo-shell shell/octo-shell.c -lm
gcc $CF -o out/octo-drv   drivers/octo-drv.c
gcc $CF -o out/octo-net   net/octo-net.c
gcc $CF -o out/octo-persist persist/octo-persist.c
gcc $CF -Icloud/bearssl/inc -Icloud -o out/octo-cloud cloud/octo-cloud.c cloud/bearssl/libbearssl32.a
gcc $CF -Icloud/bearssl/inc -Icloud -o out/octo-web web/octo-web.c cloud/bearssl/libbearssl32.a
gcc $CF -o out/octo-scan scan/octo-scan.c
gcc $CF -o out/octo-mcp mcp/octo-mcp.c agent/cJSON.c common/acciones.c
R=out/rootfs; rm -rf "$R"
mkdir -p "$R"/octopus/bin "$R"/octopus/tentaculos "$R"/etc/octopus "$R"/proc "$R"/sys "$R"/dev "$R"/run "$R"/tmp "$R"/mnt
cp out/octo-init "$R"/init
cp out/octo-hal out/octo-shell out/octo-drv out/octo-net out/octo-persist out/octo-cloud out/octo-web out/octo-scan out/octo-mcp "$R"/octopus/bin/
MODS=${MODS:-kernel/modules}
mkdir -p "$R"/lib && cp -a "$MODS"/lib/modules "$R"/lib/
rm -f "$R"/lib/modules/*/build "$R"/lib/modules/*/source
cp tentaculos/*.manifest "$R"/octopus/tentaculos/
echo "0.7.0" > "$R"/etc/octopus/version
( cd "$R" && sha256sum init octopus/bin/* octopus/tentaculos/* $(find lib -name "*.ko") > etc/octopus/SHA256SUMS )
( cd "$R" && find . | LC_ALL=C sort | cpio -o -H newc --quiet ) | xz -9 --check=crc32 > out/initrd.xz
I=out/iso; rm -rf "$I"; mkdir -p "$I"/boot/grub
cp "$KERNEL" "$I"/boot/vmlinuz
cp out/initrd.xz "$I"/boot/initrd.xz
cp iso/grub.cfg "$I"/boot/grub/grub.cfg
grub-mkrescue -o out/octopus-fase0.iso "$I" -- -volid OCTOPUS_F0 2>/dev/null
ls -la out/initrd.xz out/octopus-fase0.iso
sha256sum out/octopus-fase0.iso > out/octopus-fase0.iso.sha256
