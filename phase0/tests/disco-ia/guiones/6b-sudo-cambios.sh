# Prueba limpia: ¿los cambios del dueño con sudo sobreviven a la autorreparación? Sin comillas enredadas: el comando va en un archivo.
i=0; until pidof octo-shell-gui >/dev/null || [ $i -gt 200 ]; do sleep 2; i=$((i+2)); done; sleep 8
# 1) primera contraseña + un comando real como root (crear archivo del sistema)
cat > /tmp/paso1.sh <<'E'
echo mio-del-duenio > /etc/octopus/mio.txt
printf '\n# linea del duenio\n' >> /octopus/bin/octo-luz
rm -f /octopus/bin/octo-aspecto
E
printf 'pulpo-123\npulpo-123\n' | su -s /bin/sh persona -c 'export PATH=/usr/local/bin:/usr/local/sbin:/octopus/bin:/usr/sbin:/usr/bin:/sbin:/bin; sudo sh /tmp/paso1.sh' 2>&1 | tail -2 | sed 's/^/R set: /'
echo "R root-cerrado-antes-de-clave: (ya está admin=$(cat /run/octopus/admin))"
echo "R hechos: mio=$(cat /etc/octopus/mio.txt 2>/dev/null) luz=$(tail -1 /octopus/bin/octo-luz) aspecto=$([ -e /octopus/bin/octo-aspecto ] && echo existe || echo borrado)"
echo "R anotados: $(cut -f1 /data/octopus/cambios-dueno.txt 2>/dev/null | tr '\n' ' ')"
# 2) esperar 3 pasadas de la autorreparación (cada 10s)
sleep 35
echo "R DESPUES mio=$(cat /etc/octopus/mio.txt 2>/dev/null) luz=$(tail -1 /octopus/bin/octo-luz) aspecto=$([ -e /octopus/bin/octo-aspecto ] && echo existe || echo borrado)"
# 3) un daño NO hecho por el dueño: tiene que reponerse
printf '\n# daño sin sudo\n' >> /octopus/bin/octo-volumen; sleep 35
echo "R SIN-SUDO-repuesto=$(tail -1 /octopus/bin/octo-volumen | grep -q 'daño' && echo no || echo si)"
