# arrancó del pendrive sin preparar: el botón de Brazos lo prepara y después se puede elegir
J=/run/octopus/brazos.json; ver() { grep -oE '"paso": \{[^}]*\}|\{"id": "octodata"[^}]*\}' $J | sed 's/^/R /'; }
i=0; until [ -s $J ] || [ $i -gt 100 ]; do sleep 2; i=$((i+1)); done; sleep 5; ver; octo-agent decir "guardá los brazos en el pendrive" | sed 's/^/R /'
echo '{"accion":"preparar","disco":"octodata"}' > /run/octopus/brazos-p; mv /run/octopus/brazos-p /run/octopus/brazos-pedidos/1; sleep 3; ver; i=0; until grep -q '"id": "octodata"[^}]*"estado": "libre"' $J || [ $i -gt 120 ]; do sleep 2; i=$((i+1)); done; ver; echo "R $(head -1 /run/octopus/persist.txt)"
octo-agent decir "guardá los brazos en el pendrive" | sed 's/^/R /'; octo-agent responder si | sed 's/^/R /'; ls /data/OCTOPUS /data/octopus/brazos-lugar.json | sed 's/^/R /'
