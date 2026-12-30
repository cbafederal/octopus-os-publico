#!/bin/sh
# adentro de OCTOPUS: rompe de verdad, y el anfitrión fotografía la luz (tests/autorreparar/luces.sh). También corre las pruebas de octo-solucion adentro.
export PATH=/octopus/bin:/usr/sbin:/usr/bin:/sbin:/bin
i=0; while [ ! -S /run/persona/wayland-0 ] && [ $i -lt 300 ]; do sleep 1; i=$((i+1)); done; sleep 100
echo "R potencia $(cat /run/octopus/potencia 2>/dev/null) · inotifyd: $(pidof inotifyd | wc -w)"
una() { r=$(wc -l < /run/octopus/reparaciones.txt 2>/dev/null || echo 0); echo "R rompo: $1"; eval "$2"; i=0; while [ "$(wc -l < /run/octopus/reparaciones.txt 2>/dev/null || echo 0)" = "$r" ] && [ $i -lt 400 ]; do usleep 100000; i=$((i+1)); done; echo "RAFAGA $1"; sleep 1; p=$(pidof octo-luces | cut -d' ' -f1); [ -n "$p" ] && echo "R octo-luces: $(awk '/VmRSS/{print $2}' /proc/$p/status) kB"; sleep 14; }
echo completa > /run/octopus/potencia; una ia 'dd if=/dev/urandom of=/octopus/bin/octo-agent bs=4096 seek=20 count=8 conv=notrunc 2>/dev/null'
una wifi 'kill -9 $(pidof octo-net)'
echo liviana > /run/octopus/potencia; una liviana 'dd if=/dev/urandom of=/octopus/bin/octo-agent bs=4096 seek=20 count=8 conv=notrunc 2>/dev/null'
mkdir -p /run/octopus; A=/etc/prueba.conf; echo 'letra=chica' > $A; S=/run/octopus/soluciones/x; mkdir -p $S; printf 'sed -i s/chica/grande/ /etc/prueba.conf\nls /data /run\n' > $S/guion.sh
octo-solucion probar $S | sed 's/^/R sh: /'; echo "R sigue: $(cat $A)"; octo-solucion aplicar $S | sed 's/^/R /'; echo "R quedó: $(cat $A)"; octo-solucion deshacer $S | sed 's/^/R /'; echo "R volvió: $(cat $A)"
rm $S/guion.sh; printf 'import json\np="/etc/prueba.conf"; s=open(p).read(); open(p,"w").write(s.replace("chica","roja")); print("python anda")\n' > $S/guion.py; octo-solucion probar $S | sed 's/^/R py: /'
octo-agent decir "dame la solución: las letras se ven chicas" 2>&1 | head -5 | sed 's/^/R charla: /'; echo FIN
