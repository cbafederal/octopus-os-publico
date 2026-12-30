#!/bin/sh
# La biblioteca en la PC de desarrollo (root). Requiere pip install libzim, libzstd-dev y el Python de la jaula en OCTO_PY_RAIZ. ZIM=ruta de un octo-zim ya compilado (si no, lo compila gcc).
set -e; cd "$(dirname "$0")/../.."; W="-O2 -Wall -Wno-format-truncation"; T=$(mktemp -d); trap 'rm -rf $T' EXIT
gcc $W -fsanitize=address,undefined -g -o $T/octo-zim-asan biblioteca/octo-zim.c -lzstd -lm; [ -n "$ZIM" ] || { gcc $W -o $T/octo-zim biblioteca/octo-zim.c -lzstd -lm; ZIM=$T/octo-zim; }
gcc $W -o /tmp/octo-agent agent/octo-agent.c agent/cJSON.c common/acciones.c
python3 tests/biblioteca/muestra.py $T/chica.zim 3000 >/dev/null 2>&1; python3 tests/biblioteca/muestra.py $T/grande.zim 200000 >/dev/null 2>&1
ASAN_OPTIONS=detect_leaks=0 ZIM_ASAN=$T/octo-zim-asan OCTO_AGENT=/tmp/octo-agent OCTO_PY_RAIZ=${OCTO_PY_RAIZ:-/tmp/octo-python} python3 tests/biblioteca/prueba.py $T $ZIM $T/chica.zim $T/grande.zim
