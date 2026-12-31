# sudo en la terminal: root arranca cerrado, primera contraseña, uso, contraseña mala, y sigue al reiniciar. En la 0.25.2, «su» entraba sin contraseña
P() { su -s /bin/sh persona -c "export PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin; $1" 2>&1 | tail -${2:-1} | tr '\n' '|'; }
i=0; until pidof octo-shell-gui >/dev/null || [ $i -gt 200 ]; do sleep 2; i=$((i+2)); done; sleep 10
echo "R su sin clave: $(P 'echo | su root -c id')"; echo "R admin: $(cat /run/octopus/admin)"
[ "$(cat /run/octopus/admin)" = si ] && { echo "R YA HABIA $(P 'echo pulpo-123 | sudo id -u')"; sleep 25; echo "R sigue mío: $(cat /etc/octopus/mio.txt) $(tail -1 /octopus/bin/octo-luz) $(tail -1 /etc/octopus/arranque.sh) borrado=$([ -e /octopus/bin/octo-aspecto ] || echo si)"; octo-cuida lista | tail -3 | sed "s/^/R /"; exit 0; }
echo "R distintas: $(P "printf 'pulpo-123\notra\n' | sudo id")"; echo "R primera: $(P "printf 'pulpo-123\npulpo-123\npulpo-123\n' | sudo id" 2)"
echo "R bien: $(P "echo pulpo-123 | sudo sh -c 'id -u; echo \"\$1\"' x 'con  espacios'" 2)"; echo "R mala: $(P 'echo otra | sudo id')"; echo "R pisar: $(P 'echo intruso1 > /run/octopus/sesion/clave-nueva; sleep 4; echo intruso1 | sudo id')"
echo "R guardada: $(ls -l /data/octopus/clave-admin | cut -c1-10) $(cut -c1-3 /data/octopus/clave-admin)"; echo "R herramientas: $(P herramientas 9)"
P 'echo pulpo-123 | sudo sh -c "echo mío > /etc/octopus/mio.txt; echo \"# mío\" >> /octopus/bin/octo-luz; echo \"# mío\" >> /etc/octopus/arranque.sh; rm /octopus/bin/octo-aspecto; sleep 15"' >/dev/null; sleep 25
echo "R cambios míos: $(tail -1 /octopus/bin/octo-luz) $(tail -1 /etc/octopus/arranque.sh) borrado=$([ -e /octopus/bin/octo-aspecto ] || echo si)"; echo "R anotado: $(cut -f1 /data/octopus/cambios-dueno.txt | grep octo | head -5 | tr '\n' ' ')"
echo "# daño" >> /octopus/bin/octo-volumen; sleep 25; echo "R lo dañado sin sudo se repone: $(tail -1 /octopus/bin/octo-volumen | cut -c1-40)"; sync
