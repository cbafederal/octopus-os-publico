#!/bin/sh
# Compila octo-py, arma el runtime de Python y corre las pruebas de la jaula. Requiere root.
set -eu
cd "$(dirname "$0")/../.."
gcc -O2 -Wall -Wno-format-truncation -DOCTO_DESARROLLO -o /tmp/octo-py py/octo-py.c common/acciones.c
[ -x /tmp/octo-python/usr/bin/python3 ] || tools/armar-python.sh /tmp/octo-python
[ -d /tmp/octo-python/usr/lib/python3/dist-packages/PIL ] || tools/armar-paquetes.sh /tmp/octo-python
OCTO_PY_RAIZ=/tmp/octo-python python3 tests/py/prueba_py.py /tmp/octo-py
