#!/bin/sh
# Programas base en la PC (root). OCTO_BASES=carpeta con octo-base.js y qjs (bases/armar.sh); Python de la jaula en OCTO_PY_RAIZ; CHROME si playwright no trae el suyo. Capturas en CAPTURAS.
set -e; cd "$(dirname "$0")/../.."; W="-O2 -Wall -Wno-format-truncation"; T=${CAPTURAS:-$(mktemp -d)}; mkdir -p "$T"; export OCTO_BASES=${OCTO_BASES:?carpeta de bases/armar.sh}
gcc $W -o /tmp/octo-agent agent/octo-agent.c agent/cJSON.c common/acciones.c; gcc $W -o /tmp/octo-panel panel/octo-panel.c agent/cJSON.c common/acciones.c
OCTO_AGENT=/tmp/octo-agent OCTO_PANEL=/tmp/octo-panel OCTO_PY_RAIZ=${OCTO_PY_RAIZ:-/tmp/octo-python} python3 tests/bases/prueba.py "$T"
