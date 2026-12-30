#!/data/data/com.termux/files/usr/bin/bash
# OCTOPUS CELULAR — paso 1: se ejecuta DENTRO de Termux (no en Debian).
# Deja listo el escritorio Linux (Debian + XFCE por Termux:X11) con OCTOPUS como app.
# Uso:  bash instalar-en-termux.sh
set -e
msg() { printf '\n\033[1;36m== %s\033[0m\n' "$1"; }

[ -n "$TERMUX_VERSION" ] || { echo "Esto va DENTRO de Termux, no en Debian ni en una PC."; exit 1; }

termux-setup-storage || true          # para leer el banco desde Descargas
if command -v proot-distro >/dev/null && command -v termux-x11 >/dev/null; then
  echo "Termux ya tiene lo que hace falta, sigo."
else
msg "Actualizando Termux"
yes | pkg update || true
yes | pkg upgrade || true
msg "Instalando X11, sonido y el motor de Linux (proot)"
yes | pkg install x11-repo
yes | pkg install termux-x11-nightly pulseaudio proot-distro wget
fi
pkill -f octo-banco.py 2>/dev/null || true      # si OCTOPUS estaba abierto, se cierra para cambiarlo

msg "Instalando Debian (una vez; ocupa ~1,5 GB)"
proot-distro install debian || echo "Debian ya estaba instalado, sigo."
proot-distro login debian -- true || { echo "Debian no quedó bien instalado. Fijate que haya internet y 3 GB libres, y corré esto de nuevo."; exit 1; }

msg "Copiando el preparador adentro de Debian"
# por la carpeta temporal compartida: dónde guarda proot-distro el sistema cambia según la versión (installed-rootfs → containers/…/rootfs)
AQUI=$(cd "$(dirname "$0")" && pwd); PASO=$PREFIX/tmp/octopus; mkdir -p "$PASO"
cp "$AQUI/preparar-debian.sh" "$PASO/"
for z in "$AQUI/octo-banco.zip" /sdcard/Download/OCTOPUS/octo-banco.zip /sdcard/Download/octo-banco.zip "$HOME/storage/downloads/octo-banco.zip"; do
  [ -f "$z" ] && cp "$z" "$PASO/octo-banco.zip" && echo "OCTOPUS tomado de $z" && break
done

msg "Preparando el escritorio y OCTOPUS adentro de Debian (baja bastante: usá Wi-Fi)"
proot-distro login debian --shared-tmp -- bash -c 'cp /tmp/octopus/* /root/ && bash /root/preparar-debian.sh "$1"' octopus "${OCTOPUS_REPO_URL:-}"
rm -f "$PASO/preparar-debian.sh" "$PASO/octo-banco.zip"; rmdir "$PASO" 2>/dev/null || true

msg "Instalando el lanzador del escritorio"
cp "$(dirname "$0")/octopus-escritorio.sh" "$PREFIX/bin/octopus-escritorio"
chmod +x "$PREFIX/bin/octopus-escritorio"
# OCTOPUS solo, en el navegador del teléfono: más liviano que el escritorio entero
cat > "$PREFIX/bin/octopus" <<'O'
#!/data/data/com.termux/files/usr/bin/bash
pkill -f octo-banco.py 2>/dev/null || true
(sleep 5; termux-open-url http://127.0.0.1:7080) &
echo "Abriendo OCTOPUS en el navegador (http://127.0.0.1:7080). No cierres Termux mientras lo uses."
exec proot-distro login debian -- /usr/local/bin/octopus --sin-navegador
O
chmod +x "$PREFIX/bin/octopus"

cat <<'FIN'

========================================================
 LISTO. Para usar OCTOPUS en el navegador del celu:   octopus

 Para entrar al escritorio Linux completo:
   1) Abrí la app  Termux:X11  (la que bajaste aparte).
   2) Volvé a Termux y escribí:   octopus-escritorio
 En el escritorio vas a ver el ícono de OCTOPUS.
 Para apagarlo: cerrá la ventana de Termux:X11.
========================================================
FIN
