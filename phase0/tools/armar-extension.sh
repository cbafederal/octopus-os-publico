#!/bin/sh
# Empaqueta la extensión de Claude (extension/) en octopus-VERSION.mcpb, que es un zip. Comprueba que las tres versiones coincidan. Uso: tools/armar-extension.sh CARPETA
set -eu; D=$(realpath "$1"); cd "$(dirname "$0")/../../extension"; V=$(sed -n 's/^ *"version": "\([0-9.]*\)".*/\1/p' manifest.json | head -1)
grep -q "VERSION = \"$V\"" server/index.js && grep -q "define EXTENSION \"$V\"" ../phase0/mcp/octo-mcp.c || { echo "la versión no coincide en manifest.json, server/index.js y octo-mcp.c"; exit 1; }
node --check server/index.js; rm -f "$D/octopus-$V.mcpb"; python3 -c "import shutil,sys,os; shutil.make_archive(sys.argv[1],'zip','.'); os.rename(sys.argv[1]+'.zip',sys.argv[1])" "$D/octopus-$V.mcpb"; ls -la "$D/octopus-$V.mcpb"
