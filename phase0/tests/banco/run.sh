#!/bin/sh
# Pruebas de octo-banco con IA de guion (local y Groq simulados) y de la jaula. Uso: sh tests/banco/run.sh
set -e
cd "$(dirname "$0")"; B=../../banco/octo-banco.py; T=$(mktemp -d); P=18099
mkdir -p $T/OCTOPUS && printf 'ia_clave=gsk_prueba\nllama_url=http://127.0.0.1:%s\nia_url=http://127.0.0.1:%s/groq\n' $P $P > $T/OCTOPUS/octopus.txt
: > $T/ia.log
python3 ia_falsa.py $P guion.json $T/ia.log & IA=$!; sleep 0.5
OCTO_BANCO_DIR=$T/OCTOPUS timeout 120 python3 $B --guion entradas.txt > $T/salida.txt
kill $IA; python3 ia_falsa.py $P guion_groq.json $T/ia.log & IA=$!; sleep 0.5
OCTO_BANCO_DIR=$T/OCTOPUS timeout 60 python3 $B --guion entradas_groq.txt >> $T/salida.txt; kill $IA
f=0; chk() { if grep -q -- "$1" "$2"; then echo "ok   $3"; else echo "MAL  $3"; f=1; fi; }
S=$T/salida.txt; R=$T/OCTOPUS/registro.log
chk "Tenés RAM de sobra" $S "orden libre (ver_memoria)"
chk "agente.rechazado	apagar" $R "prohibido rechazado y registrado"
chk "comprar cables" $T/OCTOPUS/notas.txt "acción real dentro de OCTOPUS (nota)"
chk "rfkill unblock wifi" $T/OCTOPUS/cambios_simulados.json "linux_cambiar con permiso, simulado"
chk "Total: \$ 18.150,00" $S "crear, probar y guardar programa"
chk "ejemplos_fallan" $R "el ejemplo del dueño rechazó la versión mala"
chk "18.150,00" $T/OCTOPUS/biblioteca/sumar_iva/ejemplos.json "ejemplo guardado"
chk "Neto:" $T/OCTOPUS/biblioteca/sumar_iva/programa.py "mejora guardada"
chk "version=2" $T/OCTOPUS/biblioteca/sumar_iva/tentaculo.manifest "versión 2 en el manifiesto"
chk "groq plan" $T/ia.log "camino Groq (esquema en el prompt + clave)"
chk "Memoria OK (groq)" $S "respuesta por Groq"
chk "local prog" $T/ia.log "camino llama-server (esquema forzado)"
OCTO_BANCO_DIR=$T/OCTOPUS python3 jaula.py $B ../../py/octo_ar.py || f=1
[ $f = 0 ] && echo "TODO OK" || { echo "HAY FALLAS (salida en $S)"; exit 1; }
# pantalla web
python3 ia_falsa.py $P guion_web.json $T/ia.log & IA=$!; rm -rf $T/W; mkdir -p $T/W; cp $T/OCTOPUS/octopus.txt $T/W/
printf 'web_puerto=17080\n' > $T/W/config.txt
OCTO_BANCO_DIR=$T/W python3 $B --web --sin-navegador > $T/web.txt 2>&1 & W=$!; sleep 1
python3 web.py 17080 || f=1; kill $W $IA
[ $f = 0 ] && echo "TODO OK (con pantalla)" || { echo "HAY FALLAS EN LA PANTALLA"; exit 1; }
# código largo: plano, archivos en partes, revisión en dos pasadas
rm -rf $T/L; mkdir -p $T/L; cp $T/OCTOPUS/octopus.txt $T/L/; : > $T/il.log
python3 ia_falsa.py $P guion_largo.json $T/il.log & IA=$!; sleep 0.5
OCTO_BANCO_DIR=$T/L timeout 120 python3 $B --guion entradas_largo.txt > $T/largo.txt; kill $IA
S=$T/largo.txt; L=$T/L/biblioteca/presupuesto
tr '\n' ' ' < $T/il.log > $T/il1.txt; chk "local plano local parte local parte local lectura local arreglo local lectura local rev" $T/il1.txt "orden: plano → partes → lectura → corrección → lectura → revisor"
chk "precio() no suma el IVA" $T/L/registro.log "la pasada 1 (lectura) agarró el error antes de correr"
chk "Precio final: \$ 15.730,00" $S "las partes se importan dentro de la jaula"
chk "sumar_iva(venta, iva)" $L/partes/calculos.py "parte corregida y guardada"
chk "archivos=calculos.py" $L/tentaculo.manifest "manifiesto con las partes"
chk "OK  Costo: 10.000" $S "ejemplo del dueño en el programa largo"
chk "# --- calculos.py" $S "ver codigo muestra todas las partes"
chk "volví a la versión anterior" $S "versión anterior con partes"
[ -f $L/partes.anterior/calculos.py ] && echo "ok   la versión anterior guarda sus partes" || { echo "MAL  partes.anterior"; f=1; }
python3 ia_falsa.py $P guion_largo.json $T/il.log & IA=$!; rm -rf $T/WL; mkdir -p $T/WL; cp $T/OCTOPUS/octopus.txt $T/WL/; printf 'web_puerto=17082\n' > $T/WL/config.txt
OCTO_BANCO_DIR=$T/WL python3 $B --web --sin-navegador > $T/webl.txt 2>&1 & W=$!; sleep 1
python3 web_largo.py 17082 || f=1; kill $W $IA
[ $f = 0 ] && echo "TODO OK (con código largo)" || { echo "HAY FALLAS EN EL CÓDIGO LARGO"; exit 1; }
# Windows real (simulado en Linux) y copias de la IA
python3 vetado.py $B || exit 1
python3 hp.py $B || exit 1
python3 capacidades.py $B || exit 1
python3 sola.py $B || exit 1
python3 ventana.py $B || exit 1
python3 tabla.py || exit 1
python3 forma.py $B > /dev/null && echo "ok   forma de hablar (forma.py)" || { python3 forma.py $B; exit 1; }
python3 copia.py $B || exit 1
sh win/run.sh || exit 1
