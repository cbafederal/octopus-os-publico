#!/bin/sh
# Arma la base Alpine de OCTOPUS: raíz con los paquetes de alpine/paquetes.txt + la capa propia de OCTOPUS,
# comprimida en octopus.sfs, más el kernel de Alpine y un initramfs chico (busybox + controladores para encontrar el medio).
# Uso: tools/armar-alpine.sh CARPETA_BINARIOS SALIDA      (CARPETA_BINARIOS = out64: octo-*, dropbearmulti)
# Deja en SALIDA: octopus.sfs, vmlinuz, initrd.xz. Necesita red a dl-cdn.alpinelinux.org la primera vez (cache en $CACHE).
set -eu
cd "$(dirname "$0")/.."
B=$1; O=$2
VER=${ALPINE_VER:-v3.25}; M=https://dl-cdn.alpinelinux.org/alpine/$VER
CACHE=${CACHE:-/tmp/octo-alpine-cache}; R=$O/raiz
mkdir -p "$CACHE/apk" "$O"
if [ ! -x "$CACHE/apk.static" ]; then
    v=$(curl -fsS $M/main/x86_64/APKINDEX.tar.gz | tar -xzO APKINDEX | awk 'BEGIN{RS=""} /\nP:apk-tools-static\n/ {for(i=1;i<=NF;i++) if($i~/^V:/) print substr($i,3)}' | head -1)
    curl -fsS $M/main/x86_64/apk-tools-static-$v.apk | tar -xzO sbin/apk.static > "$CACHE/apk.static" 2>/dev/null
    chmod +x "$CACHE/apk.static"
fi
rm -rf "$R"
"$CACHE/apk.static" --arch x86_64 -X $M/main -X $M/community -U --allow-untrusted --root "$R" --initdb \
    --cache-dir "$CACHE/apk" add $(grep -v '^#' alpine/paquetes.txt) > "$O/apk.log" 2>&1 || { tail -20 "$O/apk.log"; exit 1; }
KV=$(ls "$R/lib/modules")
cp "$R/boot/vmlinuz-lts" "$O/vmlinuz"
rm -f "$R"/boot/initramfs-* "$R"/boot/vmlinuz-* "$R"/boot/System.map-*

# ---- capa OCTOPUS ----
mkdir -p "$R/octopus/bin" "$R/octopus/tentaculos" "$R/octopus/modelos" "$R/etc/octopus" "$R/etc/iwd" "$R/mnt/medio" "$R/mnt/base" "$R/data"
for b in octo-init octo-hal octo-shell octo-net octo-persist octo-scan octo-archivos octo-infer octo-agent octo-mcp octo-py octo-ssh octo-panel octo-linux octo-cuida octo-solucion octo-logo dropbearmulti octo-cloud octo-web; do
    cp "$B/$b" "$R/octopus/bin/"
done
cp common/octo_copia.py common/octo_biblio.py common/octo_saber.py common/octo_aprende.py common/octo_brazos.py common/octo_pendrives.py common/octo_documento.py aprende/ejercicios.py "$R/octopus/bin/"
# biblioteca sin internet: el buscador (biblioteca/armar.sh) y la documentación de Python. Wikipedia va aparte, afuera del sistema: tools/sumar-cerebro.sh
mkdir -p "$R/octopus/enciclopedia"; cp "${OCTO_ZIM_LINUX:?falta octo-zim: biblioteca/armar.sh}" "$R/octopus/bin/octo-zim"; chmod 755 "$R/octopus/bin/octo-zim"; cp "${OCTO_BASES:?falta octo-base: bases/armar.sh}/qjs" "$OCTO_BASES/octo-base.js" "$R/octopus/bin/"; chmod 755 "$R/octopus/bin/qjs"; cp biblioteca/python-es.zim "$R/octopus/enciclopedia/"
python3 tools/podar-firmware.py "$R"
cp alpine/octo-wifi alpine/octo-navegador alpine/octo-instalar alpine/octo-instalar-gui alpine/octo-actualizar alpine/octo-equipo alpine/octo-cerebro alpine/octo-brazos alpine/octo-informe "$R/octopus/bin/"
mkdir -p "$R/etc/gtk-3.0"; printf '[Settings]\ngtk-double-click-time=800\ngtk-double-click-distance=12\n' > "$R/etc/gtk-3.0/settings.ini"      # doble clic sin apuro
mkdir -p "$R/usr/share/locale/es/LC_MESSAGES" "$R/usr/share/i18n/locales/musl"; cp alpine/escritorio/idioma/*.mo "$R/usr/share/locale/es/LC_MESSAGES/"; cp alpine/escritorio/idioma/es_ES.UTF-8 "$R/usr/share/i18n/locales/musl/es_AR.UTF-8"      # Archivos y el calendario en castellano
mkdir -p "$R/usr/share/octopus"; cp infer/cerebros.txt alpine/logo/logo.dat "$R/usr/share/octopus/"
# firmware de NVIDIA: el paquete entero suma 104 MB. Quedan las placas de la familia de la RTX 3050 (ga10x, con el GSP que usa este kernel) y las viejas, que casi no ocupan
N="$R/lib/firmware/nvidia"; find "$N" -name '*535.113.01*' -delete; find "$N" -name 'gsp-*.bin*' ! -path '*/ga102/*' -type f -delete
while find "$N" -xtype l | grep -q .; do find "$N" -xtype l -delete; done; find "$N" -type d -empty -delete; [ -e "$N/ga107/gsp/gsp-570.144.bin.zst" ] || { echo "falta el firmware de la RTX 3050"; exit 1; }
# llave pública con la que octo-actualizar comprueba las versiones nuevas (la privada no sale de la máquina que compila)
openssl x509 -in "${OCTO_FIRMA:-$HOME/.octopus-firma}/octopus.crt" -noout -pubkey > "$R/etc/octopus/firma.pub"
for s in octo-escritorio octo-teclado octo-sesion octo-menu octo-ventana octo-mostrar-escritorio octo-aspecto octo-barra octo-wifi-ventana octo-volumen octo-guardar octo-luz octo-abriendo octo-pendrive; do cp alpine/escritorio/$s "$R/octopus/bin/"; done
# ---- escritorio: asistente en ventana (octo-shell con SDL2, compilado en un Alpine de compilación) ----
BR=$CACHE/compilar
if [ ! -x "$BR/usr/bin/gcc" ] || [ ! -f "$BR/usr/include/gtk-layer-shell/gtk-layer-shell.h" ] || [ ! -x "$BR/usr/bin/autoreconf" ]; then
    "$CACHE/apk.static" --arch x86_64 -X $M/main -X $M/community -U --allow-untrusted --root "$BR" --initdb \
        --cache-dir "$CACHE/apk" add alpine-base build-base sdl2-dev linux-headers gtk+3.0-dev gtk-layer-shell-dev autoconf automake gettext-dev xapian-core-dev > "$O/apk-compilar.log" 2>&1 || { tail "$O/apk-compilar.log"; exit 1; }
fi
rm -rf "$BR/src"; mkdir -p "$BR/src"; cp shell/octo-shell.c shell/font.h "$BR/src/"
chroot "$BR" /usr/bin/gcc -O2 -s -DOCTO_SDL -Wno-format-truncation -o /src/octo-shell-gui /src/octo-shell.c -lSDL2 -lm
cp "$BR/src/octo-shell-gui" "$R/octopus/bin/"
cp biblioteca/octo-dentro.cpp "$BR/src/"; chroot "$BR" g++ -O2 -s -o /src/octo-dentro /src/octo-dentro.cpp -lxapian; cp "$BR/src/octo-dentro" "$R/octopus/bin/"; cp -a "$BR"/usr/lib/libxapian.so.[0-9]* "$R/usr/lib/"      # busca adentro de los artículos
# panel lateral de vidrio (menú, Wi-Fi, volumen, brillo, apagar)
cp alpine/escritorio/luces/octo-luces.c "$BR/src/"; chroot "$BR" sh -c 'gcc -O2 -s -Wall $(pkg-config --cflags gtk+-3.0 gtk-layer-shell-0) -o /src/octo-luces /src/octo-luces.c $(pkg-config --libs gtk+-3.0 gtk-layer-shell-0) -lm'; cp "$BR/src/octo-luces" "$R/octopus/bin/"
cp alpine/escritorio/lateral/octo-lado.c "$BR/src/"; chroot "$BR" sh -c 'gcc -O2 -s -Wall -Wno-format-truncation $(pkg-config --cflags gtk+-3.0 gtk-layer-shell-0) -o /src/octo-lado /src/octo-lado.c $(pkg-config --libs gtk+-3.0 gtk-layer-shell-0 gio-unix-2.0) -lm'; cp "$BR/src/octo-lado" "$R/octopus/bin/"
rm -f "$R/usr/share/fonts/inter/Inter.ttc"        # queda solo la letra variable (~850 KB)
# yad sin la parte de páginas web: las ventanas del instalador no la usan
if [ ! -x "$BR/yad/yad" ]; then
    rm -rf "$BR/yad-src"; git clone -q --depth 1 --branch v15.0 https://github.com/v1cont/yad "$BR/yad-src"
    chroot "$BR" sh -c 'cd /yad-src && autoreconf -ivf && CFLAGS="-O2 -Wno-error -std=gnu17" ./configure --prefix=/usr --disable-html --disable-spell --disable-sourceview --disable-tools --disable-icon-browser && make -j$(nproc) -C src' > "$O/yad.log" 2>&1 || { tail -20 "$O/yad.log"; exit 1; }
    mkdir -p "$BR/yad"; strip -o "$BR/yad/yad" "$BR/yad-src/src/yad"
fi
cp "$BR/yad/yad" "$R/usr/bin/yad"; [ ! -e "$R/usr/lib/libwebkit2gtk-4.1.so.0" ] || { echo "algo sigue trayendo WebKit"; exit 1; }
# instalador: OCTO se come el sistema mientras se copia
cp instalador/octo-come.c "$BR/src/"; chroot "$BR" sh -c 'gcc -O2 -s $(sdl2-config --cflags) -o /src/octo-come /src/octo-come.c -lSDL2 -lm'; cp "$BR/src/octo-come" "$R/octopus/bin/"
mkdir -p "$R/usr/share/octopus"; cp alpine/recetas.json "$R/usr/share/octopus/"; python3 instalador/armar-dibujos.py alpine/escritorio/arte/armar-octo.py "$R/usr/share/octopus/octo-come.dat"
E=alpine/escritorio
mkdir -p "$R/etc/octopus/escritorio/config/labwc" "$R/etc/octopus/escritorio/config/waybar" "$R/etc/octopus/escritorio/config/fuzzel" \
         "$R/usr/share/themes/Octopus/labwc" "$R/usr/share/octopus" "$R/usr/share/applications"
cp $E/labwc/rc.xml $E/labwc/autostart $E/labwc/menu.xml "$R/etc/octopus/escritorio/config/labwc/"
cp $E/waybar/config $E/waybar/style.css $E/waybar/iconos.css "$R/etc/octopus/escritorio/config/waybar/"
cp $E/iconos.json "$R/etc/octopus/escritorio/"
cp $E/fuzzel/fuzzel.ini "$R/etc/octopus/escritorio/config/fuzzel/"
cp $E/labwc/themerc "$R/usr/share/themes/Octopus/labwc/themerc"
cp $E/aplicaciones/*.desktop "$R/usr/share/applications/"
# pantalla de inicio (opción A): página que sirve octo-panel y perfil de Firefox sin barras
mkdir -p "$R/usr/share/octopus/panel/iconos" "$R/etc/octopus/inicio"
cp panel/www/brazos* panel/www/index.html panel/www/estilos.css panel/www/app.js panel/www/programas.js panel/www/conexion.js panel/www/programas.css panel/www/programa.html panel/www/programa.css panel/www/programa.js panel/www/fondo.svg "$R/usr/share/octopus/panel/"
cp panel/www/iconos/*.svg "$R/usr/share/octopus/panel/iconos/"
cp banco/ui.html "$R/usr/share/octopus/panel/ia.html"; cp banco/ui.css banco/ui.js banco/tabla.js banco/octo-fotos.js banco/octo-vivo.js banco/llave.svg banco/logo.svg banco/mascota.svg panel/www/qr.js "$R/usr/share/octopus/panel/"   # pantalla de la IA (la misma del banco)
cp $E/inicio/user.js $E/inicio/userChrome.css "$R/etc/octopus/inicio/"
A="$R/usr/share/applications"                    # menú de Inicio en criollo y sin entradas repetidas
for f in foot-server footclient libfm-pref-apps lxshortcut org.freedesktop.Xwayland pcmanfm-desktop-pref; do
    [ -f "$A/$f.desktop" ] && echo "NoDisplay=true" >> "$A/$f.desktop"
done
sed -i 's/^Name=.*/Name=Terminal/; /^Name\[/d; /^GenericName/d' "$A/foot.desktop"; sed -i 's/^Name=.*/Name=Archivos/; /^Name\[/d; /^GenericName/d' "$A/pcmanfm.desktop"
mkdir -p "$R/usr/share/octopus/iconos"; cp panel/www/iconos/*.svg "$R/usr/share/octopus/iconos/"   # íconos del menú (no hay tema de íconos)
sed -i 's#^Icon=.*#Icon=/usr/share/octopus/iconos/consola.png#' "$A/foot.desktop"
sed -i 's#^Icon=.*#Icon=/usr/share/octopus/iconos/carpeta.png#' "$A/pcmanfm.desktop"
sed -i 's#^Icon=.*#Icon=/usr/share/octopus/iconos/navegador.png#; s/^Name=.*/Name=OCTOPUS for Firefox/; s#^Exec=[^ ]*firefox#Exec=/octopus/bin/octo-web#; /^Actions=/d; /^\[Desktop Action/,$d; /^Name\[/d; /^GenericName/d' "$A/firefox.desktop"
grep -q "^Exec=/octopus/bin/octo-web" "$A/firefox.desktop" || { echo "ERROR: el ícono del navegador no abre el de OCTOPUS"; exit 1; }
for f in "$A"/*.desktop; do case "$f" in *octopus-*|*foot.desktop|*pcmanfm.desktop|*firefox.desktop) ;; *) grep -q '^NoDisplay=true' "$f" || echo "NoDisplay=true" >> "$f";; esac; done
printf '%s/main\n%s/community\n' "$M" "$M" > "$R/etc/apk/repositories"   # para instalar paquetes desde OCTOPUS (apk add)
# paquetes del sistema base (todos los que trae la ISO, con sus dependencias): la IA no los puede quitar (octo-linux)
awk '/^P:/ {print substr($0,3)}' "$R/lib/apk/db/installed" | sort -u > "$R/etc/octopus/apk-base"   # todos los de la ISO
cp "$R/etc/apk/world" "$R/etc/octopus/world-base"                        # lo que no está acá lo agregó el dueño: se guarda y se repone (octo-equipo)
# Firefox se presenta como OCTOPUS al final del user-agent (sin sacar Linux/Firefox), para verlo en los registros de las webs
FFV=$(awk '/^P:firefox$/ {f=1; next} f && /^V:/ {print substr($0,3); exit}' "$R/lib/apk/db/installed" | cut -d. -f1)
OV=$(cut -d. -f1,2 "${VERSION_FILE:-/dev/null}" 2>/dev/null || echo 0)
mkdir -p "$R/usr/lib/firefox/defaults/pref"
printf '// autoconfig de OCTOPUS\npref("general.config.filename", "octopus.cfg");\npref("general.config.obscure_value", 0);\npref("general.config.sandbox_enabled", false);\n' > "$R/usr/lib/firefox/defaults/pref/autoconfig.js"
printf '// OCTOPUS OS: user-agent con la marca al final\ndefaultPref("general.useragent.override", "Mozilla/5.0 (X11; Linux x86_64; rv:%s.0) Gecko/20100101 Firefox/%s.0 OCTOPUS/%s (for Firefox)");\n' "$FFV" "$FFV" "$OV" > "$R/usr/lib/firefox/octopus.cfg"
cat $E/navegador/octopus.js >> "$R/usr/lib/firefox/octopus.cfg"          # botón de OCTO y pestaña nueva
mkdir -p "$R/usr/share/octopus/navegador"; cp $E/navegador/user.js $E/navegador/userChrome.css $E/navegador/inicio.html "$R/usr/share/octopus/navegador/"; install -m755 $E/navegador/octo-web "$R/octopus/bin/octo-web"
python3 -c "
import cairosvg
cairosvg.svg2png(url='panel/www/fondo.svg', write_to='$R/usr/share/octopus/fondo.png', output_width=1920, output_height=1080)
cairosvg.svg2png(url='alpine/escritorio/arte/fondo-liso.svg', write_to='$R/usr/share/octopus/fondo-liso.png', output_width=1920, output_height=1080)
for n in ('laboratorio', 'oscuro'): cairosvg.svg2png(url='alpine/escritorio/arte/fondos_octopus-%s-1920x1080.svg' % n, write_to='$R/usr/share/octopus/fondo-%s.png' % n, output_width=1920, output_height=1080)
import glob, os
for f in glob.glob('$E/arte/poses/*.svg'): cairosvg.svg2png(url=f, write_to='$R/usr/share/octopus/iconos/' + os.path.basename(f)[:-4] + '.png', output_width=140)      # OCTO en cada forma, para el panel lateral
for f in glob.glob('$E/iconos/*.svg'): cairosvg.svg2png(url=f, write_to='$R/usr/share/octopus/iconos/' + os.path.basename(f)[:-4] + '.png', output_width=220 if 'mascota' in f else 96, output_height=220 if 'mascota' in f else 96)
"
python3 $E/arte/armar-fondos.py "$R/usr/share/octopus"
python3 $E/arte/armar-navegador.py "$R/usr/share/octopus/iconos/navegador.png"
mkdir -p "$R/usr/share/fonts/dibujitos"; ln -sf /usr/lib/firefox/fonts/TwemojiMozilla.ttf "$R/usr/share/fonts/dibujitos/"      # 🧮 📝: los íconos de los programas en el escritorio y en Inicio usan la letra que ya trae Firefox
cp alpine/arranque.sh "$R/etc/octopus/arranque.sh"
cp alpine/iwd.conf "$R/etc/iwd/main.conf"
mkdir -p "$R/usr/lib/firefox/distribution"; cp alpine/policies.json "$R/usr/lib/firefox/distribution/policies.json"
# Alpine no trae Firefox en castellano: el idioma lo baja el propio Firefox de Mozilla la primera vez que hay internet, de la misma versión
FFC=$(awk '/^P:firefox$/ {f=1; next} f && /^V:/ {print substr($0,3); exit}' "$R/lib/apk/db/installed" | sed 's/-r.*//')
python3 - "$R/usr/lib/firefox/distribution/policies.json" "$FFC" <<'EOF'
import json, sys
p, v = sys.argv[1:]; d = json.load(open(p)); d["policies"]["ExtensionSettings"]["langpack-es-AR@firefox.mozilla.org"] = {"installation_mode": "normal_installed", "install_url": f"https://releases.mozilla.org/pub/firefox/releases/{v}/linux-x86_64/xpi/es-AR.xpi"}
json.dump(d, open(p, "w"), ensure_ascii=False, indent=2)
EOF
cp tentaculos/*.manifest "$R/octopus/tentaculos/"
for t in ssh python ia-local; do sed -i 's/^estado=.*/estado=activo/' "$R/octopus/tentaculos/$t.manifest"; done
sed -i 's/^estado=.*/estado=activo/; s/^descripcion=.*/descripcion=drivers del kernel Linux (Alpine), cargados por udev/' "$R/octopus/tentaculos/drivers.manifest"
cat >> "$R/octopus/tentaculos/wifi.manifest" <<'EOF'
nombre=wifi
version=0.1.0
estado=activo
fase=E
descripcion=Wi-Fi con iwd: redes, conectar y recordar (base Alpine)
EOF
cat >> "$R/octopus/tentaculos/navegador.manifest" <<'EOF'
nombre=navegador
version=0.1.0
estado=activo
fase=E
descripcion=Firefox a pantalla completa (cage), usuario sin privilegios
EOF
cp -a "$B/python" "$R/octopus/python"; cp py/octo_ar.py py/octo_sistema.py "$R/octopus/python/usr/lib/python$(cat "$R/octopus/python/usr/lib/octo-python-version")/"
for n in laboratorio oscuro; do cp "alpine/escritorio/arte/fondos_octopus-$n-1920x1080.svg" "$R/usr/share/octopus/panel/fondo-$n.svg"; done
echo /extra > "$R/octopus/python/usr/lib/python3/dist-packages/octo.pth"      # bibliotecas bajadas por el dueño (octo_biblio.py)
ln -sf /usr/share/zoneinfo/America/Argentina/Cordoba "$R/etc/localtime"   # enlace: waybar saca la zona del nombre
cp /usr/share/zoneinfo/tzdata.zi "$R/usr/share/zoneinfo/"   # la pide libstdc++ (waybar); Alpine no la trae
# usuarios: "octopus" = IA por SSH (shell octo-mcp, solo MCP); "navegante" = Firefox sin privilegios
echo 'octopus:*:1000:1000:IA por SSH:/run/octopus/ssh:/octopus/bin/octo-mcp' >> "$R/etc/passwd"
echo 'navegante:*:1001:1001:Navegador:/home/navegante:/sbin/nologin' >> "$R/etc/passwd"
echo 'persona:*:1002:1002:Persona:/home/persona:/bin/sh' >> "$R/etc/passwd"
echo 'octopus:x:1000:' >> "$R/etc/group"; echo 'navegante:x:1001:' >> "$R/etc/group"; echo 'persona:x:1002:' >> "$R/etc/group"
sed -i 's/^seat:x:\([0-9]*\):.*/seat:x:\1:navegante,persona/; s/^netdev:x:\([0-9]*\):.*/netdev:x:\1:persona/; s/^video:x:\([0-9]*\):\(.*\)/video:x:\1:\2,persona/; s/^input:x:\([0-9]*\):.*/input:x:\1:persona/; s/^audio:x:\([0-9]*\):.*/audio:x:\1:persona,navegante/' "$R/etc/group"
echo /octopus/bin/octo-mcp >> "$R/etc/shells"
install -m755 alpine/terminal/octo-admin "$R/octopus/bin/"; mkdir -p "$R/usr/local/bin"; install -m755 alpine/terminal/sudo alpine/terminal/herramientas "$R/usr/local/bin/"; sed -i 's/^root:[^:]*:/root:!:/' "$R/etc/shadow"      # root cerrado: se abre con la contraseña del dueño (sudo)
echo octopus > "$R/etc/hostname"
cat "${VERSION_FILE:-/dev/null}" > "$R/etc/octopus/version" 2>/dev/null || true
( cd "$R" && sha256sum octopus/bin/* octopus/tentaculos/* > etc/octopus/SHA256SUMS )
rm -f "$O/octopus.sfs"
mksquashfs "$R" "$O/octopus.sfs" -comp zstd -Xcompression-level 19 -b 1M -noappend -quiet -e boot

# ---- initramfs: busybox + controladores para encontrar el pendrive/CD ----
I=$O/initramfs; rm -rf "$I"; mkdir -p "$I/bin" "$I/lib/modules/$KV"
cp "$R/bin/busybox.static" "$I/bin/busybox"
cp alpine/init-initramfs "$I/init"; cp "$B/octo-logo" "$I/octo-logo"; cp alpine/logo/logo.dat "$I/"; chmod 755 "$I/octo-logo"
python3 - "$R/lib/modules/$KV" "$I/lib/modules/$KV" <<'PY'
import os, shutil, sys
src, dst = sys.argv[1], sys.argv[2]
dep = {}
for l in open(os.path.join(src, "modules.dep")):
    m, _, r = l.partition(":"); dep[m] = r.split()
pref = ("kernel/drivers/usb/host/", "kernel/drivers/usb/storage/", "kernel/drivers/usb/common/", "kernel/drivers/usb/core/",
        "kernel/drivers/ata/", "kernel/drivers/scsi/sd_mod", "kernel/drivers/scsi/sr_mod", "kernel/drivers/scsi/scsi_mod",
        "kernel/drivers/cdrom/", "kernel/drivers/block/loop", "kernel/drivers/block/virtio_blk", "kernel/drivers/mmc/",
        "kernel/drivers/nvme/", "kernel/drivers/virtio/", "kernel/fs/isofs/", "kernel/fs/squashfs/", "kernel/fs/overlayfs/", "kernel/fs/ext4/",
        "kernel/fs/fat/", "kernel/fs/nls/nls_utf8", "kernel/fs/nls/nls_cp437", "kernel/fs/nls/nls_ascii", "kernel/drivers/hid/hid-generic", "kernel/drivers/hid/usbhid/")
todo = [m for m in dep if m.startswith(pref)]; vistos = set()
while todo:
    m = todo.pop()
    if m in vistos: continue
    vistos.add(m); todo += dep.get(m, [])
for m in vistos:
    os.makedirs(os.path.dirname(os.path.join(dst, m)), exist_ok=True); shutil.copy2(os.path.join(src, m), os.path.join(dst, m))
for f in os.listdir(src):
    if f.startswith("modules."): shutil.copy2(os.path.join(src, f), dst)
print(f"initramfs: {len(vistos)} módulos")
PY
( cd "$I" && find . | LC_ALL=C sort | cpio -o -H newc --quiet ) | xz -9 --check=crc32 > "$O/initrd.xz"
[ "$(stat -c %s "$O/initrd.xz")" -gt 500000 ] || { echo "ERROR: el arranque (initrd) salió vacío: ¿falta cpio?"; exit 1; }
ls -la "$O/vmlinuz" "$O/initrd.xz" "$O/octopus.sfs"
