#!/bin/sh
# Corre DENTRO de OCTOPUS en QEMU (lo inyecta tests/qemu-alpine/run.sh). Arma un punto de acceso Wi-Fi simulado
# (mac80211_hwsim; el punto de acceso es iwd en modo AP sobre la segunda placa, con su propio DHCP) y prueba
# octo-wifi en la primera: ver redes, clave mala, conectar, ping, registro, olvidar.
export PATH=/octopus/bin:/usr/sbin:/usr/bin:/sbin:/bin
sleep 3
echo "PRUEBA_WIFI_INICIO"
modprobe mac80211_hwsim radios=2 || echo "modprobe falló"
sleep 3
echo "placas: $(ls /sys/class/net | tr '\n' ' ')"
set -- $(for d in /sys/class/net/*; do [ -d "$d/wireless" ] && echo "${d##*/}"; done)
CLI=$1; AP=$2
echo "cliente=$CLI ap=$AP"
iwctl device "$AP" set-property Mode ap
iwctl ap "$AP" start OctoPrueba clave12345
sleep 3
echo "PRUEBA_REDES"; octo-wifi redes
echo "PRUEBA_CLAVE_MALA"; octo-wifi conectar OctoPrueba otraclave999; echo "rc=$?"
echo "PRUEBA_CONECTAR"; octo-wifi conectar OctoPrueba clave12345; echo "rc=$?"
GW=$(ip -4 addr show "$AP" | awk '/inet /{split($2,a,"/"); print a[1]; exit}')
ping -c 2 -W 2 "$GW" >/dev/null 2>&1 && echo "PING_OK $GW" || echo "PING_MAL $GW"
sleep 6; echo "PRUEBA_RED_TXT"; cat /run/octopus/red.txt
echo "PRUEBA_REGISTRO"; grep -E "wifi\." /run/octopus/registro.log
echo "PRUEBA_CLAVE_EN_REGISTRO=$(grep -c clave12345 /run/octopus/registro.log)"
echo "PRUEBA_OLVIDAR"; octo-wifi olvidar OctoPrueba
echo "PRUEBA_WIFI_FIN"
