# instalado en el disco: los brazos se ofrecen ahí, se pide hablando, baja de verdad por HTTP y lo recuerda al reiniciar. En la segunda corrida ya tiene que estar elegido
J=/run/octopus/brazos.json; ver() { grep -oE '"paso": \{[^}]*\}|\{"id": "octodata"[^}]*\}' $J | sed 's/^/R /'; }
udhcpc -i eth0 -q -n >/dev/null 2>&1; i=0; until wget -q -O /tmp/c.txt http://10.0.2.2:8931/cerebros.txt || [ $i -gt 40 ]; do sleep 3; i=$((i+1)); done
sleep 25; pkill -f 'octo_brazos.py servicio'; sleep 1; ( export OCTO_KIWIX_RAIZ=http://10.0.2.2:8931/zim/ OCTO_CEREBROS=/tmp/c.txt; exec setsid octo-brazos servicio ) >/tmp/b.log 2>&1 &
sleep 25; ver; [ -s /data/octopus/brazos-lugar.json ] && { echo "R RECORDADO $(cat /data/octopus/brazos-lugar.json) $(sha256sum /data/OCTOPUS/cerebros/c.gguf | cut -c1-64)"; exit 0; }
octo-agent decir "guardá los brazos en el disco" | sed 's/^/R /'; octo-agent responder si | sed 's/^/R /'; i=0; until [ -f /data/OCTOPUS/cerebros/c.gguf ] || [ $i -gt 200 ]; do sleep 2; i=$((i+1)); done
echo "R BAJADO $(sha256sum /data/OCTOPUS/cerebros/c.gguf | cut -c1-64)"; sleep 5; ver
