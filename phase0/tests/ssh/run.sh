#!/bin/sh
# Prueba la puerta SSH (octo-ssh + dropbear + octo-mcp puente) en la PC de desarrollo, como root, sin tocar el sistema:
# corre en un espacio de montajes propio con /etc/passwd, /etc/group, /etc/shells y /run/octopus de prueba.
# Requiere: musl-tools (para dropbear), openssh-client (ssh, ssh-keygen), python3, util-linux (unshare).
set -eu
cd "$(dirname "$0")/../.."
T=/tmp/octo-ssh-prueba; rm -rf $T; mkdir -p $T/bin $T/datos $T/raiz $T/etc
gcc -O2 -Wall -Wno-format-truncation -o $T/bin/octo-mcp mcp/octo-mcp.c agent/cJSON.c common/acciones.c
gcc -O2 -Wall -Wno-format-truncation -o $T/bin/octo-ssh ssh/octo-ssh.c common/acciones.c
[ -x /tmp/dropbearmulti ] || tools/armar-dropbear.sh /tmp/dropbearmulti
cp /tmp/dropbearmulti $T/bin/
# usuarios de prueba: el shell de "octopus" es octo-mcp (como en la imagen)
grep -v '^octopus:' /etc/passwd > $T/etc/passwd; echo "octopus:*:4242:4242:IA por SSH:/run/octopus/ssh:$T/bin/octo-mcp" >> $T/etc/passwd
grep -v '^octopus:' /etc/group > $T/etc/group;   echo "octopus:x:4242:" >> $T/etc/group
printf '%s\n' "$T/bin/octo-mcp" > $T/etc/shells
ssh-keygen -q -t ed25519 -N '' -C 'claude-desktop' -f $T/llave
ssh-keygen -q -t ed25519 -N '' -C 'intruso' -f $T/otra
cp $T/llave.pub $T/raiz/mi_llave.pub      # como si el dueño la copiara al pendrive desde Windows
exec unshare -m sh -c "
  mount --make-rprivate /
  for f in passwd group shells; do mount --bind $T/etc/\$f /etc/\$f; done
  mkdir -p /run/octopus && mount -t tmpfs -o mode=0755 tmpfs /run/octopus
  python3 tests/ssh/prueba_ssh.py $T || exit 1
"
