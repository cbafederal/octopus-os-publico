#!/bin/bash
# OCTOPUS CELULAR — paso 2: se ejecuta DENTRO de Debian (lo llama instalar-en-termux.sh).
# Instala el escritorio XFCE, deja OCTOPUS como app con su ícono y un lanzador del banco.
set -e
REPO_URL="$1"
msg() { printf '\n\033[1;36m== %s\033[0m\n' "$1"; }
export DEBIAN_FRONTEND=noninteractive

PIEZAS="python3-openpyxl python3-docx python3-pypdf python3-pil python3-bs4 python3-lxml python3-dateutil"
if command -v xfce4-session >/dev/null && command -v firefox-esr >/dev/null; then
    echo "El escritorio ya está: solo actualizo OCTOPUS."
    dpkg -s $PIEZAS >/dev/null 2>&1 || apt-get update || true
else
msg "Actualizando Debian"
apt-get update
apt-get -y upgrade || true

msg "Escritorio XFCE, navegador, Python y herramientas"
apt-get -y install xfce4 xfce4-terminal dbus-x11 xterm \
    python3 python3-pip python3-venv git wget curl unzip nano \
    firefox-esr || apt-get -y install xfce4 xfce4-terminal dbus-x11 python3 git wget unzip
fi

msg "Piezas para hacer Excel, Word y PDF"
for p in $PIEZAS; do dpkg -s $p >/dev/null 2>&1 || apt-get -y install $p || echo "OJO: $p no entró; OCTOPUS la busca solo cuando la necesite."; done

msg "Instalando el banco de OCTOPUS en /opt/octopus"
mkdir -p /opt
if [ -f /root/octo-banco.zip ]; then
    rm -rf /opt/octopus && unzip -q /root/octo-banco.zip -d /opt
    # el ZIP trae la carpeta octo-banco/
    [ -d /opt/octo-banco ] && mv /opt/octo-banco /opt/octopus
elif [ -n "$REPO_URL" ]; then
    rm -rf /opt/octopus && git clone --depth 1 "$REPO_URL" /opt/octopus
else
    echo "OJO: no encontré el banco. Dejá octo-banco.zip en Descargas y reinstalá,"
    echo "     o corré con OCTOPUS_REPO_URL=https://tu-repo  antes del instalador."
    mkdir -p /opt/octopus
fi
BANCO=/opt/octopus/octo-banco.py
[ -f "$BANCO" ] || BANCO=$(find /opt/octopus -name octo-banco.py 2>/dev/null | head -1)

msg "Creando el comando  octopus  (abre el banco en el navegador)"
BDIR=$(dirname "${BANCO:-/opt/octopus/octo-banco.py}")
cat > /usr/local/bin/octopus <<EOF
#!/bin/bash
# Arranca OCTOPUS en modo pantalla (web local) y lo abre en el navegador.
cd "$BDIR"
export OCTO_BANCO_DIR="\$HOME/OCTOPUS"
for n in firefox-esr firefox; do command -v \$n >/dev/null && export BROWSER=\$n && break; done      # Chromium no abre como root
python3 octo-banco.py --web "\$@"
EOF
chmod +x /usr/local/bin/octopus

cat > /usr/local/bin/octopus-consola <<EOF
#!/bin/bash
cd "$BDIR"
export OCTO_BANCO_DIR="\$HOME/OCTOPUS"
exec python3 octo-banco.py
EOF
chmod +x /usr/local/bin/octopus-consola

msg "Poniendo el ícono de OCTOPUS en el menú y el escritorio"
mkdir -p /usr/share/applications /root/Desktop
cat > /usr/share/applications/octopus.desktop <<'EOF'
[Desktop Entry]
Type=Application
Name=OCTOPUS
Comment=IA local de OCTOPUS
Exec=octopus
Terminal=false
Icon=utilities-terminal
Categories=Development;Utility;
EOF
cat > /usr/share/applications/octopus-consola.desktop <<'EOF'
[Desktop Entry]
Type=Application
Name=OCTOPUS (consola)
Exec=xfce4-terminal -e octopus-consola
Terminal=false
Icon=utilities-terminal
Categories=Development;
EOF
cp /usr/share/applications/octopus*.desktop /root/Desktop/ 2>/dev/null || true
chmod +x /root/Desktop/*.desktop 2>/dev/null || true

echo "octopus listo en /opt/octopus (banco: ${BANCO:-no encontrado})"
