# corre adentro de OCTOPUS (tests/disco-ia/correr.py): brazos en un disco con Windows, con un depósito de mentira en 10.0.2.2:8931
W() { sleep ${1:-3}; }; J=/run/octopus/brazos.json; ver() { grep -oE '"paso": \{[^}]*\}|\{"id": "sd[^}]*\}' $J | sed 's/^/R /'; }
udhcpc -i eth0 -q -n >/dev/null 2>&1; i=0; until wget -q -O /tmp/c.txt http://10.0.2.2:8931/cerebros.txt || [ $i -gt 40 ]; do W 3; i=$((i+1)); done
sleep 25; pkill -f 'octo_brazos.py servicio'; W 1; ( export OCTO_KIWIX_RAIZ=http://10.0.2.2:8931/zim/ OCTO_CEREBROS=/tmp/c.txt; exec setsid octo-brazos servicio ) >/tmp/b.log 2>&1 &
( while :; do touch /run/octopus/brazos-mira; sleep 5; done ) &
W 25; echo "R == mira"; ver; echo "R montado sin elegir: $(grep -c ntfs3 /proc/mounts)"
echo "R == hablar"; octo-agent decir "¿dónde guardás los brazos?" | sed 's/^/R /'; octo-agent decir "guardá los brazos en el disco de windows" | sed 's/^/R /'
echo "R tocó antes del sí: $(grep -c ntfs3 /proc/mounts)"; octo-agent responder si | sed 's/^/R /'; W 3
[ -n "$(grep brazos-windows /proc/mounts)" ] || { echo "R no se usa"; ver; cat /tmp/b.log | tail -3; echo "R FIN_NO"; sync; poweroff -f; }
echo "R bajando"; i=0; until ls /run/octopus/brazos/*/OCTOPUS/cerebros/*.parcial 2>/dev/null | head -1 | grep -q .; do sleep .3; i=$((i+1)); [ $i -gt 300 ] && break; done; sleep 2; echo "R ESCRIBIENDO $(ls -l /run/octopus/brazos/*/OCTOPUS/cerebros/ | tail -1 | tr -s ' ' | cut -d' ' -f5)"
i=0; until ls /run/octopus/brazos/*/OCTOPUS/cerebros/c.gguf >/dev/null 2>&1 || [ $i -gt 300 ]; do W 2; i=$((i+1)); done; W 12
echo "R bajó: $(sha256sum /run/octopus/brazos/*/OCTOPUS/cerebros/c.gguf | cut -c1-64)"; echo "R quedó: $(grep brazos /proc/mounts | grep -v squash | cut -d' ' -f1-4 | cut -c1-90 | tr '\n' ';')"; echo "R trabada: $(blockdev --getro /dev/sda1)"
echo "R persona ve el resto: $(su -s /bin/sh persona -c 'ls /run/octopus/brazos-windows /run/octopus/brazos/*' 2>&1 | tr '\n' ' ')"
echo x > /run/octopus/archivos/pedidos/sda1; W 3; echo "R buscador: $(cat /run/octopus/archivos/discos.txt | tr '\t' ' ') $(su -s /bin/sh persona -c 'ls /run/octopus/archivos/discos/sda1; touch /run/octopus/archivos/discos/sda1/x' 2>&1 | tr '\n' ' ')"
ver; tail -3 /tmp/b.log; echo "R FIN_SI"
