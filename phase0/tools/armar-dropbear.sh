#!/bin/sh
# Compila dropbear (servidor SSH chico) estático con musl, recortado para OCTOPUS: solo llave pública,
# sin contraseñas, sin túneles, sin sftp. Deja un único binario dropbearmulti (dropbear + dropbearkey).
# Requiere: git, musl-tools, make. Uso: tools/armar-dropbear.sh DESTINO   (ej. out64/dropbearmulti)
set -eu
DEST=${1:?uso: armar-dropbear.sh DESTINO}
TAG=${DROPBEAR_TAG:-DROPBEAR_2026.95}
SRC=${DROPBEAR_SRC:-/tmp/octo-dropbear-$TAG}
if [ ! -x "$SRC/dropbearmulti" ]; then
    rm -rf "$SRC"
    git -c advice.detachedHead=false clone -q --depth 1 -b "$TAG" https://github.com/mkj/dropbear "$SRC"
    cat > "$SRC/localoptions.h" <<'OPC'
/* OCTOPUS OS: solo llave pública, sin contraseñas, sin túneles, sin sftp. */
#define DROPBEAR_SVR_PASSWORD_AUTH 0
#define DROPBEAR_SVR_LOCALTCPFWD 0
#define DROPBEAR_SVR_REMOTETCPFWD 0
#define DROPBEAR_SVR_LOCALSTREAMFWD 0
#define DROPBEAR_SVR_REMOTESTREAMFWD 0
#define DROPBEAR_SVR_AGENTFWD 0
#define DROPBEAR_X11FWD 0
#define DROPBEAR_SFTPSERVER 0
#define DO_MOTD 0
#define DROPBEAR_SK_KEYS 0
#define DEFAULT_PATH "/octopus/bin"
OPC
    ( cd "$SRC" && CC=musl-gcc ./configure -q --enable-static --disable-zlib --disable-lastlog --disable-utmp --disable-utmpx \
        --disable-wtmp --disable-wtmpx --disable-pututline --disable-pututxline --disable-syslog >/dev/null \
      && make -s -j"$(nproc)" PROGRAMS="dropbear dropbearkey" MULTI=1 STATIC=1 >/dev/null 2>&1 && strip dropbearmulti )
fi
cp "$SRC/dropbearmulti" "$DEST"
