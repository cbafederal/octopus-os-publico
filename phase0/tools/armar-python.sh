#!/bin/sh
# Arma el runtime de Python para la jaula de octo-py, sin internet: copia el Python del Ubuntu que compila
# (binario, bibliotecas que necesita y biblioteca estándar recortada) en DESTINO, con la forma de un "/" mínimo.
# Uso: tools/armar-python.sh DESTINO     (por omisión usa /usr/bin/python3.12; cambiar con PY=...)
# Autor: Nicolás Bergese.
set -eu
DEST=${1:?uso: armar-python.sh DESTINO}
PY=${PY:-/usr/bin/python3.12}
[ -x "$PY" ] || { echo "no encuentro $PY (apt install python3.12)"; exit 1; }
VER=$("$PY" -c 'import sys; print(f"{sys.version_info[0]}.{sys.version_info[1]}")')
STD=/usr/lib/python$VER
LIBD=lib/x86_64-linux-gnu
rm -rf "$DEST"; mkdir -p "$DEST/usr/bin" "$DEST/usr/lib" "$DEST/$LIBD" "$DEST/lib64"
cp "$PY" "$DEST/usr/bin/python3"
# biblioteca estándar sin pruebas, IDE, interfaz gráfica ni instaladores
tar -C /usr/lib -cf - \
    --exclude="python$VER/test" --exclude="python$VER/idlelib" --exclude="python$VER/tkinter" \
    --exclude="python$VER/turtledemo" --exclude="python$VER/ensurepip" --exclude="python$VER/lib2to3" \
    --exclude="python$VER/config-*" --exclude="python$VER/sitecustomize.py" --exclude="python$VER/site-packages" --exclude="python$VER/dist-packages" \
    --exclude="*/lib-dynload/_test*" --exclude="*/lib-dynload/xx*" --exclude="*/lib-dynload/_xx*" \
    --exclude="*/lib-dynload/_ctypes_test*" --exclude="*/__pycache__/*.opt-?.pyc" \
    "python$VER" | tar -C "$DEST/usr/lib" -xf -
[ -d "$STD/lib-dynload" ] || { echo "falta $STD/lib-dynload"; exit 1; }
# bibliotecas compartidas que necesitan el binario y los módulos (ldd ya resuelve en cadena)
for f in "$PY" "$DEST/usr/lib/python$VER"/lib-dynload/*.so; do ldd "$f" 2>/dev/null; done |
    awk '/=> \//{print $3} /^[[:space:]]*\/.*ld-linux/{print $1}' | sort -u | while read -r so; do
        case "$so" in */ld-linux*) cp -L "$so" "$DEST/lib64/" ;; *) cp -L "$so" "$DEST/$LIBD/" ;; esac
    done
# bibliotecas base que la norma manylinux da por sentadas (las usan los paquetes binarios: lxml, Pillow, etc.)
for lib in libc.so.6 libm.so.6 libdl.so.2 librt.so.1 libpthread.so.0 libutil.so.1 libgcc_s.so.1 libstdc++.so.6 libz.so.1; do
    so=$(ldconfig -p | awk -v l="$lib" '$1 == l && /x86-64/ {print $NF; exit}')
    [ -n "$so" ] && cp -L "$so" "$DEST/$LIBD/" || echo "aviso: no encontré $lib"
done
# compilar la biblioteca a .pyc para que arranque rápido en la jaula (que es de solo lectura)
"$DEST/lib64/ld-linux-x86-64.so.2" --library-path "$DEST/$LIBD" "$DEST/usr/bin/python3" -I -c \
    "import compileall,sys; compileall.compile_dir(sys.argv[1], quiet=1, workers=1)" "$DEST/usr/lib/python$VER" >/dev/null || true
echo "$VER" > "$DEST/usr/lib/octo-python-version"
du -sh "$DEST" | awk -v v="$VER" '{print "runtime Python " v " listo: " $1}'
