#!/bin/sh
# octo-ssh de mentira para probar el ícono "Conectar con Claude"
F=/tmp/ssh_falso.prendido
case "$1" in
prender) touch $F; echo "prendido" ;;
apagar) rm -f $F; echo "apagado" ;;
estado) [ -e $F ] && { e=prendido; h=SHA256:abc; } || { e=apagado; h="(se crea al prender)"; }
    printf 'estado=%s\npuerto=22\nllaves=1\nip=10.0.0.9\nhuella=%s\nsesiones=0\n' $e "$h" ;;
*) exit 1 ;;
esac
