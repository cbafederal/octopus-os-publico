#!/bin/sh
# Prueba que la ISO x86_64 arranque en todas las configuraciones de firmware que cubre tools/armar-iso.sh, en QEMU:
# BIOS como pendrive y como CD, UEFI 64 bits sin Secure Boot, UEFI 64 bits CON Secure Boot (llaves de Microsoft) antes
# y después de registrar OCTOPUS.cer en MOK, y UEFI de 32 bits (como las Bay Trail). Usa la entrada de diagnóstico
# (consola serie) y da por bueno cuando el kernel de OCTOPUS llega a correr /init.
# Requiere: build-x86_64.sh hecho (out64/initrd.xz), qemu-system-x86, ovmf, ovmf-ia32, virt-firmware (pip), y lo de armar-iso.sh.
set -eu
cd "$(dirname "$0")/../.."
KERNEL=${KERNEL:-kernel/bzImage-x86_64}; T=/tmp/octo-arranque; F=${OCTO_FIRMA:-$HOME/.octopus-firma}
rm -rf $T; mkdir -p $T/iso/boot/grub
cp "$KERNEL" $T/iso/boot/vmlinuz; cp out64/initrd.xz $T/iso/boot/
sed 's/^set default=0/set default=1/; s/^set timeout=.*/set timeout=1/' iso/grub-x86_64.cfg > $T/iso/boot/grub/grub.cfg
tools/armar-iso.sh $T/iso $T/prueba.iso >/dev/null
OV=/usr/share/OVMF; R=0; GUID=605dab50-e046-4300-abb6-3dd810dd8b23
arrancar() {   # nombre, esperado (si|no), opciones de qemu...
    n=$1; esp=$2; shift 2; log=$T/$n.log
    qemu-system-x86_64 -m 1024 -display none -serial file:$log -no-reboot "$@" & q=$!
    for i in $(seq 240); do grep -q "Run /init as init process" $log 2>/dev/null && break; kill -0 $q 2>/dev/null || break; sleep 1; done
    kill $q 2>/dev/null; wait $q 2>/dev/null || true
    if grep -q "Run /init as init process" $log; then got=si; else got=no; fi
    if [ $got = $esp ]; then echo "  OK    $n"; else echo "  FALLA $n (arrancó: $got)"; R=1; fi
}
USB="-drive if=none,id=u,format=raw,file=$T/prueba.iso,snapshot=on -device qemu-xhci -device usb-storage,drive=u"
echo "Arranque de la ISO x86_64"
arrancar bios-pendrive si $USB
arrancar bios-cd si -cdrom $T/prueba.iso
cp $OV/OVMF_VARS_4M.fd $T/v64.fd
arrancar uefi64 si -drive if=pflash,format=raw,readonly=on,file=$OV/OVMF_CODE_4M.fd -drive if=pflash,format=raw,file=$T/v64.fd $USB
SB="-machine q35,smm=on -global driver=cfi.pflash01,property=secure,value=on -drive if=pflash,format=raw,readonly=on,file=$OV/OVMF_CODE_4M.ms.fd"
cp $OV/OVMF_VARS_4M.ms.fd $T/vsb.fd
arrancar uefi64-secureboot-sin-registrar no $SB -drive if=pflash,format=raw,file=$T/vsb.fd $USB
if grep -aq "bad shim signature" $T/uefi64-secureboot-sin-registrar.log && grep -aq "Shim UEFI key management" $T/uefi64-secureboot-sin-registrar.log; then
    echo "  OK    sin registrar: frena el kernel, explica y abre MokManager"; else echo "  FALLA sin registrar: no abre MokManager"; R=1; fi
virt-fw-vars --input $OV/OVMF_VARS_4M.ms.fd --output $T/vmok.fd --add-mok $GUID $F/octopus.crt >/dev/null 2>&1
arrancar uefi64-secureboot-con-OCTOPUS.cer si $SB -drive if=pflash,format=raw,file=$T/vmok.fd $USB
grep -q "Secure boot enabled" $T/uefi64-secureboot-con-OCTOPUS.cer.log && echo "  OK    el kernel ve Secure Boot prendido" || { echo "  FALLA el kernel no ve Secure Boot"; R=1; }
cp $OV/OVMF32_VARS_4M.fd $T/v32.fd
arrancar uefi32 si -drive if=pflash,format=raw,readonly=on,file=$OV/OVMF32_CODE_4M.fd -drive if=pflash,format=raw,file=$T/v32.fd $USB
# pendrive con OCTODATA agregada como octo-persist crear (entrada 3, FAT32 después de la ISO): tiene que seguir arrancando
cp $T/prueba.iso $T/pendrive.img; truncate -s 600M $T/pendrive.img
python3 - $T/pendrive.img <<'PY'
import struct, sys
f = open(sys.argv[1], "r+b"); m = bytearray(f.read(512))
fin = max(sum(struct.unpack_from("<II", m, 446 + 16 * i + 8)) for i in range(2))
ini = (fin + 2047) // 2048 * 2048; f.seek(0, 2); n = f.tell() // 512 - ini
m[446 + 32:446 + 48] = struct.pack("<B3sB3sII", 0, b"\xfe\xff\xff", 0x0C, b"\xfe\xff\xff", ini, n)
f.seek(0); f.write(m); f.close(); print(ini, n)
PY
USB2="-drive if=none,id=u,format=raw,file=$T/pendrive.img,snapshot=on -device qemu-xhci -device usb-storage,drive=u"
cp $OV/OVMF_VARS_4M.fd $T/v64b.fd
arrancar uefi64-con-OCTODATA si -drive if=pflash,format=raw,readonly=on,file=$OV/OVMF_CODE_4M.fd -drive if=pflash,format=raw,file=$T/v64b.fd $USB2
arrancar bios-con-OCTODATA si $USB2
exit $R
