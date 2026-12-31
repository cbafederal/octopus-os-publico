# charla con la IA de adentro, sin internet, y deja cosas guardadas
echo "R version $(cat /etc/octopus/version) $(cat /run/octopus/persist.txt | head -1) instalado=$([ -e /run/octopus/instalado ] && echo si)"
echo "R usb: $(ls /sys/block | tr '\n' ' ')"
i=0; while ! grep -q '^estado=lista' /run/octopus/ia-local.txt 2>/dev/null && [ $i -lt 5400 ]; do sleep 10; i=$((i+10)); [ $((i % 120)) = 0 ] && echo "R $i s: $(tr '\n' ' ' < /run/octopus/ia-local.txt 2>/dev/null | cut -c1-200)"; done
echo "R ia: $(tr '\n' ' ' < /run/octopus/ia-local.txt)"
for q in "anotá que el service de una PC vieja es el lunes" "${PREGUNTA:-escribime una frase corta para saludar a un cliente}"; do a=$(date +%s); echo "R >> $q"; octo-agent decir "$q" 2>&1 | tail -12 | sed 's/^/R << /'; echo "R tardó $(( $(date +%s) - a )) s"; done
echo guardado-1 > /home/persona/prueba-1.txt; sync; echo "R datos: $(ls /data/octopus | tr '\n' ' ')"
