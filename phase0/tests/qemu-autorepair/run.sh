#!/bin/sh
# Prueba la IA autónoma (tentáculo octo-linux, aporte 12) dentro de la ISO Alpine real en QEMU.
# Requiere build-alpine.sh hecho y un repositorio local con nano (lo arma este script con curl la primera vez).
set -u
cd "$(dirname "$0")/../.."
T=/tmp/octo-qemu-autorepair; ISO=out-alpine/octopus-alpine-x86_64.iso; REPO=/tmp/repo-local
rm -rf $T; mkdir -p $T/extra; R=0
ok() { if [ "$2" = 0 ]; then echo "  OK    $1"; else echo "  FALLA $1"; R=1; fi; }
hay() { grep -aq "$1" $T/ar.txt; ok "$2" $?; }
mkdir -p $REPO/main/x86_64                       # la versión vigente: Alpine saca las viejas
( cd $REPO/main/x86_64 && curl -fsS -O https://dl-cdn.alpinelinux.org/alpine/v3.25/main/x86_64/APKINDEX.tar.gz &&
  NV=$(tar xzOf APKINDEX.tar.gz APKINDEX | sed -n '/^P:nano$/{n;s/^V://p;}') && { [ -f nano-$NV.apk ] || curl -fsS -O https://dl-cdn.alpinelinux.org/alpine/v3.25/main/x86_64/nano-$NV.apk; } )
( cd $REPO && exec python3 -m http.server 8090 >/dev/null 2>&1 ) & W=$!
cp tests/qemu-autorepair/prueba.sh $T/extra/prueba.sh
( cd $T/extra && echo prueba.sh | cpio -o -H newc --quiet ) | gzip > $T/extra.cpio.gz
cat out-alpine/base/initrd.xz $T/extra.cpio.gz > $T/initrd-prueba
USB="-drive if=none,id=u,format=raw,file=$ISO,snapshot=on -device qemu-xhci -device usb-storage,drive=u -device usb-kbd"
qemu-system-x86_64 -m 2048 -smp 2 -display none -vga std -serial file:$T/serie.log -no-reboot \
    -kernel out-alpine/base/vmlinuz -initrd $T/initrd-prueba -append "console=ttyS0 loglevel=3" $USB \
    -netdev user,id=n0 -device e1000,netdev=n0 & Q=$!
for i in $(seq 600); do grep -aq AR_FIN $T/serie.log 2>/dev/null && break; sleep 1; done
kill $Q $W 2>/dev/null; wait $Q 2>/dev/null || true
sed -n '/AR_INICIO/,/AR_FIN/p' $T/serie.log | tr -d '\r' > $T/ar.txt
echo "IA autónoma: terminal con broker (octo-linux) en QEMU"
hay AR_FIN "la prueba terminó"
hay "AR_DIAG rc=0" "diagnóstico completo"
hay "Placas (PCI)" "el diagnóstico lista las placas y su driver"
hay AR_DIAG_SIN_CAMBIOS "el diagnóstico no escribe puntos de retorno"
hay AR_WORLD_IGUAL "el diagnóstico no cambia los paquetes"
hay "AR_LSPCI rc=0" "mirar: lspci -nnk"
hay "AR_DMESG rc=0" "mirar: dmesg --level=err,warn"
hay "AR_APKINFO rc=0" "mirar: apk info -e"
n=$(grep -c "AR_PROH rc=3" $T/ar.txt); test "$n" = 15; ok "15 comandos peligrosos, trucos de shell o linux-firmware entero: PROHIBIDO ($n/15)" $?
hay "AR_VER_NO_CAMBIA rc=2" "un cambio pedido como 'mirar' no se ejecuta"
hay AR_NANO_ANTES_NO "nano no estaba"
hay "Punto de retorno: " "apk add: guarda punto de retorno"
hay "AR_ADD rc=0" "apk add aprobado: instala"
hay AR_NANO_INSTALADO "comprobación posterior: nano instalado"
hay "AR_DESHACER rc=0" "deshacer: vuelve atrás"
hay AR_NANO_QUITADO "después de deshacer nano ya no está"
hay "AR_DESHACER_DOBLE rc=1" "no deshace dos veces lo mismo"
hay "AR_MOD rc=0" "modprobe aprobado"
hay AR_DUMMY_CARGADO "comprobación: el módulo quedó cargado"
hay AR_DUMMY_QUITADO "deshacer descarga el módulo"
hay "AR_RF rc=0 soft=1" "rfkill block: bloqueado y comprobado"
hay "AR_RF_DESHECHO soft=0" "deshacer lo desbloquea"
hay "AR_BRILLO rc=1" "sin control de brillo: la comprobación falla y lo dice"
hay "AR_LLENO rc=1" "sin espacio para el punto de retorno: no cambia nada"
hay AR_LLENO_NO_INSTALO "sin espacio: nano no se instaló"
hay "AR_SECRETO_SALIDA=0" "la clave de IA no aparece en la salida"
hay "AR_SECRETO_CAMBIOS=0" "la clave no aparece en los puntos de retorno"
hay AR_MCP_PROHIBIDO "MCP: mismo rechazo para cualquier IA"
hay AR_MCP_VER "MCP: linux_ver funciona"
hay AR_MCP_VER_NO_CAMBIA "MCP: un cambio no entra por linux_ver"
hay "AR_MCP_PENDIENTES=0" "MCP: ningún pedido de permiso por lo prohibido"
hay AR_CAPACIDADES "manifiesto del nodo (octopus.nodo/1, nivel L2)"
hay "linux.snapshot.ok" "registro: punto de retorno"
hay "linux.verificacion.ok" "registro: verificación"
hay "linux.rollback.ok" "registro: vuelta atrás"
exit $R
