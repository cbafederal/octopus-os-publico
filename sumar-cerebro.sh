#!/bin/sh
# Mete el cerebro (un .gguf) adentro de una ISO de OCTOPUS ya armada y firmada, sin tocar nada de lo demás: el arranque, la firma del kernel y octopus.firma quedan iguales.
# Va aparte porque el modelo pesa más que todo OCTOPUS y no entra en el repositorio. Lo corre el flujo "Publicar OCTOPUS" en GitHub (ahí sí hay internet libre) o cualquiera con xorriso.
# Con OCTO_WIKI=1 suma también Wikipedia en español (Kiwix, la edición "top_mini" más nueva, con la huella que publica al lado); OCTO_WIKI=ARCHIVO.zim usa uno ya bajado. Si no entra en los 2 GB, sale sin ella y avisa.
# Uso: sumar-cerebro.sh ISO SALIDA.iso ID [ARCHIVO.gguf]     (ID de infer/cerebros.txt; sin ARCHIVO lo baja). Siempre se compara el SHA-256, salvo con SIN_HUELLA=1 (pruebas).
set -eu
ISO=$1; SAL=$2; ID=$3; C=${CEREBROS:-$(dirname "$0")/../infer/cerebros.txt}; T="$(printf '\t')"
L=$(grep "^$ID$T" "$C") || { echo "no conozco el cerebro $ID"; exit 1; }; [ "$(echo "$L" | wc -l)" = 1 ] || { echo "$ID viene en partes: no entra en la ISO"; exit 1; }
A=$(echo "$L" | cut -f5); H=$(echo "$L" | cut -f6); U=$(echo "$L" | cut -f7); M=${4:-}
if [ -z "$M" ]; then M=$(dirname "$SAL")/$A; curl -fSL --retry 5 -C - -o "$M" "$U"; fi
[ -n "${SIN_HUELLA:-}" ] || [ "$(sha256sum < "$M" | cut -c1-64)" = "$H" ] || { echo "la huella de $M no coincide con la de cerebros.txt"; exit 1; }
W=${OCTO_WIKI:-}; K=${KIWIX:-https://download.kiwix.org/zim/wikipedia/}
if [ "$W" = 1 ]; then
    N=$(curl -fsSL --retry 5 "$K" | grep -oE 'wikipedia_es_top_mini_[0-9]{4}-[0-9]{2}\.zim' | sort -u | tail -1); [ -n "$N" ] || { echo "no encontré Wikipedia en la página de Kiwix"; exit 1; }
    HW=$(curl -fsSL --retry 5 "$K$N.sha256" | cut -c1-64); W=$(dirname "$SAL")/$N; curl -fSL --retry 8 --retry-all-errors -C - -o "$W" "$K$N"
    [ "$(sha256sum < "$W" | cut -c1-64)" = "$HW" ] || { echo "la huella de $N no coincide con la de Kiwix"; exit 1; }
fi
if [ -n "$W" ] && [ $(($(stat -c %s "$ISO") + $(stat -c %s "$M") + $(stat -c %s "$W") + 2000000)) -ge 2147483648 ]; then echo "AVISO: con Wikipedia la ISO pasa los 2 GB que admite GitHub. Sale sin ella: se baja con un botón"; W=""; fi
rm -f "$SAL"; xorriso -indev "$ISO" -outdev "$SAL" -boot_image any replay -joliet on -map "$M" "/modelos/$A" ${W:+-map "$W" "/enciclopedia/$(basename "$W")"} -commit 2>&1 | grep -iE 'error|fail|sorry|written|complet' || true
[ -s "$SAL" ] && xorriso -indev "$SAL" -ls /modelos 2>/dev/null | grep -q "$A" || { echo "la ISO nueva no quedó bien"; exit 1; }
B=$(stat -c %s "$SAL"); [ "$B" -lt 2147483648 ] || { echo "la ISO pasó los 2 GB que admite GitHub por archivo ($B)"; exit 1; }
[ -z "$W" ] || xorriso -indev "$SAL" -ls /enciclopedia 2>/dev/null | grep -q wikipedia || { echo "Wikipedia no quedó en la ISO"; exit 1; }
[ "$B" -lt 4294967296 ] && ls -la "$SAL"
