#!/bin/sh
# Arma python-es.zim: la documentación de Python 3.12 en castellano (la traducción oficial; lo que no está traducido queda en inglés), partida en un artículo por función o sección para que se encuentre lo justo.
# Uso: armar-python-docs.sh SALIDA.zim [CARPETA_DE_TRABAJO]     Requiere git, python3 (pip install "sphinx~=8.2" python-docs-theme blurb sphinx-notfound-page sphinxext-opengraph libzim lxml) y gettext. Unos 10 minutos.
# Licencia de la documentación: PSF, permite repartirla con su aviso (va en el artículo «Licencia»).
set -eu; SAL=$(realpath -m "$1"); AQ=$(cd "$(dirname "$0")" && pwd); T=${2:-$(mktemp -d)}; mkdir -p "$T"; cd "$T"
CPY=096a7a6; ES=faeebfb30d28a5bc775a7919965c34cd906408d7                   # lo que se probó; si las ramas avanzaron, avisa y sigue
[ -d cpython312 ] || { git clone -q --depth 1 --branch 3.12 --filter=blob:none --sparse https://github.com/python/cpython cpython312; git -C cpython312 sparse-checkout set Doc Include Misc/NEWS.d; }
[ -d docs-es ] || git clone -q --depth 1 --branch 3.12 https://github.com/python/python-docs-es docs-es
git -C cpython312 log -1 --format=%H | grep -q "^$CPY" && git -C docs-es log -1 --format=%H | grep -q "^$ES" || echo "aviso: no son las mismas versiones que se probaron"
rm -rf loc && mkdir -p loc/es && ln -s "$T/docs-es" loc/es/LC_MESSAGES
cd cpython312/Doc; [ -f build/NEWS ] || { mkdir -p build; echo "" > build/NEWS; }
python3 -m sphinx -q -b html -j auto -D language=es -D locale_dirs="$T/loc" -D gettext_compact=0 -D html_theme=basic -D suppress_warnings='*' . "$T/html" > "$T/sphinx.log" 2>&1 || { tail -5 "$T/sphinx.log"; exit 1; }
python3 "$AQ/partir-python-docs.py" "$T/html" "$SAL"
