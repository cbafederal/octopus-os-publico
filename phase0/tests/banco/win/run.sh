#!/bin/sh
# Banco con Windows simulado: octo_win directo + flujo del agente con IA de guion. Uso: sh tests/banco/win/run.sh
set -e
cd "$(dirname "$0")"; B=../../../banco; T=$(mktemp -d); P=18097
python3 prueba.py $B
python3 - "$T" <<'PY'
import json, sys; json.dump({"servicios": {"Spooler": {"estado": "Stopped", "inicio": "Manual"}}, "adaptadores": {}, "dispositivos": {},
  "brillo": 50, "volumen": 30, "mudo": "no", "ssid": "Casa", "perfiles": ["Casa"], "winget": {}, "plan": "x", "tiempos": {}}, open(sys.argv[1] + "/estado.json", "w"))
PY
mkdir -p $T/OCTOPUS && printf 'llama_url=http://127.0.0.1:%s\n' $P > $T/OCTOPUS/octopus.txt; : > $T/ia.log
python3 ../ia_falsa.py $P guion.json $T/ia.log & IA=$!; sleep 0.5
export OCTO_WIN=1 OCTO_WIN_ADMIN=1 OCTO_WIN_ESTADO=$T/estado.json OCTO_RED_PRUEBA=127.0.0.1/30 PATH="$(pwd):$PATH"
OCTO_BANCO_DIR=$T/OCTOPUS timeout 120 python3 $B/octo-banco.py --guion entradas.txt > $T/salida.txt; kill $IA
f=0; chk() { if grep -q -- "$1" "$2"; then echo "ok   $3"; else echo "MAL  $3"; f=1; fi; }
S=$T/salida.txt; R=$T/OCTOPUS/registro.log
chk "guardo cómo estaba" $S "la tarjeta de permiso explica cómo vuelve"
chk "windows.cambio	1 servicio iniciar Spooler ok" $R "cambio real hecho con permiso y verificado"
chk "rechazado	linux_cambiar format C: /q: PROHIBIDO: discos" $R "formatear rechazado antes de pedir permiso"
chk '"brillo": 50' $T/estado.json "sin permiso no se toca el brillo"
chk "Servicios automáticos\|falso: servicios" $S "el dueño mira con «windows …»"
chk "dueño.windows	servicio detener Spooler" $R "el dueño cambia con «windows …» y queda registrado"
chk "Deshice el cambio 2" $S "deshacer el último"
chk '"estado": "Running"' $T/estado.json "el servicio quedó como antes de mi cambio"
chk "windows.escaneo" $R "escaneo de la red propia registrado"
python3 - $B <<'PY' || f=1
import os, sys, importlib.util
os.environ["OCTO_BANCO_DIR"] = os.environ.get("TMPDIR", "/tmp") + "/octo_win_prompt"
sp = importlib.util.spec_from_file_location("banco", sys.argv[1] + "/octo-banco.py"); b = importlib.util.module_from_spec(sp); sp.loader.exec_module(b)
b.preparar(); txt = b._formato_c(b.BRAIN.fmt_plan, "eq", b.BRAIN.catalogo_texto())
ok = "Windows real" in txt and "apk" not in txt and "winget instalar ID" in txt and "{SERV}" not in txt
print(("ok   " if ok else "MAL  ") + "el planificador recibe las reglas y comandos de Windows (no los de Linux)"); sys.exit(0 if ok else 1)
PY
[ $f = 0 ] && echo "TODO OK (agente en Windows)" || { echo "HAY FALLAS (salida en $S)"; exit 1; }
# la segunda orden le llega a la IA con la charla anterior
python3 - $B <<'PY' || exit 1
import os, sys, tempfile, importlib.util
os.environ["OCTO_BANCO_DIR"] = tempfile.mkdtemp()
sp = importlib.util.spec_from_file_location("bh", sys.argv[1] + "/octo-banco.py"); b = importlib.util.module_from_spec(sp); sp.loader.exec_module(b)
b.preparar(); b.historial_agregar("escaneá mi red", "Encontré 3 equipos: 192.168.1.1 router, 192.168.1.20, 192.168.1.33")
visto = {}
class IAF:
    def paciente(self, sis, usr, *a): visto["usr"] = usr; return {"entendi": "", "pasos": []}
ag = b.Agente(IAF(), lambda t: "no"); ag.planificar("y el segundo qué puertos tiene?")
ok = "Charla reciente" in visto["usr"] and "192.168.1.20" in visto["usr"] and visto["usr"].rstrip().endswith("y el segundo qué puertos tiene?")
print(("ok   " if ok else "MAL  ") + "la IA recibe la charla reciente con la orden nueva"); sys.exit(0 if ok else 1)
PY
echo "TODO OK (charla)"
