#!/bin/sh
# Python en criollo en la PC de desarrollo (requiere root, bubblewrap y el runtime: tools/armar-python.sh y armar-paquetes.sh).
set -e; cd "$(dirname "$0")/../.."
W="-O2 -Wall -Wno-format-truncation"
gcc $W -DOCTO_DESARROLLO -o /tmp/octo-py py/octo-py.c common/acciones.c
gcc $W -o /tmp/octo-agent agent/octo-agent.c agent/cJSON.c common/acciones.c
gcc $W -o /tmp/octo-panel panel/octo-panel.c agent/cJSON.c common/acciones.c
PY="${OCTO_PY_RAIZ:-/tmp/octo-python}"; cp py/octo_ar.py py/octo_sistema.py "$PY/usr/lib/python$(cat "$PY/usr/lib/octo-python-version")/"
PYTHONPATH=py python3 -m unittest -q tests/py/test_octo_ar.py
OCTO_PANEL=/tmp/octo-panel OCTO_AGENT=/tmp/octo-agent OCTO_AGENT_BIN=/tmp/octo-agent OCTO_PY_BIN=/tmp/octo-py OCTO_PY_RAIZ="${OCTO_PY_RAIZ:-/tmp/octo-python}" python3 tests/criollo/prueba.py
OCTO_AGENT=/tmp/octo-agent OCTO_AGENT_BIN=/tmp/octo-agent OCTO_PY_BIN=/tmp/octo-py OCTO_PY_RAIZ="${OCTO_PY_RAIZ:-/tmp/octo-python}" python3 tests/criollo/prueba_partes.py
OCTO_PANEL=/tmp/octo-panel OCTO_AGENT=/tmp/octo-agent OCTO_PY_BIN=/tmp/octo-py OCTO_PY_RAIZ="${OCTO_PY_RAIZ:-/tmp/octo-python}" python3 tests/criollo/prueba_ia_panel.py
OCTO_WWW=$PWD/panel/www OCTO_COPIA=$PWD/common/octo_copia.py OCTO_PANEL=/tmp/octo-panel OCTO_AGENT=/tmp/octo-agent OCTO_AGENT_BIN=/tmp/octo-agent OCTO_PY_BIN=/tmp/octo-py OCTO_PY_RAIZ="${OCTO_PY_RAIZ:-/tmp/octo-python}" python3 tests/criollo/prueba_164.py
gcc $W -o /tmp/octo-persist persist/octo-persist.c
OCTO_PERSIST_BIN=/tmp/octo-persist OCTO_PANEL=/tmp/octo-panel OCTO_AGENT=/tmp/octo-agent OCTO_AGENT_BIN=/tmp/octo-agent OCTO_PY_BIN=/tmp/octo-py OCTO_PY_RAIZ="${OCTO_PY_RAIZ:-/tmp/octo-python}" python3 tests/criollo/prueba_170.py
