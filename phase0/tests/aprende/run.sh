#!/bin/sh
# Que aprenda solo (root, bubblewrap). OCTO_PY_RAIZ=Python de la jaula, ZIM=octo-zim compilado, OCTO_BASES=carpeta de bases/armar.sh
set -e; cd "$(dirname "$0")/../.."; W="-O2 -Wall -Wno-format-truncation"; T=$(mktemp -d); trap 'rm -rf $T' EXIT; export OCTO_PY_RAIZ=${OCTO_PY_RAIZ:-/tmp/octo-python} OCTO_ZIM=${ZIM:?octo-zim compilado} OCTO_ENCICLOPEDIAS=$T/fija; mkdir -p $T/fija; cp biblioteca/python-es.zim $T/fija/
gcc $W -DOCTO_DESARROLLO -o /tmp/octo-py py/octo-py.c common/acciones.c; gcc $W -o /tmp/octo-agent agent/octo-agent.c agent/cJSON.c common/acciones.c; cp py/octo_ar.py py/octo_sistema.py "$OCTO_PY_RAIZ/usr/lib/python$(cat "$OCTO_PY_RAIZ/usr/lib/octo-python-version")/"
OCTO_AGENT=/tmp/octo-agent OCTO_AGENT_BIN=/tmp/octo-agent OCTO_PY_BIN=/tmp/octo-py python3 tests/aprende/prueba.py $T
