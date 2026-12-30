#!/bin/sh
# Lo que corre adentro de OCTOPUS en tests/archivos/qemu.sh (por la salida serie)
export PATH=/octopus/bin:/usr/sbin:/usr/bin:/sbin:/bin; ok() { if [ "$2" = 0 ]; then echo "OK   $1"; else echo "MAL  $1"; fi; }
P() { su -s /bin/sh persona -c "$1"; }; cuantos() { P "octo-archivos cuantos '$1'"; }; A=/run/octopus/archivos
i=0; while [ ! -S /run/persona/wayland-0 ] && [ $i -lt 300 ]; do sleep 1; i=$((i+1)); done
i=0; while ! grep -q ' /run/octopus/brazos/sd' /proc/mounts && [ $i -lt 120 ]; do sleep 1; i=$((i+1)); done
B=$(ls -d /run/octopus/brazos/sd* | head -1); ID=${B##*/}; mountpoint -q "$B"; ok "los brazos abrieron el pendrive FAT32 ($ID)" $?
echo "     $(octo-equipo guardado crear 2>&1 | tail -1)"; grep -q ' /data vfat' /proc/mounts; ok "OCTODATA en FAT32" $?
mkdir -p /data/Archivos /data/octopus /data/Copias; echo "mi informe" > "/data/Archivos/Informe Ñoquis.txt"; echo suelto > "/data/suelto en la raiz.txt"; echo gsk_x > /data/octopus.txt; echo x > /data/octopus/clave_groq_wifi.txt; sleep 2
ps -o user,args | grep '[o]cto-archivos servicio' | grep -q '^root'; ok "el servicio está en pie" $?
P "octo-archivos lista"; [ "$(cuantos 'informe noquis')" = 1 ] && [ "$(cuantos 'suelto raiz')" = 1 ]; ok "encuentra lo tuyo de OCTODATA" $?
[ "$(P "cat '$A/octodata/Archivos/Informe Ñoquis.txt'")" = "mi informe" ]; ok "y persona lo puede abrir" $?
[ "$(cuantos clave_groq)" = 0 ] && [ "$(cuantos octopus.txt)" = 0 ] && ! ls $A/octodata | grep -qi octopus && ! P "cat /data/octopus/clave_groq_wifi.txt" >/dev/null 2>&1; ok "la carpeta octopus y las claves: ni en la lista ni a mano" $?
! P "echo x > '$A/octodata/Archivos/Informe Ñoquis.txt'" 2>/dev/null; ok "prestado solo para leer" $?
echo otro > "/data/Archivos/Informe Ñoquis.txt" && [ "$(cat "/data/Archivos/Informe Ñoquis.txt")" = otro ]; ok "OCTOPUS sigue pudiendo guardar en OCTODATA" $?
[ "$(cuantos 'glaciar moreno')" = 1 ] && [ "$(cuantos 'interno del brazo')" = 0 ]; ok "pendrive de los brazos: tus archivos sí, la carpeta OCTOPUS no" $?
sed 's/^/     /' $A/discos.txt; W=$(awk '$3=="libre"{print $1; exit}' $A/discos.txt); [ -n "$W" ] && grep -q bitlocker $A/discos.txt && [ "$(cuantos factura)" = 0 ] && ! grep -q ' ntfs' /proc/mounts; ok "ve el disco de Windows y el cifrado, sin abrirlos" $?
P ": > $A/pedidos/sda; : > '$A/pedidos/..x'; : > $A/pedidos/$W"; i=0; while ! mountpoint -q $A/discos/$W && [ $i -lt 40 ]; do sleep 0.5; i=$((i+1)); done; grep " $A/discos/$W " /proc/mounts | grep -q ' ro,'; ok "el botón lo abre solo para leer, aunque Windows no lo cerró bien" $?
t0=$(cut -d' ' -f1 /proc/uptime); P "octo-archivos lista"; t1=$(cut -d' ' -f1 /proc/uptime); echo "     20.000 archivos en NTFS: $(awk "BEGIN{print $t1-$t0}") s (procesador emulado)"
[ "$(cuantos 'factura cordoba')" = 1 ] && [ "$(cuantos factura)" = 1 ]; ok "encuentra la factura, sin lo de Windows, Program Files ni AppData" $?
F="$A/discos/$W/Users/Nico/Documents/Contabilidad/Factura Epson Córdoba.pdf"; [ "$(P "cat '$F'")" = "contenido de windows" ] && ! P "echo x > '$F'" 2>/dev/null && ! echo x 2>/dev/null > "$F" && [ "$(blockdev --getro /dev/$W)" = 1 ]; ok "se puede leer; escribir no puede ni root" $?
t0=$(cut -d' ' -f1 /proc/uptime); for i in 1 2 3 4 5 6 7 8 9 10; do octo-archivos buscar "planilla 77" >/dev/null; done; t1=$(cut -d' ' -f1 /proc/uptime); echo "     cada búsqueda entre 20.000: $(awk "BEGIN{print ($t1-$t0)*100}") ms (procesador emulado)"
r=$(octo-agent decir "buscá la factura de córdoba" 2>&1); echo "     charla: $r"; echo "$r" | grep -q 'Encontré 1' && ! echo "$r" | grep -q Epson; ok "por la charla: lo muestra en el panel y no escribe el nombre" $?
i=0; while ! pgrep octo-lado >/dev/null && [ $i -lt 20 ]; do sleep 1; i=$((i+1)); done; pgrep octo-lado >/dev/null; ok "la charla abrió el panel" $?; sleep 15; echo FOTO; sleep 6
echo "     RAM del servicio: $(awk '/VmRSS/{print $2}' /proc/$(pgrep -f 'octo-archivos servicio' | head -1)/status) KB · lista: $(du -sk /run/persona/archivos | cut -f1) KB"
( while :; do rm -f /run/persona/archivos/brazo-$ID; P "octo-archivos lista"; done ) & X=$!
printf '{"accion":"sacar","disco":"%s"}' "$ID" > /run/octopus/brazos-pedidos/zz.json
i=0; while mountpoint -q "$B" && [ $i -lt 40 ]; do sleep 0.5; i=$((i+1)); done; ! mountpoint -q "$B"; ok "«Sacar» suelta el pendrive mientras se arma la lista" $?; kill $X; [ "$(cuantos glaciar)" = 0 ]; ok "y sus archivos dejan de aparecer" $?
echo FIN; sync; poweroff -f
