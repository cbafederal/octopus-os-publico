#!/bin/sh
# Uso (root): tests/documentos/probar.sh RAIZ      RAIZ = octopus.sfs desarmado
R=$(realpath "$1"); A=$(dirname "$(realpath "$0")"); mkdir -p "$R/tmp/doc"; cp "$A/probar.py" "$A/../../common/octo_documento.py" "$R/tmp/doc/"
chroot "$R" /usr/bin/env PYTHONHOME=/octopus/python/usr PYTHONUTF8=1 PYTHONDONTWRITEBYTECODE=1 /octopus/python/lib64/ld-linux-x86-64.so.2 --library-path /octopus/python/lib/x86_64-linux-gnu /octopus/python/usr/bin/python3 /tmp/doc/probar.py /tmp/doc/octo_documento.py; r=$?; rm -rf "$R/tmp/doc"; exit $r
