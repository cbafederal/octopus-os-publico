#!/bin/sh
# Arma OCTOPUS-CELULAR-VERSION.apk sin Gradle ni Android Studio. Uso: armar-apk.sh SALIDA.apk
# Requiere (apt): aapt apksigner zipalign dalvik-exchange libandroid-23-java, un JDK, python3 con cairosvg y pillow, y una letra Inter (INTER=ruta).
# El motor que piensa sin internet lo compila armar-cerebro.sh: MOTOR=carpeta donde lo dejó (por defecto ~/.octopus-motor).
# La firma es la misma de la ISO (~/.octopus-firma, nunca al repo): si cambia, Android no deja actualizar encima.
set -eu
SAL=$(realpath -m "$1"); cd "$(dirname "$0")"; F=${OCTO_FIRMA:-$HOME/.octopus-firma}; V=0.23.0; NUM=2300; SDK=/usr/lib/android-sdk/platforms/android-23/android.jar; T=$(mktemp -d); MOTOR=$(realpath "${MOTOR:-$HOME/.octopus-motor}"); [ -f "$MOTOR/arm64-v8a/libcerebro.so" ] || { echo "falta el motor: armar-cerebro.sh $MOTOR"; exit 1; }; [ -f "$MOTOR/arm64-v8a/libbiblioteca.so" ] || { echo "falta el buscador: biblioteca/armar.sh"; exit 1; }
E=../../alpine/escritorio; mkdir -p "$T/clases" "$T/res" "$T/assets/web" "$T/assets/linux"; cp -r res/. "$T/res/"; cp web/* "$T/assets/web/"
cp ../../bases/bases.js ../../bases/excel.js ../../aprende/cuentas.js ../../banco/octo-fotos.js ../../banco/octo-vivo.js ../../banco/mascota.svg ../../banco/logo.svg "$T/assets/web/"; cp "${INTER:-/tmp/chroot-esc/usr/share/fonts/inter/InterVariable.ttf}" "$T/assets/web/inter.ttf"
cp ../../infer/cerebros.txt ../../biblioteca/python-es.zim "$T/assets/"
cp ../instalar-en-termux.sh ../preparar-debian.sh ../octopus-escritorio.sh "$T/assets/linux/"; ZIM_ARM="$MOTOR/arm64-v8a/libbiblioteca.so" ZIM_WIN="$MOTOR/arm64-v8a/libbiblioteca.so" sh ../../banco/armar-zip.sh "$T/assets/linux" >/dev/null
python3 $E/arte/armar-fondos.py "$T"
python3 - "$T" <<'PY'
import os, sys, io, cairosvg
from PIL import Image
t = sys.argv[1]
for a, b in (("atardecer", "dia"), ("noche", "noche")):            # recorte vertical, con el sol o la luna adentro
    im = Image.open(f"{t}/fondo-{a}.png"); im.crop((1080, 0, 1620, 1080)).save(f"{t}/assets/web/{b}.jpg", quality=86, optimize=True, progressive=True)
for d, n in (("xhdpi", 96), ("xxhdpi", 144)):
    os.makedirs(f"{t}/res/mipmap-{d}", exist_ok=True)
    fondo = Image.open("../../alpine/escritorio/arte/octo-laminas.png").crop((502, 352, 645, 495)).resize((n, n), Image.LANCZOS)          # la cara de OCTO, a sangre
    fondo.convert("RGB").save(f"{t}/res/mipmap-{d}/icono.png")
PY
javac -nowarn -source 8 -target 8 -bootclasspath $SDK -d "$T/clases" src/ar/octopus/celular/*.java 2>&1 | grep -vE "Picked up|warning|Note:" || true
dalvik-exchange --dex --min-sdk-version=26 --output="$T/classes.dex" "$T/clases" 2>&1 | grep -v "Picked up" || true
aapt package -f -0 zim -M AndroidManifest.xml -S "$T/res" -A "$T/assets" -I $SDK --min-sdk-version 26 --target-sdk-version 34 --version-code $NUM --version-name $V -F "$T/sin.apk"
cp -r "$MOTOR" "$T/lib"; (cd "$T" && aapt add sin.apk classes.dex lib/*/*.so >/dev/null); zipalign -f 4 "$T/sin.apk" "$T/lista.apk"
openssl pkcs8 -topk8 -nocrypt -in "$F/octopus.key" -outform DER -out "$T/llave.pk8"
apksigner sign --key "$T/llave.pk8" --cert "$F/octopus.crt" --out "$SAL" "$T/lista.apk" 2>&1 | grep -v "Picked up" || true
rm -f "$T/llave.pk8" "$SAL.idsig"; apksigner verify --min-sdk-version 26 "$SAL" 2>&1 | grep -v "Picked up" || true; ls -la "$SAL"
