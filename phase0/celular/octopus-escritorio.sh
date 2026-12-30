#!/data/data/com.termux/files/usr/bin/bash
# Arranca el escritorio Linux (XFCE) en Termux:X11, con OCTOPUS adentro.
# Abrí primero la app Termux:X11, después acá escribí:  octopus-escritorio
set -e
pkill -f "termux.x11" 2>/dev/null || true
export DISPLAY=:0

# sonido para el navegador/OCTOPUS
pulseaudio --start --exit-idle-time=-1 2>/dev/null || true
pacmd load-module module-native-protocol-tcp auth-ip-acl=127.0.0.1 auth-anonymous=1 2>/dev/null || true

# servidor gráfico
termux-x11 :0 >/dev/null 2>&1 &
sleep 2

echo "Abriendo el escritorio… (si la pantalla queda negra, tocá la app Termux:X11)"
proot-distro login debian --shared-tmp --bind /dev/null:/proc/sys/kernel/cap_last_cap -- \
  bash -lc 'export DISPLAY=:0 PULSE_SERVER=127.0.0.1 XDG_RUNTIME_DIR=/tmp; dbus-launch --exit-with-session xfce4-session'
