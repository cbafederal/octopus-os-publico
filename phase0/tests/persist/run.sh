#!/bin/sh
# uso: run.sh <etapa> <comandos separados por espacio, _ = espacio>
ST=$1; shift; MON=/tmp/octo-p.sock; rm -f $MON
EXTRA=""; [ "$KEYS" = 1 ] && EXTRA="-drive if=none,id=k,format=raw,file=keys.img -device usb-storage,bus=ehci.0,drive=k"
qemu-system-i386 -cpu pentium3 -m 512 -vga std -display none -serial file:serial-$ST.log -monitor unix:$MON,server,nowait -no-reboot \
  -device usb-ehci,id=ehci -drive if=none,id=s,format=raw,file=stick.img -device usb-storage,bus=ehci.0,drive=s,bootindex=1 $EXTRA \
  -nic user,model=e1000 &
Q=$!
i=0; while [ $i -lt 120 ]; do grep -q OCTOPUS_READY serial-$ST.log 2>/dev/null && break; sleep 1; i=$((i+1)); done
grep OCTOPUS_READY serial-$ST.log || echo NO_READY
mon(){ printf '%s\n' "$1" | socat - UNIX-CONNECT:$MON >/dev/null 2>&1; sleep 0.12; }
ty(){ printf '%s' "$1" | sed 's/./&\n/g' | while IFS= read -r c; do case "$c" in "") ;; "_"|" ") mon "sendkey spc";; ".") mon "sendkey dot";; "/") mon "sendkey slash";; ":") mon "sendkey shift-semicolon";; "-") mon "sendkey minus";; "?") mon "sendkey shift-slash";; *) mon "sendkey $c";; esac; done; mon "sendkey ret"; }
sleep 2; mon "screendump $PWD/$ST-0.ppm"; n=1
for c in "$@"; do ty "$c"; sleep ${W:-4}; mon "screendump $PWD/$ST-$n.ppm"; n=$((n+1)); done
mon quit; wait $Q 2>/dev/null
for f in $ST-*.ppm; do python3 -c "from PIL import Image;Image.open('$f').save('${f%.ppm}.png')"; rm $f; done
