#!/bin/sh
# Uso: run.sh MOTOR MODELO.gguf OCTO-ZIM (con MOTOR «-», solo bajadas y biblioteca)   MOTOR: un llama-server de esta PC, o el del APK con qemu-aarch64 (un guion que lo llame). Sin internet.
set -eu; M=$1; [ "$M" = - ] || M=$(realpath "$M"); G=$(realpath "$2"); Z=$(realpath "$3"); cd "$(dirname "$0")"; T=$(mktemp -d); trap 'kill $S 2>/dev/null; rm -rf "$T"' EXIT
python3 ../biblioteca/muestra.py "$T/m.zim" 200 >/dev/null 2>&1; head -c 30000000 /dev/urandom > "$T/x"; python3 sitio.py "$T/x" > "$T/puerto" & S=$!; sleep 1
javac -nowarn -d "$T" ../../celular/app/src/ar/octopus/celular/Cerebro.java PruebaCerebro.java 2>&1 | grep -v 'Picked up' || true
JAVA_TOOL_OPTIONS= java -cp "$T" ar.octopus.celular.PruebaCerebro ../../infer/cerebros.txt "$M" "$G" "http://127.0.0.1:$(cat "$T/puerto")" "$(sha256sum "$T/x" | cut -c1-64)" "$T/x" "$Z" "$T/m.zim"
