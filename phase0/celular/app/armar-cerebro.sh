#!/bin/sh
# Compila el motor que piensa sin internet (llama.cpp, MIT) para celulares, sin el NDK de Google: con zig (pip install ziglang), estático, así no depende de nada de Android
# y se puede probar en la PC con qemu-aarch64. Uso: armar-cerebro.sh CARPETA_DE_SALIDA   (unos 15 minutos con 2 núcleos)
# Salen: arm64-v8a/libcerebro.so (cualquier celular de 64 bits), arm64-v8a/libcerebro-rapido.so (los de 2018 en adelante, con "dotprod") y armeabi-v7a/libcerebro.so,
# que solo contesta «no»: así la app se sigue pudiendo instalar en los de 32 bits, sin cerebro local. Se llaman lib….so porque Android solo deja ejecutar eso.
set -eu
V=${LLAMA_VERSION:-v1.2.0}; COMMIT=7b923e60af99239b876f33c192b736623ab573cf; mkdir -p "$1"; SAL=$(realpath "$1"); T=${TRABAJO:-$(mktemp -d)}; mkdir -p "$T"
[ -d "$T/llama/.git" ] || git clone -q --depth 1 --branch "$V" https://github.com/ggml-org/llama.cpp "$T/llama"
[ "$(git -C "$T/llama" rev-parse HEAD)" = "$COMMIT" ] || { echo "llama.cpp $V no es el que se probó ($COMMIT)"; exit 1; }
for x in "cc cc -target aarch64-linux-musl" "cxx c++ -target aarch64-linux-musl" "ar ar" "ranlib ranlib"; do set -- $x; n=$1; shift; printf '#!/bin/sh\nexec python3 -I -m ziglang %s "$@"\n' "$*" > "$T/z$n"; chmod +x "$T/z$n"; done
armar() {                                                              # NOMBRE ARQUITECTURA
    cmake -S "$T/llama" -B "$T/$1" -G Ninja -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=aarch64 -DCMAKE_C_COMPILER="$T/zcc" -DCMAKE_CXX_COMPILER="$T/zcxx" -DCMAKE_AR="$T/zar" -DCMAKE_RANLIB="$T/zranlib" \
        -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXE_LINKER_FLAGS="-static -s -Wl,-z,max-page-size=16384" -DBUILD_SHARED_LIBS=OFF -DGGML_NATIVE=OFF -DGGML_OPENMP=OFF -DGGML_LLAMAFILE=ON -DCMAKE_C_FLAGS="-mcpu=$2" -DCMAKE_CXX_FLAGS="-mcpu=$2" \
        -DLLAMA_BUILD_TESTS=OFF -DLLAMA_BUILD_EXAMPLES=OFF -DLLAMA_BUILD_APP=OFF -DLLAMA_BUILD_UI=OFF -DLLAMA_USE_PREBUILT_UI=OFF -DLLAMA_OPENSSL=OFF -DLLAMA_BUILD_IS_DEV=OFF > "$T/$1.log" 2>&1 || { tail -20 "$T/$1.log"; exit 1; }
    cmake --build "$T/$1" --target llama-server >> "$T/$1.log" 2>&1 || { grep -m5 -A5 'error' "$T/$1.log"; exit 1; }
}
armar base generic; armar rapido generic+v8_2a+dotprod+fullfp16
mkdir -p "$SAL/arm64-v8a" "$SAL/armeabi-v7a"
cp "$T/base/bin/llama-server" "$SAL/arm64-v8a/libcerebro.so"; cp "$T/rapido/bin/llama-server" "$SAL/arm64-v8a/libcerebro-rapido.so"
echo 'int main(void){return 1;}' > "$T/no.c"; python3 -I -m ziglang cc -target arm-linux-musleabihf -static -s -O2 -o "$SAL/armeabi-v7a/libcerebro.so" "$T/no.c"
ls -la "$SAL"/*; (cd "$SAL" && sha256sum */*)
