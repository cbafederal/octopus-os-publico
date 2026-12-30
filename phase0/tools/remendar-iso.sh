#!/bin/sh
# Versión nueva sin rearmar todo: toma una ISO de OCTOPUS ya publicada, cambia SOLO la capa propia (binarios, guiones, escritorio, plantillas) y la vuelve a firmar.
# Los paquetes de Alpine, el kernel y el arranque quedan iguales a los de esa ISO, ya probados. Si cambia alpine/paquetes.txt, el kernel, init-initramfs o el instalador con dibujos, va build-alpine.sh entero.
# Si cambió init-initramfs, se agrega el nuevo al final del initrd (el kernel usa el último). SIN_ALPINE=1: los tres programas que se compilan en Alpine (octo-shell-gui, octo-lado, octo-dentro) salen de la ISO anterior; solo vale si no cambiaron.
# Uso (root): tools/remendar-iso.sh ISO_ANTERIOR_SIN_CEREBRO CARPETA_TRABAJO SALIDA.iso      Requiere CACHE con el Alpine de compilar (lo crea tools/armar-alpine.sh) y ~/.octopus-firma
set -eu
VIEJA=$(realpath "$1"); mkdir -p "$2"; W=$(realpath "$2"); SAL=$(realpath -m "$3"); cd "$(dirname "$0")/.."; V=$(sed -n 's/^VERSION=//p' build-alpine.sh); BR=${CACHE:-/tmp/octo-alpine-cache}/compilar; R=$W/raiz; I=$W/iso; O=$W/bin
[ -n "${SIN_ALPINE:-}" ] || [ -x "$BR/usr/bin/gcc" ] || { echo "falta el Alpine de compilar en $BR"; exit 1; }
rm -rf "$R" "$I" "$O"; mkdir -p "$I" "$O"; xorriso -osirrox on -indev "$VIEJA" -extract / "$I" 2>/dev/null; chmod -R u+w "$I"; unsquashfs -q -n -d "$R" "$I/octopus.sfs" >/dev/null
for f in alpine/paquetes.txt instalador ${SIN_ALPINE:+shell/octo-shell.c tools/gen_font.py alpine/escritorio/lateral/octo-lado.c biblioteca/octo-dentro.cpp}; do git diff --quiet "${DESDE:?DESDE=commit de la versión anterior}" HEAD -- "$f" || { echo "cambió $f: hace falta build-alpine.sh entero"; exit 1; }; done
C="-m64 -O2 -static -s -Wno-format-truncation"; python3 tools/gen_font.py shell/font.h
gcc $C -o $O/octo-init init/octo-init.c; gcc $C -o $O/octo-hal hal/octo-hal.c; gcc $C -o $O/octo-shell shell/octo-shell.c -lm; gcc $C -o $O/octo-net net/octo-net.c; gcc $C -o $O/octo-persist persist/octo-persist.c; gcc $C -o $O/octo-scan scan/octo-scan.c; gcc $C -o $O/octo-archivos archivos/octo-archivos.c; gcc $C -o $O/octo-infer infer/octo-infer.c
gcc $C -o $O/octo-agent agent/octo-agent.c agent/cJSON.c common/acciones.c; gcc $C -o $O/octo-mcp mcp/octo-mcp.c agent/cJSON.c common/acciones.c; gcc $C -o $O/octo-py py/octo-py.c common/acciones.c; gcc $C -o $O/octo-ssh ssh/octo-ssh.c common/acciones.c
gcc $C -o $O/octo-panel panel/octo-panel.c agent/cJSON.c common/acciones.c; gcc $C -o $O/octo-linux linux/octo-linux.c common/acciones.c; gcc $C -o $O/octo-cuida cuida/octo-cuida.c agent/cJSON.c -lm; gcc $C -o $O/octo-solucion solucion/octo-solucion.c
C="-m32 -march=i686 -Os -static -s -Wno-format-truncation -Icloud/bearssl/inc -Icloud"; gcc $C -o $O/octo-cloud cloud/octo-cloud.c cloud/bearssl/libbearssl32.a; gcc $C -o $O/octo-web web/octo-web.c cloud/bearssl/libbearssl32.a
if [ -z "${SIN_ALPINE:-}" ]; then rm -rf "$BR/src"; mkdir -p "$BR/src"; cp shell/octo-shell.c shell/font.h alpine/escritorio/lateral/octo-lado.c alpine/escritorio/luces/octo-luces.c biblioteca/octo-dentro.cpp "$BR/src/"
chroot "$BR" sh -c 'cd /src; gcc -O2 -s -DOCTO_SDL -Wno-format-truncation -o octo-shell-gui octo-shell.c -lSDL2 -lm && g++ -O2 -s -o octo-dentro octo-dentro.cpp -lxapian && gcc -O2 -s -Wall -Wno-format-truncation $(pkg-config --cflags gtk+-3.0 gtk-layer-shell-0) -o octo-lado octo-lado.c $(pkg-config --libs gtk+-3.0 gtk-layer-shell-0) -lm && gcc -O2 -s -Wall $(pkg-config --cflags gtk+-3.0 gtk-layer-shell-0) -o octo-luces octo-luces.c $(pkg-config --libs gtk+-3.0 gtk-layer-shell-0) -lm'
cp "$BR/src/octo-luces" "$BR/src/octo-shell-gui" "$BR/src/octo-lado" "$BR/src/octo-dentro" "$O/"; fi; SOLO_JS=1 sh bases/armar.sh "$O"
[ -n "${SIN_ALPINE:-}" ] || cp -a "$BR"/usr/lib/libxapian.so.[0-9]* "$R/usr/lib/"      # octo-dentro: el índice de palabras que traen las bases de Kiwix. En el Alpine de compilar: apk add xapian-core-dev
B=$R/octopus/bin; E=alpine/escritorio; web=; [ -f "$B/octo-web" ] && file -b "$B/octo-web" | grep -q script && rm -f "$O/octo-web"      # octo-web de la ISO es el del navegador (guion), no el de texto
install -m755 "$O"/* "$B/"; chmod 644 "$B/octo-base.js"
cp common/octo_copia.py common/octo_biblio.py common/octo_saber.py common/octo_aprende.py common/octo_brazos.py aprende/ejercicios.py "$B/"
install -m755 alpine/octo-wifi alpine/octo-navegador alpine/octo-instalar alpine/octo-instalar-gui alpine/octo-actualizar alpine/octo-equipo alpine/octo-cerebro alpine/octo-brazos $E/octo-* $E/navegador/octo-web "$B/"
cp infer/cerebros.txt alpine/recetas.json "$R/usr/share/octopus/"; D=$R/etc/octopus/escritorio
cp $E/labwc/rc.xml $E/labwc/autostart $E/labwc/menu.xml "$D/config/labwc/"; cp $E/waybar/config $E/waybar/style.css $E/waybar/iconos.css "$D/config/waybar/"; cp $E/iconos.json "$D/"; cp $E/fuzzel/fuzzel.ini "$D/config/fuzzel/"; cp $E/labwc/themerc "$R/usr/share/themes/Octopus/labwc/themerc"
P=$R/usr/share/octopus/panel; for f in "$P"/*; do n=${f##*/}; [ -f "panel/www/$n" ] && cp "panel/www/$n" "$f"; [ -f "banco/$n" ] && [ ! -f "panel/www/$n" ] && cp "banco/$n" "$f"; done; cp banco/ui.html "$P/ia.html"; cp panel/www/brazos* "$P/"
[ -z "${OCTO_ZIM_LINUX:-}" ] || install -m755 "$OCTO_ZIM_LINUX" "$B/octo-zim"
cp $E/inicio/user.js $E/inicio/userChrome.css "$R/etc/octopus/inicio/"; cp $E/navegador/user.js $E/navegador/userChrome.css $E/navegador/inicio.html "$R/usr/share/octopus/navegador/"
FF=$R/usr/lib/firefox/octopus.cfg; head -2 "$FF" | sed "s#OCTOPUS/[0-9.]*#OCTOPUS/${V%.*}#" > "$W/cfg"; grep -q 'general.useragent.override' "$W/cfg"; cat "$W/cfg" $E/navegador/octopus.js > "$FF"
python3 -c "import cairosvg; cairosvg.svg2png(url='$E/iconos/l-documento.svg', write_to='$R/usr/share/octopus/iconos/l-documento.png', output_width=96, output_height=96)"
python3 $E/arte/armar-navegador.py "$R/usr/share/octopus/iconos/navegador.png"
mkdir -p "$R/usr/share/fonts/dibujitos"; ln -sf /usr/lib/firefox/fonts/TwemojiMozilla.ttf "$R/usr/share/fonts/dibujitos/"      # 🧮 📝: los íconos de los programas en el escritorio y en Inicio usan la letra que ya trae Firefox
install -m755 alpine/arranque.sh "$R/etc/octopus/arranque.sh"; echo "$V-alpine-x86_64" > "$R/etc/octopus/version"
( cd "$R" && sha256sum octopus/bin/* octopus/tentaculos/* > etc/octopus/SHA256SUMS )
rm -rf "$R"/octopus/python/usr/lib/python3/dist-packages/ifcopenshell* "$R"/octopus/python/usr/lib/python3/dist-packages/lark*      # planos IFC: se bajan aparte (0.24.2)
# zstd: se lee unas 10 veces más rápido que xz y pesa 34 MB más (tests/velocidad)
rm -f "$I/octopus.sfs"; mksquashfs "$R" "$I/octopus.sfs" -comp zstd -Xcompression-level 19 -b 1M -noappend -quiet -no-progress -e boot
if ! git diff --quiet "$DESDE" HEAD -- alpine/init-initramfs; then mkdir -p "$W/ini"; install -m755 alpine/init-initramfs "$W/ini/init"; while [ $(( $(stat -c %s "$I/boot/initrd.xz") % 4 )) -ne 0 ]; do printf '\0' >> "$I/boot/initrd.xz"; done; ( cd "$W/ini" && echo init | cpio -o -H newc --quiet ) | xz -9 --check=crc32 >> "$I/boot/initrd.xz"; fi
cp iso/grub-x86_64.cfg "$I/boot/grub/grub.cfg"; sbattach --remove "$I/boot/vmlinuz" 2>/dev/null || true      # se vuelve a firmar
rm -rf "$I/boot/grub/i386-pc" "$I/boot/efi.img" "$I/boot/boot.cat" "$I/octopus.firma" "$I/octopus.firma.sig"
OCTO_VERSION=$V sh tools/armar-iso.sh "$I" "$SAL"; ls -la "$SAL"; sha256sum "$SAL"
