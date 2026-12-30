#!/bin/sh
# Prueba la ISO sobre Alpine en QEMU: (1) arranque por UEFI desde pendrive hasta la shell; (2) Secure Boot con la llave
# de OCTOPUS; (3) Wi-Fi con un punto de acceso simulado; (4) Firefox mostrando una página servida desde la PC y vuelta
# a la shell con Ctrl+Q (se mira la pantalla). Requiere build-alpine.sh hecho, qemu, ovmf, virt-firmware y Pillow.
set -eu
cd "$(dirname "$0")/../.."
T=/tmp/octo-qemu-alpine; ISO=out-alpine/octopus-alpine-x86_64.iso; OV=/usr/share/OVMF; F=${OCTO_FIRMA:-$HOME/.octopus-firma}
rm -rf $T; mkdir -p $T/extra $T/web; R=0
ok() { if [ "$2" = 0 ]; then echo "  OK    $1"; else echo "  FALLA $1"; R=1; fi; }
esperar() { for i in $(seq ${2:-300}); do grep -aq "$1" $3 2>/dev/null && return 0; sleep 1; done; return 1; }
USB="-drive if=none,id=u,format=raw,file=$ISO,snapshot=on -device qemu-xhci -device usb-storage,drive=u -device usb-kbd"
mon() { python3 - $T/mon "$@" <<'PY'
import socket, sys, time
s = socket.socket(socket.AF_UNIX); s.connect(sys.argv[1]); time.sleep(0.3); s.recv(4096)
M = {" ": "spc", ".": "dot", "/": "slash", ":": "shift-semicolon", "-": "minus", "\n": "ret"}
for a in sys.argv[2:]:
    if a.startswith("!"): s.send((a[1:] + "\n").encode()); time.sleep(0.5); continue
    for ch in a + "\n": s.send(f"sendkey {M.get(ch, ch)}\n".encode()); time.sleep(0.12)
    time.sleep(1.5)
time.sleep(0.5)
PY
}
color() { python3 -c "from PIL import Image; print('%02x%02x%02x' % Image.open('$1').convert('RGB').getpixel(($2, $3)))"; }

echo "Arranque"
cp $OV/OVMF_VARS_4M.fd $T/v.fd
qemu-system-x86_64 -m 2048 -smp 2 -display none -vga std -serial file:$T/uefi.log -monitor unix:$T/mon,server,nowait -no-reboot \
    -drive if=pflash,format=raw,readonly=on,file=$OV/OVMF_CODE_4M.fd -drive if=pflash,format=raw,file=$T/v.fd $USB \
    -netdev user,id=n0 -device e1000,netdev=n0 & Q=$!
esperar OCTOPUS_READY 400 $T/uefi.log; ok "UEFI: llega a la shell ($(grep -ao 'uptime_ms=[0-9]*' $T/uefi.log | head -1))" $?
grep -aq "keyboards=[0-9]" $T/uefi.log; ok "asistente listo (en el escritorio el teclado lo maneja labwc)" $?
echo '<html><body style="margin:0;background:#0b2a3a;color:#fff;font:48px sans-serif"><h1>Hola desde OCTOPUS</h1></body></html>' > $T/web/index.html
( cd $T/web && exec python3 -m http.server 8089 >/dev/null 2>&1 ) & W=$!
echo "Navegador"
sleep 60; mon "!sendkey ctrl-alt-t"; sleep 12; mon "/octopus/bin/octo-web http://10.0.2.2:8089/"      # desde la terminal: el asistente arranca oculto
sleep 140; mon "!screendump $T/firefox.ppm"
[ "$(color $T/firefox.ppm 600 500)" = 0b2a3a ]; ok "Firefox muestra la página" $?
mon "!sendkey ctrl-q"; sleep 15; mon "!screendump $T/vuelta.ppm"
[ "$(color $T/vuelta.ppm 600 500)" != 0b2a3a ]; ok "Ctrl+Q vuelve a OCTOPUS" $?
kill $Q $W 2>/dev/null || true; wait $Q 2>/dev/null || true

echo "Secure Boot"
virt-fw-vars --input $OV/OVMF_VARS_4M.ms.fd --output $T/vmok.fd --add-mok 605dab50-e046-4300-abb6-3dd810dd8b23 $F/octopus.crt >/dev/null 2>&1
qemu-system-x86_64 -m 2048 -smp 2 -display none -serial file:$T/sb.log -no-reboot -machine q35,smm=on \
    -global driver=cfi.pflash01,property=secure,value=on -drive if=pflash,format=raw,readonly=on,file=$OV/OVMF_CODE_4M.ms.fd \
    -drive if=pflash,format=raw,file=$T/vmok.fd $USB & Q=$!
esperar OCTOPUS_READY 400 $T/sb.log; ok "Secure Boot prendido con OCTOPUS.cer: llega a la shell" $?
kill $Q 2>/dev/null || true; wait $Q 2>/dev/null || true

echo "Wi-Fi (punto de acceso simulado)"
mkdir -p $T/extra; cp tests/qemu-alpine/prueba.sh $T/extra/prueba.sh; chmod 755 $T/extra/prueba.sh
( cd $T/extra && echo prueba.sh | cpio -o -H newc --quiet ) | gzip > $T/extra.cpio.gz
cat out-alpine/base/initrd.xz $T/extra.cpio.gz > $T/initrd-prueba
qemu-system-x86_64 -m 2048 -smp 2 -display none -vga std -serial file:$T/wifi.log -no-reboot \
    -kernel out-alpine/base/vmlinuz -initrd $T/initrd-prueba -append "console=ttyS0 loglevel=3" $USB & Q=$!
esperar PRUEBA_WIFI_FIN 500 $T/wifi.log; ok "la prueba de Wi-Fi terminó" $?
kill $Q 2>/dev/null || true; wait $Q 2>/dev/null || true
sed -n '/PRUEBA_WIFI_INICIO/,/PRUEBA_WIFI_FIN/p' $T/wifi.log | tr -d '\r' > $T/wifi.txt
sed -n '/PRUEBA_REDES/,/PRUEBA_CLAVE_MALA/p' $T/wifi.txt | grep -q OctoPrueba; ok "ve la red OctoPrueba" $?
sed -n '/PRUEBA_CLAVE_MALA/,/PRUEBA_CONECTAR/p' $T/wifi.txt | grep -q "rc=1"; ok "con clave mala no conecta" $?
sed -n "/PRUEBA_CONECTAR/,/PING_/p" $T/wifi.txt | grep -q "rc=0"; ok "conectar devuelve OK" $?
sed -n '/PRUEBA_CONECTAR/,/PING_/p' $T/wifi.txt | grep -q "Conectado a OctoPrueba ("; ok "conecta y recibe IP por DHCP" $?
grep -q PING_OK $T/wifi.txt; ok "llega al punto de acceso (ping)" $?
grep -q "wifi conectado" $T/wifi.txt; ok "octo-net informa el Wi-Fi a la shell" $?
grep -q "wifi.conectar	OctoPrueba" $T/wifi.txt; ok "queda en el registro" $?
grep -q "PRUEBA_CLAVE_EN_REGISTRO=0" $T/wifi.txt; ok "la clave NO queda en el registro" $?
exit $R
