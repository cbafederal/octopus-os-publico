#!/bin/sh
# Navegador de OCTOPUS con el Firefox de verdad de la ISO, sin pantalla. Uso (root): tests/navegador/run.sh [RAIZ] [CARPETA_DE_CAPTURAS]
set -eu
cd "$(dirname "$0")/../.."; R=${1:-out-alpine/base/raiz}; CAP=${2:-/tmp/octo-navegador}; T=$(mktemp -d); E=alpine/escritorio; mkdir -p "$CAP" "$T/s" "$T/w" "$T/r"
mount -t tmpfs tmpfs "$T/s"; mkdir "$T/s/s" "$T/s/w"; mount -t overlay overlay -o "lowerdir=$(realpath "$R"),upperdir=$T/s/s,workdir=$T/s/w" "$T/r"; Q=$T/r
fin() { for p in /proc/[0-9]*; do [ "$(readlink "$p/root" 2>/dev/null)" = "$Q" ] && kill -9 "${p#/proc/}" 2>/dev/null; done; sleep 1; umount -R "$Q" 2>/dev/null || umount -Rl "$Q"; umount "$T/s" 2>/dev/null || true; rmdir "$T/s" "$T/w" "$T/r" "$T" 2>/dev/null || true; }
trap fin EXIT
mount -t proc proc "$Q/proc"; mount -t tmpfs -o mode=755 dev "$Q/dev"; for d in null zero random urandom tty; do touch "$Q/dev/$d"; mount --bind "/dev/$d" "$Q/dev/$d"; done; mkdir "$Q/dev/shm"; mount -t tmpfs -o mode=1777 shm "$Q/dev/shm"
D=$Q/usr/share/octopus/navegador; mkdir -p "$D" "$Q/home/persona" "$Q/tmp"; chmod 1777 "$Q/tmp"; cp $E/navegador/user.js $E/navegador/userChrome.css $E/navegador/inicio.html "$D/"; install -m755 $E/navegador/octo-web "$Q/octopus/bin/octo-web"; cp banco/octo-fotos.js banco/octo-vivo.js "$Q/usr/share/octopus/panel/"
F=$Q/usr/lib/firefox; printf '// autoconfig\npref("general.config.filename", "octopus.cfg");\npref("general.config.obscure_value", 0);\npref("general.config.sandbox_enabled", false);\n' > "$F/defaults/pref/autoconfig.js"; { sed -n 1,2p "$F/octopus.cfg"; cat $E/navegador/octopus.js; } > "$T/s/cfg"; cp "$T/s/cfg" "$F/octopus.cfg"; cp alpine/policies.json "$F/distribution/policies.json"
printf '127.0.0.1 localhost sitio.test otro.test malo.test\n' > "$Q/etc/hosts"
echo 'nameserver 127.0.0.53' > "$Q/etc/resolv.conf"
grep -q '^persona:' "$Q/etc/passwd" || { echo 'persona:*:1002:1002:Persona:/home/persona:/bin/sh' >> "$Q/etc/passwd"; echo 'persona:x:1002:' >> "$Q/etc/group"; }; chown -R 1002:1002 "$Q/home/persona"
python3 tests/navegador/prueba.py "$Q" "$CAP"
