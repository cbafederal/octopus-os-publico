#!/bin/sh
# Adentro de OCTOPUS: daña la FAT de verdad (basura en las dos copias) y mira que se revise UNA vez, que a la segunda quede en solo lectura y que no se pierda nada de lo guardado.
export PATH=/octopus/bin:/usr/sbin:/usr/bin:/sbin:/bin; R=/run/octopus
i=0; while [ ! -S /run/persona/wayland-0 ] && [ $i -lt 400 ]; do sleep 1; i=$((i+1)); done; sleep 30
if [ -d /data/octopus/fijos ] || grep -q 'limpio\|solo_lect' $R/persist.txt; then      # arranques siguientes
    sleep 25; echo "R estado: $(cat $R/persist.txt)"; echo "R fijos: $(ls /data/octopus/fijos 2>/dev/null | wc -l) sanos: $(cd /data/octopus/fijos 2>/dev/null && sha256sum -c ../sumas 2>/dev/null | grep -c ': OK')"
    echo "R escribe: $(touch /data/octopus/z 2>/dev/null && echo si || echo no)"; sed 's/^/R rep: /' $R/reparaciones.txt; echo "R wifi en memoria: $(ls /var/lib/iwd | tr '\n' ' ') montaje: $(grep -c /var/lib/iwd /proc/mounts)"; blkid /dev/sda3 | sed 's/^/R /'; sed 's/^/R log: /' $R/persist.log | grep -a fsck
    echo "R barra: $(octo-guardar ver)"; octo-equipo guardado crear | sed 's/^/R guardar: /'; echo FIN; exit; fi
echo "R crear: $(octo-equipo guardado crear 2>&1 | tail -1)"; echo "R $(cat $R/persist.txt)"; mkdir -p /data/octopus/fijos; for n in $(seq 60); do head -c 30000 /dev/urandom > /data/octopus/fijos/f$n; done; (cd /data/octopus/fijos; sha256sum * > ../sumas)
echo "clave=xyz" > /var/lib/iwd/MiCasa.psk; sync; sleep 25; echo "R wifi guardado: $(ls /data/octopus/wifi)"; rm /var/lib/iwd/MiCasa.psk; sleep 25; echo "R wifi olvidado: [$(ls /data/octopus/wifi)]"; echo "clave=xyz" > /var/lib/iwd/MiCasa.psk; sleep 25; sync
romper() { # entradas basura en las dos FAT, lejos de lo guardado, y un archivo que cae ahí: Linux encuentra el error solo
    mkdir -p /data/octopus/t; for n in 1 2 3; do head -c 200000 /dev/urandom > /data/octopus/t/malo$1$n; done; sync; echo 3 > /proc/sys/vm/drop_caches
    d=/dev/sda3; r=$(od -An -tu2 -j14 -N2 $d | tr -d ' '); fz=$(od -An -tu4 -j36 -N4 $d | tr -d ' ')
    # busca la primera hoja de la FAT con el final de la zona usada y la llena de basura
    for f in 0 1; do base=$(( (r + f*fz) )); s=$base; ult=$base; while [ $s -lt $((base+60)) ]; do dd if=$d bs=512 skip=$s count=1 2>/dev/null | tr -d '\000' | grep -q . && ult=$s; s=$((s+1)); done; dd if=/dev/urandom of=$d bs=512 seek=$ult count=1 conv=notrunc 2>/dev/null; done; sync; echo 3 > /proc/sys/vm/drop_caches
    cat /data/octopus/t/* >/dev/null 2>&1; rm -f /data/octopus/t/* 2>/dev/null; sync; for n in 1 2 3 4 5; do head -c 300000 /dev/zero > /data/octopus/t/n$n 2>/dev/null; rm -f /data/octopus/t/n$n 2>/dev/null; done; sync
}
for v in 1 2; do romper $v; echo "R rotura $v: $(grep ' /data ' /proc/mounts | cut -d' ' -f4 | cut -c1-3) $(dmesg | grep -ac 'FAT-fs')"; dmesg | grep -a 'FAT-fs' | tail -2 | sed 's/^/R /'
    a=$(cut -d. -f1 /proc/uptime); i=0; while [ $i -lt 90 ]; do sleep 2; i=$((i+2)); [ "$(wc -l < $R/reparaciones.txt)" -ge $v ] && break; done; sleep 45
    echo "R a los $(( $(cut -d. -f1 /proc/uptime) - a )) s: $(grep ' /data ' /proc/mounts | cut -d' ' -f4 | cut -c1-3) escribe: $(touch /data/octopus/z 2>/dev/null && echo si || echo no) sanos: $(cd /data/octopus/fijos && sha256sum -c ../sumas 2>/dev/null | grep -c ': OK') $(cat $R/persist.txt)"; sed 's/^/R rep: /' $R/reparaciones.txt; done
sleep 60; echo "R un minuto después, renglones: $(wc -l < $R/reparaciones.txt)"; echo "R servicios: $(for s in octo-archivos octo-brazos iwd octo-infer; do pgrep -f $s >/dev/null && echo $s; done | tr '\n' ' ')"; echo "FOTO barra"; sleep 3; tail -5 $R/revisar.log | sed 's/^/R fsck: /'; echo FIN
