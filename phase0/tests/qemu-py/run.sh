#!/bin/sh
# Prueba la jaula de Python y la puerta MCP DENTRO de la imagen x86_64, con su kernel real, en QEMU.
# Requiere haber corrido build-x86_64.sh (usa out64/initrd.xz) y qemu-system-x86_64.
# Uso: tests/qemu-py/run.sh [ram_mb]
set -eu
cd "$(dirname "$0")/../.."
RAM=${1:-2048}; KERNEL=${KERNEL:-kernel/bzImage-x86_64}; T=/tmp/octo-qemu-py
rm -rf $T; mkdir -p $T/raiz/prueba
gcc -m64 -O2 -static -s -o $T/raiz/init tests/qemu-py/prueba-init.c
cp tests/py/prueba_py.py tests/mcp/prueba_mcp.py $T/raiz/prueba/
( cd $T/raiz && find . | LC_ALL=C sort | cpio -o -H newc --quiet ) | xz -9 --check=crc32 > $T/prueba.cpio.xz
cat out64/initrd.xz $T/prueba.cpio.xz > $T/initrd-prueba.xz     # el segundo archivo pisa /init
ACEL=""; [ -w /dev/kvm ] && ACEL="-enable-kvm -cpu host"
timeout 1800 qemu-system-x86_64 $ACEL -m "$RAM" -smp 2 -kernel "$KERNEL" -initrd $T/initrd-prueba.xz \
    -append "console=ttyS0,115200 loglevel=4" -display none -serial file:$T/serie.log -no-reboot -net none || true
grep -E "^(OK|MAL|  OK|  FALLA|[0-9]+(/| OK)|Python|PRUEBA_)" $T/serie.log
grep -q "PRUEBA_FIN estado=0 jaula=0 mcp=0" $T/serie.log
