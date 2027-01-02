#!/bin/sh
# Versión nueva sin rearmar todo: toma una ISO de OCTOPUS ya publicada, cambia SOLO la capa propia (binarios, guiones, escritorio, plantillas) y la vuelve a firmar.
# Los paquetes de Alpine, el kernel y el arranque quedan iguales a los de esa ISO, ya probados. Si cambia alpine/paquetes.txt, el kernel, init-initramfs o el instalador con dibujos, va build-alpine.sh entero.
# Si cambió init-initramfs, se agrega el nuevo al final del initrd (el kernel usa el último). SIN_ALPINE=1: los tres programas que se compilan en Alpine (octo-shell-gui, octo-lado, octo-dentro) salen de la ISO anterior; solo vale si no cambiaron.
# SUMAR="paquete …": agrega esos paquetes de Alpine a la ISO anterior sin actualizar los demás (tienen que estar también en paquetes.txt). Poda el firmware de nuevo.
# MISMO_ARRANQUE=1: no rehace GRUB, shim ni la partición EFI: los deja tal cual los de la ISO anterior y cambia solo el sistema, la firma y lo que haya cambiado del menú. Sirve en una máquina sin los GRUB de PC (por ejemplo, ARM).
# CC64 y CC32: compiladores para x86_64 e i686 si la máquina no es una PC (x86_64-linux-gnu-gcc, i686-linux-gnu-gcc).
# Uso (root): tools/remendar-iso.sh ISO_ANTERIOR_SIN_CEREBRO CARPETA_TRABAJO SALIDA.iso      Requiere CACHE con el Alpine de compilar (lo crea tools/armar-alpine.sh) y ~/.octopus-firma
set -eu
VIEJA=$(realpath "$1"); mkdir -p "$2"; W=$(realpath "$2"); SAL=$(realpath -m "$3"); cd "$(dirname "$0")/.."; V=$(sed -n 's/^VERSION=//p' build-alpine.sh); BR=${CACHE:-/tmp/octo-alpine-cache}/compilar; R=$W/raiz; I=$W/iso; O=$W/bin
[ -n "${SIN_ALPINE:-}" ] || [ -x "$BR/usr/bin/gcc" ] || { echo "falta el Alpine de compilar en $BR"; exit 1; }
rm -rf "$R" "$I" "$O"; mkdir -p "$I" "$O"; xorriso -osirrox on -indev "$VIEJA" -extract / "$I" 2>/dev/null; chmod -R u+w "$I"; unsquashfs -q -n -d "$R" "$I/octopus.sfs" >/dev/null
for f in $([ -n "${SUMAR:-}" ] || echo alpine/paquetes.txt) instalador ${SIN_ALPINE:+shell/octo-shell.c tools/gen_font.py alpine/escritorio/lateral/octo-lado.c biblioteca/octo-dentro.cpp}; do git diff --quiet "${DESDE:?DESDE=commit de la versión anterior}" HEAD -- "$f" || { echo "cambió $f: hace falta build-alpine.sh entero"; exit 1; }; done
if [ -n "${SUMAR:-}" ]; then
    for p in $SUMAR; do grep -qx "$p" alpine/paquetes.txt || { echo "$p no está en paquetes.txt"; exit 1; }; done
    A=${CACHE:-/tmp/octo-alpine-cache}; M=https://dl-cdn.alpinelinux.org/alpine/v3.25; cp "$R/lib/apk/db/installed" "$W/antes.txt"
    "$A/apk.static" --arch x86_64 -X $M/main -X $M/community -U --allow-untrusted --root "$R" --cache-dir "$A/apk" add $SUMAR
    python3 - "$W/antes.txt" "$R/lib/apk/db/installed" <<'P'
import sys                                                               # nada de lo que ya estaba puede haber cambiado de versión
v = lambda f: {x[2:]: y[2:] for b in open(f).read().split("\n\n") for x in b.split("\n") if x.startswith("P:") for y in b.split("\n") if y.startswith("V:")}
a, d = map(v, sys.argv[1:]); m = {k for k in a if a[k] != d.get(k)}; print("agregados:", *sorted(set(d) - set(a))); sys.exit(f"cambiaron: {m}" if m else 0)
P
    python3 tools/podar-firmware.py "$R"; awk '/^P:/ {print substr($0,3)}' "$R/lib/apk/db/installed" | sort -u > "$R/etc/octopus/apk-base"; cp "$R/etc/apk/world" "$R/etc/octopus/world-base"
fi
GCC=${CC64:-gcc}; C="-m64 -O2 -static -s -Wno-format-truncation"; python3 tools/gen_font.py shell/font.h
$GCC $C -o $O/octo-init init/octo-init.c; $GCC $C -o $O/octo-hal hal/octo-hal.c; $GCC $C -o $O/octo-shell shell/octo-shell.c -lm; $GCC $C -o $O/octo-net net/octo-net.c; $GCC $C -o $O/octo-persist persist/octo-persist.c; $GCC $C -o $O/octo-scan scan/octo-scan.c; $GCC $C -o $O/octo-archivos archivos/octo-archivos.c; $GCC $C -o $O/octo-infer infer/octo-infer.c
$GCC $C -o $O/octo-agent agent/octo-agent.c agent/cJSON.c common/acciones.c; $GCC $C -o $O/octo-mcp mcp/octo-mcp.c agent/cJSON.c common/acciones.c; $GCC $C -o $O/octo-py py/octo-py.c common/acciones.c; $GCC $C -o $O/octo-ssh ssh/octo-ssh.c common/acciones.c
$GCC $C -o $O/octo-panel panel/octo-panel.c agent/cJSON.c common/acciones.c; $GCC $C -o $O/octo-linux linux/octo-linux.c common/acciones.c; $GCC $C -o $O/octo-cuida cuida/octo-cuida.c agent/cJSON.c -lm; $GCC $C -o $O/octo-solucion solucion/octo-solucion.c; $GCC $C -o $O/octo-logo logo/octo-logo.c
GCC=${CC32:-gcc}; C="-m32 -march=i686 -Os -static -s -Wno-format-truncation -Icloud/bearssl/inc -Icloud"; $GCC $C -o $O/octo-cloud cloud/octo-cloud.c cloud/bearssl/libbearssl32.a; $GCC $C -o $O/octo-web web/octo-web.c cloud/bearssl/libbearssl32.a
if [ -z "${SIN_ALPINE:-}" ]; then rm -rf "$BR/src"; mkdir -p "$BR/src"; cp shell/octo-shell.c shell/font.h alpine/escritorio/lateral/octo-lado.c alpine/escritorio/luces/octo-luces.c biblioteca/octo-dentro.cpp "$BR/src/"
chroot "$BR" sh -c 'cd /src; gcc -O2 -s -DOCTO_SDL -Wno-format-truncation -o octo-shell-gui octo-shell.c -lSDL2 -lm && g++ -O2 -s -o octo-dentro octo-dentro.cpp -lxapian && gcc -O2 -s -Wall -Wno-format-truncation $(pkg-config --cflags gtk+-3.0 gtk-layer-shell-0) -o octo-lado octo-lado.c $(pkg-config --libs gtk+-3.0 gtk-layer-shell-0) -lm && gcc -O2 -s -Wall $(pkg-config --cflags gtk+-3.0 gtk-layer-shell-0) -o octo-luces octo-luces.c $(pkg-config --libs gtk+-3.0 gtk-layer-shell-0) -lm'
cp "$BR/src/octo-luces" "$BR/src/octo-shell-gui" "$BR/src/octo-lado" "$BR/src/octo-dentro" "$O/"; fi; SOLO_JS=1 sh bases/armar.sh "$O"
[ -n "${SIN_ALPINE:-}" ] || cp -a "$BR"/usr/lib/libxapian.so.[0-9]* "$R/usr/lib/"      # octo-dentro: el índice de palabras que traen las bases de Kiwix. En el Alpine de compilar: apk add xapian-core-dev
B=$R/octopus/bin; E=alpine/escritorio; web=; [ -f "$B/octo-web" ] && file -b "$B/octo-web" | grep -q script && rm -f "$O/octo-web"      # octo-web de la ISO es el del navegador (guion), no el de texto
install -m755 "$O"/* "$B/"; chmod 644 "$B/octo-base.js"
cp common/octo_copia.py common/octo_biblio.py common/octo_saber.py common/octo_aprende.py common/octo_brazos.py common/octo_pendrives.py common/octo_documento.py aprende/ejercicios.py "$B/"
install -m755 alpine/terminal/octo-admin "$B/"; mkdir -p "$R/usr/local/bin"; install -m755 alpine/terminal/sudo alpine/terminal/herramientas "$R/usr/local/bin/"; sed -i 's/^root:[^:]*:/root:!:/' "$R/etc/shadow"      # root venía con la contraseña vacía
install -m755 alpine/octo-wifi alpine/octo-navegador alpine/octo-instalar alpine/octo-instalar-gui alpine/octo-actualizar alpine/octo-equipo alpine/octo-cerebro alpine/octo-brazos alpine/octo-informe $E/octo-* $E/navegador/octo-web "$B/"
mkdir -p "$R/etc/gtk-3.0"; printf '[Settings]\ngtk-double-click-time=800\ngtk-double-click-distance=12\n' > "$R/etc/gtk-3.0/settings.ini"      # doble clic sin apuro
mkdir -p "$R/usr/share/locale/es/LC_MESSAGES" "$R/usr/share/i18n/locales/musl"; cp alpine/escritorio/idioma/*.mo "$R/usr/share/locale/es/LC_MESSAGES/"; cp alpine/escritorio/idioma/es_ES.UTF-8 "$R/usr/share/i18n/locales/musl/es_AR.UTF-8"      # Archivos y el calendario en castellano
cp infer/cerebros.txt alpine/recetas.json alpine/logo/logo.dat "$R/usr/share/octopus/"; D=$R/etc/octopus/escritorio
cp $E/labwc/rc.xml $E/labwc/autostart $E/labwc/menu.xml "$D/config/labwc/"; cp $E/waybar/config $E/waybar/style.css $E/waybar/iconos.css "$D/config/waybar/"; cp $E/iconos.json "$D/"; cp $E/fuzzel/fuzzel.ini "$D/config/fuzzel/"; cp $E/labwc/themerc "$R/usr/share/themes/Octopus/labwc/themerc"
P=$R/usr/share/octopus/panel; for f in "$P"/*; do n=${f##*/}; [ -f "panel/www/$n" ] && cp "panel/www/$n" "$f"; [ -f "banco/$n" ] && [ ! -f "panel/www/$n" ] && cp "banco/$n" "$f"; done; cp banco/ui.html "$P/ia.html"; cp panel/www/brazos* panel/www/clip.svg banco/llave.svg "$P/"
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
if ! git diff --quiet "$DESDE" HEAD -- alpine/init-initramfs; then mkdir -p "$W/ini"; install -m755 alpine/init-initramfs "$W/ini/init"; install -m755 "$O/octo-logo" "$W/ini/octo-logo"; cp alpine/logo/logo.dat "$W/ini/"; while [ $(( $(stat -c %s "$I/boot/initrd.xz") % 4 )) -ne 0 ]; do printf '\0' >> "$I/boot/initrd.xz"; done; ( cd "$W/ini" && printf "init\nocto-logo\nlogo.dat\n" | cpio -o -H newc --quiet ) | xz -9 --check=crc32 >> "$I/boot/initrd.xz"; fi
if [ -n "${MISMO_ARRANQUE:-}" ]; then
    { echo "version=$V"; for f in boot/vmlinuz boot/initrd.xz octopus.sfs; do echo "$(sha256sum < "$I/$f" | cut -d' ' -f1)  ${f##*/}"; done; } > "$I/octopus.firma"
    openssl dgst -sha256 -sign "${OCTO_FIRMA:-$HOME/.octopus-firma}/octopus.key" -out "$I/octopus.firma.sig" "$I/octopus.firma"
    openssl dgst -sha256 -verify "$R/etc/octopus/firma.pub" -signature "$I/octopus.firma.sig" "$I/octopus.firma"      # la misma llave que ya conocen los instalados
    cp iso/grub-x86_64.cfg "$I/boot/grub/grub.cfg"; rm -f "$SAL"
    xorriso -indev "$VIEJA" -outdev "$SAL" -boot_image any replay -joliet on -update "$I/octopus.sfs" /octopus.sfs -update "$I/octopus.firma" /octopus.firma -update "$I/octopus.firma.sig" /octopus.firma.sig -update "$I/boot/initrd.xz" /boot/initrd.xz -update "$I/boot/grub/grub.cfg" /boot/grub/grub.cfg -commit 2>&1 | grep -iE 'error|fail|sorry|written' || true
    ls -la "$SAL"; sha256sum "$SAL"; exit 0
fi
cp iso/grub-x86_64.cfg "$I/boot/grub/grub.cfg"; sbattach --remove "$I/boot/vmlinuz" 2>/dev/null || true      # se vuelve a firmar
rm -rf "$I/boot/grub/i386-pc" "$I/boot/efi.img" "$I/boot/boot.cat" "$I/octopus.firma" "$I/octopus.firma.sig"
OCTO_VERSION=$V sh tools/armar-iso.sh "$I" "$SAL"; ls -la "$SAL"; sha256sum "$SAL"
