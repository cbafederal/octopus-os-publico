#!/bin/sh
# Deja las tres versiones en la rama iso de GitHub, sin historia: cada vez reemplaza a la anterior. La ISO va en trozos (una rama no admite archivos de más de 100 MB);
# el flujo "Publicar OCTOPUS" (.github/workflows/publicar.yml, lo larga Nicolás con un botón) la junta, la comprueba y publica las tres enteras en Releases.
# Con RAMA=iso-0.24 va a otra rama y no toca iso. Si una versión es solo para la PC, WINDOWS y CELULAR van con "-". Las ramas que ofrece el botón están en publicar.yml.
# Uso: subir-descargas.sh VERSION ISO WINDOWS.zip CELULAR.apk NOVEDADES.md CARPETA_NUEVA
set -eu; RAIZ=$(cd "$(dirname "$0")/../.." && pwd)
V=$1; ISO=$(realpath "$2"); WIN=$3; CEL=$4; RAMA=${RAMA:-iso}; [ "$WIN" = - ] || WIN=$(realpath "$WIN"); [ "$CEL" = - ] || CEL=$(realpath "$CEL"); NOV=$(realpath "$5"); D=$6; C=$(git -C "$(dirname "$0")" rev-parse HEAD); mkdir "$D"; cd "$D"; N=OCTOPUS-PC-$V; W=OCTOPUS-WINDOWS-$V.zip; A=OCTOPUS-CELULAR-$V.apk
cp "$RAIZ/phase0/tools/sumar-cerebro.sh" .; cp "$RAIZ/phase0/infer/cerebros.txt" .      # con esto el flujo mete el cerebro en la ISO
URL=${URL:-https://github.com/cbafederal/octopus-os}
split -b 94371840 -d -a 2 --additional-suffix=.bin "$ISO" $N-trozo; [ "$WIN" = - ] && W= || cp "$WIN" "$W"; [ "$CEL" = - ] && A= || cp "$CEL" "$A"; cp "$NOV" NOVEDADES.md; echo "$V" > VERSION.txt; echo "$C" > COMMIT.txt
H=$(sha256sum < "$ISO" | cut -c1-64); [ "$(cat $N-trozo*.bin | sha256sum | cut -c1-64)" = "$H" ]
{ echo "$H  $N.iso"; for f in $W $A; do sha256sum "$f"; done; } > SHA256SUMS.txt
cat > README.md <<R
# OCTOPUS $V: materiales para publicar

Esta rama es el depósito. Para bajar las versiones **enteras**, andá a [Releases](../../releases). Si la $V todavía no está ahí:

1. En GitHub, pestaña **Actions**.
2. A la izquierda, **Publicar OCTOPUS**.
3. A la derecha, **Run workflow**. En **Use workflow from** elegí la rama \`main\` y en **Qué versión publicar** elegí \`$RAMA\`. Después apretá el botón verde **Run workflow**.
4. Tarda unos 15 minutos: GitHub baja el cerebro (1,1 GB, de Hugging Face), compara su huella y lo mete adentro de la ISO. Cuando quede con el tilde verde, está todo en **Releases**.

La ISO de esta rama no trae el cerebro: con ella hay que escribir «bajar cerebro» una vez, con internet.

\`\`\`
$(cat SHA256SUMS.txt)
\`\`\`
R
printf '* -text\n*.bin binary\n*.apk binary\n*.zip binary\n' > .gitattributes
git init -q -b "$RAMA"; git config core.compression 0; git config pack.window 0; git remote add origin "$URL"
subir() { git commit -qm "$1"; i=0; until git push -q ${2:-} origin "$RAMA" 2>/dev/null; do i=$((i+1)); [ $i -lt 5 ] || { echo "no pude subir: $1"; exit 1; }; sleep 5; done; echo "subido: $1"; }
git add .gitattributes README.md *.txt NOVEDADES.md sumar-cerebro.sh $W $A; subir "OCTOPUS $V: instrucciones" --force
for f in $N-trozo*.bin; do git add "$f"; subir "$f"; done
