#!/bin/sh
# Arma octo-banco.zip para Windows: el banco + las fuentes de donde lee el cerebro (copia del momento).
set -e
cd "$(dirname "$0")"; T=$(mktemp -d); D=$T/octo-banco
mkdir -p $D/fuente
cp octo-banco.py octo_win.py ui.html ui.css ui.js tabla.js octo-fotos.js octo-vivo.js logo.svg mascota.svg iniciar.cmd iniciar-admin.cmd servidor-ia.cmd servidor-ia.ps1 README.md $D/
printf '@echo off\r\nchcp 65001 >nul\r\ncd /d "%%~dp0"\r\nwhere py >nul 2>nul && (py -3 octo-banco.py) || (python octo-banco.py)\r\npause\r\n' > $D/consola.cmd
# lo que sabe sin internet: biblioteca (buscador + Python en castellano) y programas base. ZIM_WIN=octo-zim.exe (biblioteca/armar.sh) y OCTO_BASES=carpeta de bases/armar.sh
mkdir -p $D/enciclopedia; cp ../common/octo_saber.py ../common/octo_aprende.py ../aprende/ejercicios.py $D/; cp ../biblioteca/python-es.zim $D/enciclopedia/; cp "${ZIM_WIN:?falta octo-zim.exe: biblioteca/armar.sh}" $D/octo-zim.exe; cp "${OCTO_BASES:?falta: bases/armar.sh}/qjs.exe" "$OCTO_BASES/octo-base.js" $D/
[ -z "${ZIM_ARM:-}" ] || { rm $D/*.exe; cp "$ZIM_ARM" $D/octo-zim; cp "$OCTO_BASES/qjs-arm64" $D/qjs; chmod 755 $D/octo-zim $D/qjs; }      # el escritorio Linux del celular
cp ../agent/octo-agent.c ../common/acciones.c ../py/octo_ar.py ../py/paquetes.txt $D/fuente/
(cd $T && rm -f octo-banco.zip && python3 -c "import shutil; shutil.make_archive('octo-banco','zip','.','octo-banco')")
mv $T/octo-banco.zip "${1:-.}/octo-banco.zip"; echo "listo: ${1:-.}/octo-banco.zip"
