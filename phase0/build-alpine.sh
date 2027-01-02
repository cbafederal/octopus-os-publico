#!/bin/sh
# Construye octopus-alpine-x86_64.iso: OCTOPUS sobre base Alpine Linux (kernel, drivers, firmwares, Wi-Fi, Firefox)
# con la capa propia (octo-shell, broker, MCP, SSH, jaula Python, agente). Corre desde el pendrive sin tocar el disco;
# el sistema va comprimido (squashfs) y los cambios quedan en RAM. Arranca por BIOS, UEFI 32/64 y Secure Boot.
# Requiere lo de build-x86_64.sh (sin llama-server), squashfs-tools y red a dl-cdn.alpinelinux.org la primera vez.
set -eu
cd "$(dirname "$0")"
VERSION=0.25.5
C64="-m64 -O2 -static -s -Wno-format-truncation"
C32="-m32 -march=i686 -Os -static -s -Wno-format-truncation"
python3 tools/gen_font.py shell/font.h
O=out-alpine; mkdir -p $O
gcc $C64 -o $O/octo-init  init/octo-init.c
gcc $C64 -o $O/octo-hal   hal/octo-hal.c
gcc $C64 -o $O/octo-shell shell/octo-shell.c -lm
gcc $C64 -o $O/octo-net   net/octo-net.c
gcc $C64 -o $O/octo-persist persist/octo-persist.c
gcc $C64 -o $O/octo-scan  scan/octo-scan.c
gcc $C64 -o $O/octo-archivos archivos/octo-archivos.c
gcc $C64 -o $O/octo-infer infer/octo-infer.c
gcc $C64 -o $O/octo-agent agent/octo-agent.c agent/cJSON.c common/acciones.c
gcc $C64 -o $O/octo-mcp   mcp/octo-mcp.c agent/cJSON.c common/acciones.c
gcc $C64 -o $O/octo-py    py/octo-py.c common/acciones.c
gcc $C64 -o $O/octo-ssh   ssh/octo-ssh.c common/acciones.c
gcc $C64 -o $O/octo-panel panel/octo-panel.c agent/cJSON.c common/acciones.c
gcc $C64 -o $O/octo-linux linux/octo-linux.c common/acciones.c
gcc $C64 -o $O/octo-cuida cuida/octo-cuida.c agent/cJSON.c -lm; gcc $C64 -o $O/octo-solucion solucion/octo-solucion.c; gcc $C64 -o $O/octo-logo logo/octo-logo.c
gcc $C32 -Icloud/bearssl/inc -Icloud -o $O/octo-cloud cloud/octo-cloud.c cloud/bearssl/libbearssl32.a
gcc $C32 -Icloud/bearssl/inc -Icloud -o $O/octo-web web/octo-web.c cloud/bearssl/libbearssl32.a
tools/armar-dropbear.sh $O/dropbearmulti
[ -x $O/python/usr/bin/python3 ] || { tools/armar-python.sh $O/python && tools/armar-paquetes.sh $O/python; }
echo "$VERSION-alpine-x86_64" > $O/version
VERSION_FILE=$O/version tools/armar-alpine.sh $O $O/base
I=$O/iso; rm -rf "$I"; mkdir -p "$I/boot/grub"
cp $O/base/vmlinuz "$I/boot/vmlinuz"; cp $O/base/initrd.xz "$I/boot/initrd.xz"; cp $O/base/octopus.sfs "$I/octopus.sfs"
cp iso/grub-x86_64.cfg "$I/boot/grub/grub.cfg"
OCTO_VERSION=$VERSION tools/armar-iso.sh "$I" $O/octopus-alpine-x86_64.iso
ls -la $O/octopus-alpine-x86_64.iso
sha256sum $O/octopus-alpine-x86_64.iso > $O/octopus-alpine-x86_64.iso.sha256
