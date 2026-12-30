#!/bin/sh
# Copia local de Alpine para las pruebas sin internet: índices firmados + PAQUETES con todo lo que piden. Uso: repo.sh CARPETA "GRUPO DE PAQUETES"...
set -eu
D=$1; shift; V=${ALPINE_VER:-v3.25}; M=https://dl-cdn.alpinelinux.org/alpine/$V; C=${CACHE:-/tmp/octo-alpine-cache}
mkdir -p "$D/main/x86_64" "$D/community/x86_64"
for r in main community; do curl -fsS -o "$D/$r/x86_64/APKINDEX.tar.gz" "$M/$r/x86_64/APKINDEX.tar.gz"; done
R=$(cd "$(dirname "$0")/../../out-alpine/base/raiz" && pwd); T=$(mktemp -d); A="$C/apk.static --arch x86_64 --keys-dir etc/apk/keys -X $M/main -X $M/community"
mkdir -p "$T/lib/apk/db" "$T/etc/apk"; cp -r "$R/etc/apk/keys" "$R/etc/apk/world" "$R/etc/apk/arch" "$T/etc/apk/"; cp "$R"/lib/apk/db/* "$T/lib/apk/db/"
$A --root "$T" update >/dev/null
for g in "$@"; do $A --root "$T" add --simulate $g; done | sed -n 's/.*Installing \([^ ]*\) .*/\1/p' | sort -u > "$T/lista"      # justo lo que va a pedir la ISO (con los -openrc)
$A --root "$T" fetch -q -o "$D/main/x86_64" $(cat "$T/lista"); rm -rf "$T"
cd "$D/community/x86_64"; for f in ../../main/x86_64/*.apk; do ln -sf "$f" .; done; ls "$D/main/x86_64"/*.apk | wc -l
