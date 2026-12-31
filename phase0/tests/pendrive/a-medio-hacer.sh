#!/bin/sh
# Adentro de OCTOPUS: la partición donde se guarda quedó creada y sin formatear (vacía), o tiene algo ajeno: a lo ajeno no se lo toca sin permiso.
export PATH=/octopus/bin:/usr/sbin:/usr/bin:/sbin:/bin; R=/run/octopus
i=0; while [ ! -S /run/persona/wayland-0 ] && [ $i -lt 400 ]; do sleep 1; i=$((i+1)); done; sleep 15
echo "R al prender: $(cat $R/persist.txt)"; echo "R crear: $(octo-equipo guardado crear 2>&1 | tail -1)"; echo "R duda: $(cat $R/guardar-duda.txt 2>/dev/null)"
if [ -s $R/guardar-duda.txt ]; then echo guardar > $R/sesion/pedido; sleep 6; echo "R intacta: $(dd if=/dev/sda3 bs=16 count=1 2>/dev/null)"; echo "R terminar: $(octo-equipo guardado terminar 2>&1 | tail -1)"; fi
echo "R $(cat $R/persist.txt) escribe: $(touch /data/octopus/z && echo si || echo no)"; blkid /dev/sda3 | sed 's/^/R /'; echo FIN
