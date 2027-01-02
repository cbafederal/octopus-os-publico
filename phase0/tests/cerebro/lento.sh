#!/bin/bash
# Visto en una PC vieja real: máquina lenta con «chico» y «coder-chico». Tiene que quedarse con chico, no sin cerebro. Uso: OCTO_INFER=... lento.sh (root, PC de desarrollo)
cd "$(dirname "$0")/../.."; T=/tmp/c19l; D=/run/octopus; rm -rf $T; mkdir -p $T/m $D /tmp/c19; rm -f $D/cerebros-medidos.txt $D/cerebro-elegido.txt $D/ia-local.txt $D/ia-cambiar
for m in qwen2.5-1.5b-instruct-q4_k_m qwen2.5-coder-1.5b-instruct-q4_k_m; do truncate -s 1066M $T/m/$m.gguf; done
printf 'cpu=Celeron lento\ncpu_64bits=si\nram_mb=3584\n' > $T/hw.txt; printf '#!/bin/sh\necho "MEDIDO 4.0 0.8"\n' > $T/ag; chmod +x $T/ag
OCTO_LLAMA=$PWD/tests/cerebro/llama_falso.py OCTO_MODELOS=$T/m OCTO_HW=$T/hw.txt OCTO_AGENT_BIN=$T/ag $OCTO_INFER iniciar & p=$!
sleep 14; cat $D/ia-local.txt; r=$(grep -c '^estado=lista' $D/ia-local.txt); kill $p; rm -f $D/cerebros-medidos.txt
[ "$r" = 1 ] && grep -q "modelo=.*qwen2.5-1.5b" $D/ia-local.txt && echo "TODO OK" || { echo MAL; exit 1; }
