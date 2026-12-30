#!/bin/sh
# Prepara un Alpine 3.25 (chroot) con el escritorio de OCTOPUS para probarlo sin pantalla (labwc headless).
# Uso: tests/escritorio/preparar.sh RAIZ BIN_PANEL      (RAIZ = chroot con labwc, waybar, fuzzel, firefox, foot, wlrctl, lswt,
#      grim, wlr-randr, sdl2-dev, build-base; BIN_PANEL = octo-panel compilado)
set -eu
cd "$(dirname "$0")/../.."
R=$1; E=alpine/escritorio
mkdir -p $R/octopus/bin $R/src $R/etc/octopus/escritorio/config/labwc $R/etc/octopus/escritorio/config/waybar \
         $R/etc/octopus/escritorio/config/fuzzel $R/usr/share/themes/Octopus/labwc $R/usr/share/octopus/panel/iconos $R/etc/octopus/inicio
cp shell/octo-shell.c shell/font.h $R/src/
chroot $R gcc -O2 -s -DOCTO_SDL -Wno-format-truncation -o /src/octo-shell-gui /src/octo-shell.c -lSDL2 -lm
cp $E/lateral/octo-lado.c $R/src/
chroot $R sh -c 'gcc -O2 -s -Wall -Wno-format-truncation $(pkg-config --cflags gtk+-3.0 gtk-layer-shell-0) -o /src/octo-lado /src/octo-lado.c $(pkg-config --libs gtk+-3.0 gtk-layer-shell-0 gio-unix-2.0) -lm'
rm -f $R/octopus/bin/octo-lado; cp $R/src/octo-lado $R/octopus/bin/; rm -f $R/octopus/bin/octo-shell-gui $R/octopus/bin/octo-panel; cp $R/src/octo-shell-gui "$2" $R/octopus/bin/
gcc -m64 -O2 -static -s -Wno-format-truncation -o $R/octopus/bin/octo-archivos archivos/octo-archivos.c
gcc -m64 -O2 -static -s -Wno-format-truncation -o $R/octopus/bin/octo-linux linux/octo-linux.c common/acciones.c
gcc -m64 -O2 -static -s -Wno-format-truncation -o $R/octopus/bin/octo-agent agent/octo-agent.c agent/cJSON.c common/acciones.c
for s in octo-escritorio octo-teclado octo-sesion octo-menu octo-ventana octo-mostrar-escritorio octo-aspecto octo-barra octo-wifi-ventana octo-volumen; do cp $E/$s $R/octopus/bin/; done
cp $E/labwc/rc.xml $E/labwc/autostart $E/labwc/menu.xml $R/etc/octopus/escritorio/config/labwc/
cp $E/waybar/config $E/waybar/style.css $E/waybar/iconos.css $R/etc/octopus/escritorio/config/waybar/; cp $E/iconos.json $R/etc/octopus/escritorio/
cp $E/fuzzel/fuzzel.ini $R/etc/octopus/escritorio/config/fuzzel/
cp $E/labwc/themerc $R/usr/share/themes/Octopus/labwc/themerc
cp $E/aplicaciones/*.desktop $R/usr/share/applications/
cp panel/www/*.html panel/www/*.css panel/www/*.js panel/www/fondo.svg $R/usr/share/octopus/panel/
cp banco/ui.html $R/usr/share/octopus/panel/ia.html; cp banco/ui.css banco/ui.js banco/tabla.js panel/www/qr.js banco/logo.svg banco/mascota.svg $R/usr/share/octopus/panel/
cp panel/www/iconos/*.svg $R/usr/share/octopus/panel/iconos/
cp $E/inicio/user.js $E/inicio/userChrome.css $R/etc/octopus/inicio/
mkdir -p $R/usr/share/octopus/navegador; cp $E/navegador/user.js $E/navegador/userChrome.css $E/navegador/inicio.html $R/usr/share/octopus/navegador/; cp $E/navegador/octo-web $R/octopus/bin/
mkdir -p $R/usr/lib/firefox/distribution; cp alpine/policies.json $R/usr/lib/firefox/distribution/
python3 -c "
import cairosvg
cairosvg.svg2png(url='panel/www/fondo.svg', write_to='$R/usr/share/octopus/fondo.png', output_width=1920, output_height=1080)
import glob, os
os.makedirs('$R/usr/share/octopus/iconos', exist_ok=True)
for f in glob.glob('$E/iconos/*.svg'): cairosvg.svg2png(url=f, write_to='$R/usr/share/octopus/iconos/' + os.path.basename(f)[:-4] + '.png', output_width=220 if 'mascota' in f else 96, output_height=220 if 'mascota' in f else 96)
cairosvg.svg2png(url='alpine/escritorio/arte/fondo-liso.svg', write_to='$R/usr/share/octopus/fondo-liso.png', output_width=1920, output_height=1080)"
cp panel/www/iconos/*.svg $R/usr/share/octopus/iconos/
[ -f $R/usr/share/octopus/fondo-noche.png ] && [ ! $E/arte/armar-fondos.py -nt $R/usr/share/octopus/fondo-noche.png ] || python3 $E/arte/armar-fondos.py $R/usr/share/octopus
grep -q '^persona:' $R/etc/passwd || { echo 'persona:*:1002:1002:Persona:/home/persona:/bin/sh' >> $R/etc/passwd; echo 'persona:x:1002:' >> $R/etc/group; }
mkdir -p $R/run/octopus
echo listo
