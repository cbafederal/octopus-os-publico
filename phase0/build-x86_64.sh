#!/bin/sh
# Construye octopus-x86_64.iso: Live USB de 64 bits que arranca por UEFI y por BIOS, para equipos
# con IA local (ej. HP i5 / 24 GB). Corre en RAM y no toca el disco de la máquina.
# Requiere: gcc, gcc-multilib, xz-utils, cpio, grub-efi-amd64-bin, grub-pc-bin, grub-common, xorriso,
# mtools, python3.12; kernel x86_64 en $KERNEL (ver kernel/README, con namespaces y seccomp para la jaula de octo-py)
# y llama-server estático en $LLAMA (ver infer/README). Python va en /octopus/python (tools/armar-python.sh).
# SSH (dropbear) necesita git y musl-tools (tools/armar-dropbear.sh). Arranque: ver tools/armar-iso.sh (shim-signed,
# grub-efi-amd64-signed, grub-efi-ia32-bin, sbsigntool, dosfstools; llave de firma en ~/.octopus-firma).
set -eu
cd "$(dirname "$0")"
KERNEL=${KERNEL:-kernel/bzImage-x86_64}
LLAMA=${LLAMA:-../../llama.cpp/build/bin/llama-server}
VERSION=0.9.1
C64="-m64 -O2 -static -s -Wno-format-truncation"
C32="-m32 -march=i686 -Os -static -s -Wno-format-truncation"
python3 tools/gen_font.py shell/font.h
O=out64; mkdir -p $O
gcc $C64 -o $O/octo-init  init/octo-init.c
gcc $C64 -o $O/octo-hal   hal/octo-hal.c
gcc $C64 -o $O/octo-shell shell/octo-shell.c -lm
gcc $C64 -o $O/octo-drv   drivers/octo-drv.c
gcc $C64 -o $O/octo-net   net/octo-net.c
gcc $C64 -o $O/octo-persist persist/octo-persist.c
gcc $C64 -o $O/octo-scan  scan/octo-scan.c
gcc $C64 -o $O/octo-infer infer/octo-infer.c
gcc $C64 -o $O/octo-agent agent/octo-agent.c agent/cJSON.c common/acciones.c
gcc $C64 -o $O/octo-mcp   mcp/octo-mcp.c agent/cJSON.c common/acciones.c
gcc $C64 -o $O/octo-py    py/octo-py.c common/acciones.c
gcc $C64 -o $O/octo-ssh   ssh/octo-ssh.c common/acciones.c
tools/armar-dropbear.sh $O/dropbearmulti   # servidor SSH (musl, solo llave, sin túneles): baja el código una vez al compilar
# octo-cloud y octo-web usan BearSSL de 32 bits: corren con IA32_EMULATION del kernel
gcc $C32 -Icloud/bearssl/inc -Icloud -o $O/octo-cloud cloud/octo-cloud.c cloud/bearssl/libbearssl32.a
gcc $C32 -Icloud/bearssl/inc -Icloud -o $O/octo-web web/octo-web.c cloud/bearssl/libbearssl32.a
cp "$LLAMA" $O/llama-server && strip $O/llama-server
R=$O/rootfs; rm -rf "$R"
mkdir -p "$R"/octopus/bin "$R"/octopus/tentaculos "$R"/octopus/modelos "$R"/etc/octopus "$R"/proc "$R"/sys "$R"/dev "$R"/run "$R"/tmp "$R"/mnt "$R"/lib/modules
cp $O/octo-init "$R"/init
for b in octo-hal octo-shell octo-drv octo-net octo-persist octo-scan octo-infer octo-agent octo-mcp octo-py octo-ssh dropbearmulti octo-cloud octo-web llama-server; do cp $O/$b "$R"/octopus/bin/; done
cp tentaculos/*.manifest "$R"/octopus/tentaculos/
tools/armar-python.sh "$R"/octopus/python   # Python + stdlib para la jaula, sin internet
tools/armar-paquetes.sh "$R"/octopus/python # paquetes de py/paquetes.txt (bajan una vez al compilar; la imagen no usa internet)
sed -i 's/^estado=.*/estado=activo/; s/^version=.*/version=0.2.0/; s/^descripcion=.*/descripcion=IA local offline: entiende órdenes, planifica y actúa con permisos/' "$R"/octopus/tentaculos/ia-local.manifest
sed -i 's/^estado=.*/estado=activo/; s/^descripcion=.*/descripcion=puerta SSH apagada por defecto: una IA de otra PC (ej. Claude Desktop) usa MCP con llave (ssh prender)/' "$R"/octopus/tentaculos/ssh.manifest
echo "$VERSION-x86_64" > "$R"/etc/octopus/version
# usuario sin privilegios para las IA que entran por SSH: su "shell" es octo-mcp (solo la puerta MCP, nunca una consola)
printf 'root:*:0:0:root:/:/octopus/bin/octo-shell\noctopus:*:1000:1000:IA por SSH:/run/octopus/ssh:/octopus/bin/octo-mcp\nnobody:*:65534:65534:nobody:/:/nonexistent\n' > "$R"/etc/passwd
printf 'root:x:0:\noctopus:x:1000:\nnogroup:x:65534:\n' > "$R"/etc/group
echo /octopus/bin/octo-mcp > "$R"/etc/shells
( cd "$R" && sha256sum init octopus/bin/* octopus/tentaculos/* > etc/octopus/SHA256SUMS )
( cd "$R" && find . | LC_ALL=C sort | cpio -o -H newc --quiet ) | xz -9 --check=crc32 > $O/initrd.xz
I=$O/iso; rm -rf "$I"; mkdir -p "$I"/boot/grub
cp "$KERNEL" "$I"/boot/vmlinuz
cp $O/initrd.xz "$I"/boot/initrd.xz
cp iso/grub-x86_64.cfg "$I"/boot/grub/grub.cfg
tools/armar-iso.sh "$I" $O/octopus-x86_64.iso   # BIOS, UEFI 64 (con o sin Secure Boot) y UEFI 32; MBR sin GPT
ls -la $O/initrd.xz $O/octopus-x86_64.iso
sha256sum $O/octopus-x86_64.iso > $O/octopus-x86_64.iso.sha256
