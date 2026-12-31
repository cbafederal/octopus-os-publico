# guarda sin parar; correr.py corta la luz al leer "R VA 25"
mkdir -p /home/persona/corte; [ -f /home/persona/prueba-1.txt ] || echo guardado-1 > /home/persona/prueba-1.txt; sync; n=0
while :; do n=$((n+1)); f=/home/persona/corte/$n.bin; head -c 400000 /dev/urandom > $f; sha256sum $f > $f.sha; echo "la prueba $n quedó guardada" >> /data/octopus/notas.txt; sync; echo "R VA $n"; head -c 9000000 /dev/urandom > /home/persona/corte/suelto-$n; done
