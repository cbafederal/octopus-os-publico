#!/bin/sh
# Descarga (con internet, solo al compilar) los paquetes de py/paquetes.txt como wheels binarios para CPython 3.12 x86_64
# y los instala en el runtime de la jaula: RUNTIME/usr/lib/python3/dist-packages (de solo lectura adentro de la jaula).
# Los wheels quedan en WHEELS (por omisión /tmp/octo-wheels) para no volver a bajarlos.
# Uso: tools/armar-paquetes.sh RUNTIME [WHEELS]
# Autor: Nicolás Bergese.
set -eu
RT=${1:?uso: armar-paquetes.sh RUNTIME [WHEELS]}
W=${2:-/tmp/octo-wheels}
cd "$(dirname "$0")/.."
LISTA=py/paquetes.txt
DEST="$RT/usr/lib/python3/dist-packages"
# Hasta manylinux_2_28: desde la 2_34 los wheels suelen compilarse para x86-64-v2 (SSE4) y una PC vieja (Sempron) no los corre.
PLAT="--platform manylinux_2_28_x86_64 --platform manylinux2014_x86_64 --platform manylinux_2_17_x86_64 --python-version 3.12 --implementation cp --abi cp312 --only-binary=:all:"
mkdir -p "$W"
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; cp "$LISTA" "$T/lista"
rm -f "$W"/*.whl; python3 -m pip download -q $PLAT -d "$W" -r "$T/lista"
rm -rf "$DEST"; mkdir -p "$DEST"
python3 -m pip install -q --root-user-action=ignore --no-index --no-deps $PLAT --target "$DEST" --no-compile "$W"/*.whl
rm -rf "$DEST"/bin "$DEST"/*.dist-info/RECORD
find "$DEST" -type d -name tests -prune -exec rm -rf {} + 2>/dev/null || true
# precompilar con el Python de la jaula (adentro es de solo lectura)
"$RT/lib64/ld-linux-x86-64.so.2" --library-path "$RT/lib/x86_64-linux-gnu" "$RT/usr/bin/python3" -I -c \
    "import compileall,sys; compileall.compile_dir(sys.argv[1], quiet=1, workers=1)" "$DEST" >/dev/null || true
ls "$DEST" | grep -c dist-info | awk '{print "paquetes instalados: " $1}'
du -sh "$DEST" | awk '{print "tamaño: " $1}'
# cada biblioteca tiene que cargar en un procesador de 64 bits básico (sin SSE4, como un Sempron). Necesita qemu-user.
Q=$(command -v qemu-x86_64 || true)
[ -n "$Q" ] || { echo "falta qemu-user: no puedo comprobar las bibliotecas en un procesador viejo"; exit 1; }
for m in PIL.Image lxml.etree numpy matplotlib.pyplot cryptography.fernet paramiko impacket.smb ezdxf openpyxl docx pptx pypdf pdfminer.high_level dns.message netaddr dpkt requests bs4; do
    PYTHONHOME="$RT/usr" PYTHONPATH="$DEST" OPENBLAS_CORETYPE=Prescott PYTHONDONTWRITEBYTECODE=1 MPLCONFIGDIR="$T" "$Q" -cpu qemu64 "$RT/lib64/ld-linux-x86-64.so.2" --library-path "$RT/lib/x86_64-linux-gnu" "$RT/usr/bin/python3" -c "import $m" 2>"$T/err" ||
        { echo "$m no anda en un procesador sin SSE4:"; tail -2 "$T/err"; exit 1; }
done
echo "bibliotecas comprobadas en un procesador básico: todas cargan"
