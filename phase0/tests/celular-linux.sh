#!/bin/bash
# Instalador del escritorio Linux del celular, con Termux y proot-distro de mentira (carpetas de las versiones vieja y nueva) y los pasos de Debian corriendo aislados de verdad. No instala XFCE: eso solo se ve en un teléfono.
mkdir -p /reg; cd "$(dirname "$0")/.."; F=0; ok() { if [ "$1" = 0 ]; then echo "OK   $2"; else echo "MAL  $2"; F=1; fi; }
for v in installed-rootfs/debian containers/debian/rootfs roto; do
  T=$(mktemp -d); export PREFIX=$T/usr TERMUX_VERSION=x HOME=$T/home REG=$T; D=$T/Download/OCTOPUS; mkdir -p $PREFIX/{bin,tmp} $HOME $D $T/{root,opt,ulb,app,falso} $PREFIX/var/lib/proot-distro/$v/root
  cp celular/*.sh $D/; sh banco/armar-zip.sh $D >/dev/null
  for c in pkg termux-setup-storage; do printf '#!/bin/sh\nexit 0\n' > $T/falso/$c; done; cp $T/falso/pkg $T/falso/pkill; printf '#!/bin/sh\nexit 1\n' > $T/falso/dpkg; printf '#!/bin/sh\necho "$*" >> /reg/apt\n' > $T/falso/apt-get; printf '#!/bin/sh\n' > $T/falso/firefox-esr
  cat > $T/falso/proot-distro <<'P'
#!/bin/bash
[ "$1" = install ] && { echo "ya instalado"; exit 1; }
[ -d "$PREFIX/var/lib/proot-distro/roto" ] && exit 1
shift 2; C=(); [ "$1" = --shared-tmp ] && { C=(--bind "$PREFIX/tmp" /tmp); shift; }; [ "$1" = -- ] && shift
exec bwrap --ro-bind / / --dev /dev --proc /proc --tmpfs /tmp --bind "$REG/root" /root --bind "$REG/opt" /opt --bind "$REG/ulb" /usr/local/bin --bind "$REG/app" /usr/share/applications --tmpfs /mnt --bind "$REG" /reg --setenv HOME /root --setenv PATH "/reg/falso:/usr/local/bin:/usr/bin:/bin" "${C[@]}" "$@"
P
  chmod +x $T/falso/*; PATH=$T/falso:$PATH bash $D/instalar-en-termux.sh > $T/sal 2>&1; r=$?
  if [ $v = roto ]; then ok $([ $r != 0 ] && grep -q "no quedó bien instalado" $T/sal; echo $?) "si Debian no se instaló, lo dice y para"; continue; fi
  ok $([ $r = 0 ] && grep -q LISTO $T/sal; echo $?) "termina con Debian en $v"; [ $r = 0 ] || tail -5 $T/sal
  ok $([ -f $T/opt/octopus/octo-banco.py ] && grep -q "OCTOPUS tomado de $D" $T/sal; echo $?) "encuentra OCTOPUS en la carpeta donde lo deja la app"
  ok $([ -x $PREFIX/bin/octopus-escritorio ] && [ -f $T/app/octopus.desktop ] && [ -f $T/root/Desktop/octopus.desktop ]; echo $?) "deja el comando y los íconos"
  ok $(grep -q python3-openpyxl $T/apt && [ -x $PREFIX/bin/octopus ] && sh -n $PREFIX/bin/octopus; echo $?) "instala las piezas de Excel y deja el comando corto octopus"
  printf '#!/bin/sh\n' > $T/falso/xfce4-session; cp $T/falso/xfce4-session $T/falso/termux-x11; chmod +x $T/falso/*; : > $T/apt; PATH=$T/falso:$PATH bash $D/instalar-en-termux.sh > $T/sal2 2>&1; ok $([ $? = 0 ] && ! grep -q "xfce4\|upgrade" $T/apt && grep -q "solo actualizo OCTOPUS" $T/sal2; echo $?) "la segunda vez solo actualiza OCTOPUS"
  (cd $T/opt/octopus; OCTO_BANCO_DIR=$T/w python3 octo-banco.py --web --sin-navegador > $T/web 2>&1 & p=$!; sleep 3; curl -s http://127.0.0.1:7080/ | grep -q OCTOPUS; e=$?; kill $p; exit $e); ok $? "y OCTOPUS abre desde ahí"
done
[ $F = 0 ] && echo "TODO OK"; exit $F
