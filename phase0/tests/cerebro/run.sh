#!/bin/sh
# 0.19 en la PC de desarrollo (root): elegir y bajar cerebros, menú corto, reflejos, cortes, y OCTO en un Chrome de verdad. Adentro de la ISO: qemu.py
set -e; cd "$(dirname "$0")/../.."; W="-O2 -Wall -Wno-format-truncation"
gcc $W -o /tmp/octo-infer infer/octo-infer.c; gcc $W -o /tmp/octo-agent agent/octo-agent.c agent/cJSON.c common/acciones.c; gcc $W -o /tmp/octo-panel panel/octo-panel.c agent/cJSON.c common/acciones.c
OCTO_AGENT=/tmp/octo-agent OCTO_INFER=/tmp/octo-infer OCTO_SABER=$PWD/common/octo_saber.py PYTHONPATH= python3 tests/cerebro/prueba.py; OCTO_AGENT=/tmp/octo-agent OCTO_PANEL=/tmp/octo-panel python3 tests/cerebro/pulpo.py
