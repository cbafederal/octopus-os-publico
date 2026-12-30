#!/bin/sh
# Prueba la puerta SSH DENTRO de la imagen x86_64 (kernel, octo-net, octo-mcp, octo-ssh y dropbear reales) en QEMU,
# con red de usuario y el puerto 22 del invitado reenviado a 127.0.0.1:2222. La PC hace de "Claude Desktop".
# Requiere haber corrido build-x86_64.sh (usa out64/initrd.xz), qemu-system-x86_64 y openssh-client.
set -eu
cd "$(dirname "$0")/../.."
KERNEL=${KERNEL:-kernel/bzImage-x86_64}; T=/tmp/octo-qemu-ssh; P=${SSH_PUERTO:-2222}
rm -rf $T; mkdir -p $T/raiz/prueba
gcc -m64 -O2 -static -s -o $T/raiz/init tests/qemu-ssh/prueba-init.c
ssh-keygen -q -t ed25519 -N '' -C 'claude-desktop' -f $T/llave
ssh-keygen -q -t ed25519 -N '' -C 'intruso' -f $T/otra
cp $T/llave.pub $T/raiz/prueba/
( cd $T/raiz && find . | LC_ALL=C sort | cpio -o -H newc --quiet ) | xz -9 --check=crc32 > $T/prueba.cpio.xz
cat out64/initrd.xz $T/prueba.cpio.xz > $T/initrd-prueba.xz     # el segundo archivo pisa /init
ACEL=""; [ -w /dev/kvm ] && ACEL="-enable-kvm -cpu host"
qemu-system-x86_64 $ACEL -m 1024 -smp 2 -kernel "$KERNEL" -initrd $T/initrd-prueba.xz \
    -append "console=ttyS0,115200 loglevel=4" -display none -serial file:$T/serie.log -no-reboot \
    -netdev user,id=n0,hostfwd=tcp:127.0.0.1:$P-:22 -device e1000,netdev=n0 & Q=$!
trap 'kill $Q 2>/dev/null' EXIT
for i in $(seq 600); do grep -q PRUEBA_SSH_LISTO $T/serie.log 2>/dev/null && break; sleep 1; done
grep -E "^(PRUEBA_|estado=|ip=)" $T/serie.log
R=0; SOLO_CLIENTE=1 SSH_PUERTO=$P python3 tests/ssh/prueba_ssh.py $T || R=1
sleep 1
echo "Dentro de OCTOPUS (consola serie)"
ok() { if grep -q "$2" $T/serie.log; then echo "  OK    $1"; else echo "  FALLA $1"; R=1; fi; }
ok "llave cargada con octo-ssh llave" "PRUEBA_LLAVE rc=0"
ok "SSH prendido" "PRUEBA_PRENDER rc=0"
ok "registro: prender con huella" "ssh.prender.*puerto 22, 1 llave(s), huella SHA256:"
ok "registro: entrada por SSH con IP" "mcp.ssh_entra.*ssh 10.0.2.2"
ok "pedido de permiso en pantalla con nombre e IP" "PEDIDO cliente=prueba-ssh (ssh 10.0.2.2)|accion=buscar_web"
ok "registro: denegado" "mcp.denegado.prueba-ssh (ssh 10.0.2.2): buscar_web"
exit $R
