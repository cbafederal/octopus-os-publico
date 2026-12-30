#!/bin/sh
# Compila octo-zim para PC (Linux estático, sirve en Alpine), Windows y celular, con zig (pip install ziglang) y zstd 1.5.7. Uso: armar.sh CARPETA_DE_SALIDA
set -eu; mkdir -p "$1"; S=$(realpath "$1"); cd "$(dirname "$0")"; T=${TRABAJO:-$(mktemp -d)}; mkdir -p "$T"
[ -d "$T/zstd" ] || git clone -q --depth 1 --branch v1.5.7 https://github.com/facebook/zstd "$T/zstd"
[ "$(git -C "$T/zstd" rev-parse HEAD)" = "$(git -C "$T/zstd" rev-parse v1.5.7^{commit})" ]
F="octo-zim.c $T/zstd/lib/common/*.c $T/zstd/lib/decompress/*.c -I$T/zstd/lib -DZSTD_DISABLE_ASM -O2 -s -w"
arma() { python3 -I -m ziglang cc -target $1 $F $3 -o "$S/$2"; }
arma x86_64-linux-musl octo-zim "-static -mcpu=x86_64"; arma x86_64-windows-gnu octo-zim.exe "-mcpu=x86_64"
arma aarch64-linux-musl octo-zim-arm64 "-static -Wl,-z,max-page-size=16384"; arma arm-linux-musleabihf octo-zim-arm32 "-static"
M=${MOTOR:-$HOME/.octopus-motor}; mkdir -p "$M/arm64-v8a" "$M/armeabi-v7a"; cp "$S/octo-zim-arm64" "$M/arm64-v8a/libbiblioteca.so"; cp "$S/octo-zim-arm32" "$M/armeabi-v7a/libbiblioteca.so"     # para el APK
rm -f "$S"/*.pdb; ls -la "$S"
