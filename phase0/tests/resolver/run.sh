#!/bin/sh
# 0.18 en la PC de desarrollo (root): agente, recetas, errores, investigar, herramientas y pantalla. Lo de la impresora de verdad, adentro de la ISO: qemu.py
set -e; cd "$(dirname "$0")/../.."; W="-O2 -Wall -Wno-format-truncation"; export OCTO_PY_RAIZ=${OCTO_PY_RAIZ:-/tmp/octo-python}
gcc $W -DOCTO_DESARROLLO -o /tmp/octo-py py/octo-py.c common/acciones.c
gcc $W -o /tmp/octo-agent agent/octo-agent.c agent/cJSON.c common/acciones.c
gcc $W -o /tmp/octo-mcp mcp/octo-mcp.c agent/cJSON.c common/acciones.c
gcc $W -o /tmp/octo-panel panel/octo-panel.c agent/cJSON.c common/acciones.c
gcc -m32 -march=i686 -Os -static -s -Icloud/bearssl/inc -Icloud -o /tmp/octo-web web/octo-web.c cloud/bearssl/libbearssl32.a
cp py/octo_ar.py py/octo_sistema.py "$OCTO_PY_RAIZ/usr/lib/python$(cat "$OCTO_PY_RAIZ/usr/lib/octo-python-version")/"
OCTO_MCP=/tmp/octo-mcp OCTO_AGENT=/tmp/octo-agent OCTO_AGENT_BIN=/tmp/octo-agent OCTO_PY_BIN=/tmp/octo-py OCTO_WEB_BIN=/tmp/octo-web python3 tests/resolver/prueba.py
OCTO_PANEL=/tmp/octo-panel OCTO_AGENT=/tmp/octo-agent python3 tests/resolver/pantalla.py
echo /extra > "$OCTO_PY_RAIZ/usr/lib/python3/dist-packages/octo.pth"; OCTO_AGENT=/tmp/octo-agent OCTO_AGENT_BIN=/tmp/octo-agent OCTO_PY_BIN=/tmp/octo-py python3 tests/resolver/charla.py
