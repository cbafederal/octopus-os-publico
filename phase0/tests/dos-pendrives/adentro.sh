#!/bin/sh
# Lo que corre adentro de OCTOPUS en tests/dos-pendrives/qemu.sh (por la salida serie)
export PATH=/octopus/bin:/usr/sbin:/usr/bin:/sbin:/bin
cual() { dd if=/dev/$1 bs=1 skip=440 count=4 2>/dev/null; }        # la firma del MBR que puso la prueba: UNO. o DOS.
M=$(cat /mnt/medio.dev); echo "R cmdline $(cat /proc/cmdline)"; echo "R arranco $(cual ${M##*/}) ${M##*/} $(cat /etc/octopus/version)"
echo "R antes $(cat /run/octopus/persist.txt)"
[ -d /data/octopus ] && mountpoint -q /data || echo "R crear $(octo-persist crear 2>&1 | tail -1)"
echo "R despues $(cat /run/octopus/persist.txt)"; D=$(awk '$2=="/data"{print $1}' /proc/mounts); D=${D##*/}; echo "R guarda $(cual ${D%[0-9]})"
echo "hola $(cual ${M##*/})" > /data/prueba.txt; sync
i=0; while [ ! -s /run/octopus/brazos.json ] && [ $i -lt 240 ]; do sleep 1; i=$((i+1)); done; sleep 8
grep -oE '"(titulo|texto)": "[^"]*"|"aviso": "[^"]+"' /run/octopus/brazos.json | sed 's/^/R /'; echo "R brazos sobre $(grep -o '"id": "octodata"[^}]*"mb": [0-9]*' /run/octopus/brazos.json | grep -o '[0-9]*$') MB"
umount /data 2>/dev/null; sync; echo FIN
