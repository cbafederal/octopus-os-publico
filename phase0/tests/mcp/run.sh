#!/bin/sh
# Compila octo-mcp y corre las pruebas por stdio y por socket. Requiere root (usa /run/octopus).
set -eu
cd "$(dirname "$0")/../.."
gcc -O2 -Wall -Wno-format-truncation -o /tmp/octo-mcp mcp/octo-mcp.c agent/cJSON.c common/acciones.c
gcc -O2 -Wall -Wno-format-truncation -DOCTO_DESARROLLO -o /tmp/octo-py py/octo-py.c common/acciones.c
[ -x /tmp/octo-python/usr/bin/python3 ] || tools/armar-python.sh /tmp/octo-python
gcc -O2 -w -o /tmp/octo-linux linux/octo-linux.c agent/cJSON.c common/acciones.c
export OCTO_PY_BIN=/tmp/octo-py OCTO_PY_RAIZ=/tmp/octo-python OCTO_LINUX_BIN=/tmp/octo-linux
rm -rf /run/octopus/mcp /run/octopus/biblioteca
OCTO_MCP_SESIONES=2 OCTO_MCP_INACTIVO=3 /tmp/octo-mcp servir >/dev/null 2>&1 & PID=$!
trap 'kill $PID 2>/dev/null' EXIT
sleep 0.5
python3 tests/mcp/prueba_mcp.py /tmp/octo-mcp /run/octopus/mcp.sock
