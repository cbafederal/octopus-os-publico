#!/bin/sh
# Mira solo lo que agrega un pull request respecto de BASE. No corre nada del aporte. Uso: tools/control-aporte.sh BASE
B=${1:?falta el commit de base}; mal=0; no() { echo "✗ $1"; mal=1; }
L=$(git -c core.quotePath=false diff --name-only --diff-filter=ACMR "$B...HEAD")
IFS='
'
for f in $L; do
    case "$f" in *.key|*.pem|*.p12|*.pfx|*.jks|*.env|*id_rsa*|*id_ed25519*|*.octopus-firma*|*hp.txt) no "$f: parece una llave o una configuración con claves";; esac
    case "$f" in .github/*|tools/control-aporte.sh|LICENSE|AUTORIA.md|MARCA.md|CLA.md) no "$f: ese archivo solo lo cambia Nicolás";; *octo-laminas.png|*brazos-pulpo.webp|*octo-mascota*) no "$f: el dibujo del pulpo no se cambia";; esac
    [ -f "$f" ] && [ "$(wc -c < "$f")" -gt 2000000 ] && no "$f: pesa más de 2 MB"
    [ -f "$f" ] && [ ! -L "$f" ] && head -c 4 "$f" | od -An -tx1 | grep -qE "7f 45 4c 46|4d 5a|50 4b 03 04" && no "$f: es un programa o un comprimido; mandá el código fuente"
    [ -L "$f" ] && no "$f: es un enlace"
done
if git diff "$B...HEAD" | grep -aE '^\+' | grep -aqE 'gsk_[A-Za-z0-9]{20,}|sk-ant-[A-Za-z0-9_-]{20,}|sk-(proj-)?[A-Za-z0-9]{32,}|gh[pousr]_[A-Za-z0-9]{30,}|github_pat_[A-Za-z0-9_]{30,}|AIza[0-9A-Za-z_-]{35}|AKIA[0-9A-Z]{16}|BEGIN ([A-Z]+ )?PRIVATE KEY'; then no "hay algo que parece una clave. Sacala y cambiala: ya quedó a la vista"; fi
[ $mal = 0 ] && echo "✓ Sin claves ni archivos prohibidos. Falta la revisión de una persona."; exit $mal
