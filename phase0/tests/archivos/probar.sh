#!/bin/bash
# octo-archivos con archivos de verdad, sin escritorio: armado, búsqueda, exclusiones, lista a medio armar, «Sacar» y tiempos. Uso (root): tests/archivos/probar.sh [CARPETA]
# OCTODATA y los pendrives se simulan con ext4 en imágenes; con FAT32 y NTFS de verdad se prueba en tests/archivos/qemu.sh
cd "$(dirname "$0")/../.." || exit 1; T=${1:-/tmp/octo-archivos-prueba}; mal=0; ok() { if [ "$2" = 0 ]; then echo "OK   $1"; else echo "MAL  $1"; mal=$((mal+1)); fi; }
id persona >/dev/null 2>&1 || useradd -m persona; for m in $(awk -v t="$T/" 'index($2,t)==1{print $2}' /proc/mounts | sort -r); do umount -l "$(printf '%b' "${m//\\040/ }")"; done; rm -rf "$T"; mkdir -p "$T"/{run/brazos/sdz1,casa,data,lista}; B=$T/octo-archivos
gcc -m64 -O2 -static -s -Wall -Wextra -Wno-format-truncation -o "$B" archivos/octo-archivos.c || exit 1
export OCTO_RUN=$T/run OCTO_CASA=$T/casa OCTO_DATA=$T/data OCTO_LISTA=$T/lista; chmod 755 "$T"; P() { setpriv --reuid persona --regid persona --clear-groups "$@"; }
b() { P "$B" buscar "$1" | tr '\0' '\n'; }; tiene() { b "$1" | grep -qF -- "$2"; }
for i in data pen; do truncate -s 64M "$T/$i.img"; mkfs.ext4 -q "$T/$i.img"; done; mount -o loop "$T/data.img" "$T/data"; chmod 700 "$T/data"; mount -o loop "$T/pen.img" "$T/run/brazos/sdz1"; ln -s /data "$T/run/brazos/octodata"
mkdir -p "$T/data/octopus/wifi" "$T/data/Archivos/Clientes" "$T/data/modelos" "$T/run/brazos/sdz1/OCTOPUS/cerebros" "$T/run/brazos/sdz1/Fotos" "$T/casa/Presupuestos/Marzo" "$T/casa/.oculta"
echo gsk_x > "$T/data/octopus/clave_secreta.txt"; echo gsk_x > "$T/data/octopus.txt"; echo hola > "$T/data/Archivos/Clientes/Ñandú contraseñas.txt"; echo suelto > "$T/data/suelto raiz.txt"; touch "$T/data/modelos/secreta.gguf" "$T/run/brazos/sdz1/OCTOPUS/cerebros/secreta.gguf" "$T/run/brazos/sdz1/Fotos/Cumpleaños Ángela.jpg"
touch "$T/casa/Presupuestos/Marzo/Lista de PRECIOS.xlsx" "$T/casa/presupuesto_marzo_2026.pdf" "$T/casa/.oculta/secreta.txt" "$T/casa/"$'con\nenter raro.txt' "$T/casa/a%s\"\$(id).txt"; touch -d 2020-01-01 "$T/casa/presupuesto marzo viejo.pdf"; ln -s /etc "$T/casa/enlace"; chown -R persona "$T/casa" "$T/lista"
"$B" servicio 2>"$T/servicio.log" & S=$!; sleep 1
"$B" lista 2>/dev/null; [ $? != 0 ]; ok "como root no arma la lista" $?
P "$B" lista; ok "como persona la arma" $?
tiene "presu marz" "presupuesto_marzo_2026.pdf"; ok "encuentra con pedazos de palabras" $?
[ "$(b 'marzo presupuesto' | sed -n 5p)" = presupuesto_marzo_2026.pdf ]; ok "en cualquier orden, y primero el más nuevo" $?
tiene "PRESUPUESTOS precios" "Lista de PRECIOS.xlsx"; ok "junta la carpeta con el nombre" $?
tiene "angela cumpleanos" "Cumpleaños Ángela.jpg" && tiene "nandu" "Ñandú"; ok "sin acentos ni eñes, en el pendrive y en OCTODATA" $?
tiene "suelto raiz" "suelto raiz.txt"; ok "archivo suelto de OCTODATA" $?
tiene 'enter raro' 'enter raro' && tiene 'a%s"$(id' 'a%s"$(id).txt'; ok "nombres raros" $?
[ "$(b secreta | sed -n 2p)" = 0 ] && [ "$(P "$B" cuantos octopus.txt)" = 0 ] && [ "$(P "$B" cuantos passwd)" = 0 ]; ok "no aparecen octopus, claves, cerebros, ocultos ni enlaces" $?
! grep -aqE 'clave_secreta|OCTOPUS/cerebros|gsk_' "$T"/lista/*; ok "tampoco están en la lista guardada" $?
F="$T/run/archivos/octodata/Archivos/Clientes/Ñandú contraseñas.txt"; [ "$(P cat "$F")" = hola ]; ok "persona puede leer lo suyo de OCTODATA" $?
! P sh -c "echo x > '$F'" 2>/dev/null && ! P cat "$T/data/octopus/clave_secreta.txt" 2>/dev/null >&2 && ! P ls "$T/run/archivos/octodata/octopus" 2>/dev/null; ok "no puede escribir ahí ni llegar a las claves" $?
echo x > "$T/data/nuevo de hoy.txt"; rm "$T/data/suelto raiz.txt"; sleep 0.6; P "$B" lista; tiene "nuevo hoy" "nuevo de hoy.txt" && ! tiene "suelto raiz" "suelto raiz.txt"; ok "lo que se agrega o se borra en OCTODATA se refleja" $?
# lista a medio armar
mkdir -p "$T/casa/muchos"; python3 -I - "$T/casa/muchos" <<'E'
import os, sys
for d in range(500):
    p = f"{sys.argv[1]}/Carpeta {d:03d} proyectos"; os.mkdir(p)
    for i in range(200): open(f"{p}/documento_cliente_{d:03d}_{i:03d} versión final.docx", "w").close()
E
sleep 1; P "$B" lista & W=$!; visto=1; for i in $(seq 60); do rm -f "$T/lista/casa"; r=$(P "$B" buscar documento | tr '\0' ' ' | cut -d' ' -f1,2); case "$r" in "armando 0"|listo*) ;; armando*) visto=0; echo "     a mitad de camino: $r"; break ;; esac; sleep 0.01; done; wait $W; [ $visto = 0 ]; ok "muestra lo que va encontrando y dice que falta" $?
rm -f "$T"/lista/casa; /usr/bin/time -f "     armar 100.000: %e s, %M KB de RAM" setpriv --reuid persona --regid persona --clear-groups "$B" lista; ls -l "$T/lista/casa" | awk '{printf "     la lista ocupa %.1f MB\n", $5/1048576}'
for q in "documento" "cliente 499 199" "nohaynada"; do /usr/bin/time -f "     buscar «$q»: %e s, %M KB" setpriv --reuid persona --regid persona --clear-groups "$B" buscar "$q" >/dev/null; done
[ "$(P "$B" cuantos 'cliente 499 199')" = 1 ]; ok "encuentra uno entre 100.000" $?
# «Sacar» mientras recorre
python3 -I - "$T/run/brazos/sdz1" <<'E'
import os, sys
for d in range(120):
    p = f"{sys.argv[1]}/d{d}"; os.mkdir(p)
    for i in range(100): open(f"{p}/f{i}", "w").close()
E
malos=0; for v in $(seq 20); do rm -f "$T/lista/brazo-sdz1"; P "$B" lista & W=$!; sleep 0.0$((v % 10)); mkdir -p "$T/run/brazos-no"; : > "$T/run/brazos-no/sdz1"; r=1; for i in 1 2 3; do umount "$T/run/brazos/sdz1" 2>/dev/null && { r=0; break; }; sleep 0.5; done; [ $r = 0 ] || malos=$((malos+1)); wait $W
    [ $r = 0 ] && { [ "$(P "$B" cuantos f9)" = 0 ] || malos=$((malos+1)); mount -o loop "$T/pen.img" "$T/run/brazos/sdz1"; }; rm -f "$T/run/brazos-no/sdz1"; done; [ $malos = 0 ]; ok "«Sacar» anda 20 de 20 veces mientras arma la lista" $?
P "$B" lista; ls -l /proc/$S/fd 2>/dev/null | grep -q brazos; [ $? = 1 ]; ok "el servicio no deja nada abierto en el pendrive" $?
umount "$T/run/brazos/sdz1"; [ "$(P "$B" cuantos angela)" = 0 ]; ok "sacado el pendrive, no muestra sus archivos" $?
kill $S; for m in $(awk -v t="$T/" 'index($2,t)==1{print $2}' /proc/mounts | sort -r); do umount -l "$(printf '%b' "${m//\\040/ }")"; done; [ $mal = 0 ] && echo "TODO OK" || { echo "$mal MAL"; cat "$T/servicio.log"; exit 1; }
