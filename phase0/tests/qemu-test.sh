#!/bin/sh
# Arranca la ISO en QEMU (i386, sin KVM), espera OCTOPUS_READY, escribe comandos y toma capturas.
# Uso: tests/qemu-test.sh <ram_mb> [salida]
set -u
RAM=${1:-512}; OUT=${2:-tests/results/ram${RAM}}
ISO=out/octopus-fase0.iso
mkdir -p "$OUT"; rm -f "$OUT"/*
MON="/tmp/octo-mon-$RAM.sock"; rm -f "$MON"
qemu-system-i386 -cpu pentium3 -m "$RAM" -cdrom "$ISO" -boot d -vga std -display none \
  -serial file:"$OUT/serial.log" -monitor unix:"$MON",server,nowait ${NIC:--nic user,model=e1000} -no-reboot &
QPID=$!
T0=$(date +%s)
i=0; while [ $i -lt 240 ]; do grep -q OCTOPUS_READY "$OUT/serial.log" 2>/dev/null && break; sleep 1; i=$((i+1)); done
echo "host_wallclock_s=$(( $(date +%s) - T0 ))" > "$OUT/result.txt"
grep OCTOPUS_READY "$OUT/serial.log" >> "$OUT/result.txt" || echo "NO_READY" >> "$OUT/result.txt"
mon(){ printf '%s\n' "$1" | socat - UNIX-CONNECT:"$MON" >/dev/null 2>&1; sleep 0.15; }
typestr(){ echo "$1" | sed 's/./&\n/g' | while IFS= read -r c; do
  case "$c" in "") ;; " ") mon "sendkey spc";; *) mon "sendkey $c";; esac; done; mon "sendkey ret"; }
sleep 3; mon "screendump $PWD/$OUT/01-inicio.ppm"
n=2
for c in ${CMDS:-ayuda hardware memoria}; do
  typestr "$(echo "$c" | tr '_' ' ')"; sleep ${WAIT:-3}; mon "screendump $PWD/$OUT/0$n-$c.ppm"; n=$((n+1))
done
mon "quit"; wait $QPID 2>/dev/null
for f in "$OUT"/*.ppm; do python3 -c "from PIL import Image;Image.open('$f').save('${f%.ppm}.png')" && rm "$f"; done
cat "$OUT/result.txt"
