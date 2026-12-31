# corre adentro de OCTOPUS (tests/pendrives/qemu.sh): ver, usar, vaciar y sacar un pendrive; «Algo anda mal»; y sudo con una terminal de verdad (pty)
J=/run/octopus/brazos.json; r() { sed 's/^/R /'; }; PY() { R=/octopus/python; PYTHONHOME=$R/usr $R/lib64/ld-linux-x86-64.so.2 --library-path $R/lib/x86_64-linux-gnu $R/usr/bin/python3 "$@"; }
yo() { su -s /bin/sh persona -c "$1" 2>&1; }
dato() { PY -c "import json,sys; e=json.load(open('$J')); x=[p for p in e['pendrives'] if p['id']==sys.argv[1]]; print(x[0].get(sys.argv[2]) if x else 'NO_ESTA') if sys.argv[1]!='paso' else print(e['paso']['tipo'],'|',e['paso']['titulo'],'|',e['paso']['texto'])" "$1" "$2"; }
pedir() { mkdir -p /run/octopus/brazos-pedidos; echo "$1" > /run/octopus/p.n; mv /run/octopus/p.n /run/octopus/brazos-pedidos/$(date +%s)-t; }
hasta() { i=0; until eval "$1" || [ $i -gt ${2:-120} ]; do sleep 1; i=$((i+1)); done; }
hasta 'grep -q PENDRI /run/octopus/pendrives.txt 2>/dev/null || [ -s /run/octopus/pendrives.txt ]' 500
P=$(grep -v "^.*OCTODOS" /run/octopus/pendrives.txt | head -1 | cut -f1); echo "R lista: $(tr '\t\n' ' ;' < /run/octopus/pendrives.txt)"; echo "R arranque: $(cat /mnt/medio.dev)"
M=$(dato $P ruta); echo "R ruta: $M"; echo "R contenido: $(dato $P contenido)"; echo "R ve: $(yo "ls '$M'" | tr '\n' ' ')"; echo "R escribe: $(yo "echo hola > '$M/de-persona.txt' && cat '$M/de-persona.txt'")"
echo "R == usarlo de brazo"; pedir "{\"accion\":\"cargar\",\"disco\":\"$P\",\"id\":\"\",\"brazo\":0}"; hasta '[ "$(dato $P estado)" = brazo ]' 60; sleep 6
echo "R estado: $(dato $P estado) ficha: $(ls /run/octopus/brazos/$P/OCTOPUS | tr '\n' ' ') lee: $(yo "cat '$M/de-persona.txt'") escribe: $(yo "touch '$M/x' && echo si")"
echo "R == vaciar con otra huella"; pedir "{\"accion\":\"vaciar\",\"disco\":\"$P\",\"id\":\"0123456789abcdef\",\"brazo\":0}"; sleep 8; echo "R $(dato paso)"; hasta '[ "$(dato $P estado)" != vaciando ]'; echo "R sigue: $(ls /run/octopus/brazos/$P | tr '\n' ' ')"
sleep 26; echo "R == vaciar"; H=$(dato $P huella); echo "R huella $H, no_vacia: $(dato $P no_vacia)"; pedir "{\"accion\":\"vaciar\",\"disco\":\"$P\",\"id\":\"$H\",\"brazo\":0}"
i=0; v=; while [ $i -lt 240 ]; do n=$(dato paso); [ "$n" != "$v" ] && echo "R $n"; v=$n; case "$n" in hecho*|error*) break ;; esac; sleep 1; i=$((i+1)); done
hasta '[ -n "$(cut -f5 /run/octopus/pendrives.txt | head -1)" ]' 30; Q=$(head -1 /run/octopus/pendrives.txt | cut -f1); M=$(dato $Q ruta); echo "R quedó: $Q $(dato $Q estado) $(dato $Q contenido) $(lsblk -no FSTYPE,LABEL,SIZE /dev/$Q) libre=$(dato $Q libre_mb)"
echo "R escribe: $(yo "echo dos > '$M/dos.txt' && ls '$M'" | tr '\n' ' ')"
echo "R == hablando"; for q in "¿qué pendrives hay?" "formateá el pendrive" "sacá el pendrive"; do echo "R > $q"; octo-agent decir "$q" 2>&1 | r; done
echo "R montado: $(grep -c "/media/" /proc/mounts) fsck: $(fsck.vfat -n /dev/$Q >/dev/null 2>&1; echo $?) $(fsck.exfat -n /dev/$Q 2>&1 | tail -1)"
echo "R == nunca"; for d in $(basename $(cat /mnt/medio.dev)) sda; do echo "R $d: $(PY -c "import sys; sys.path.insert(0,'/octopus/bin'); import octo_brazos as B, octo_pendrives as P; b=B.Brazos(); print(P.por_que_no('$d', b.raiz(), b.propias()))" 2>&1 | tail -1)"; done
echo "R == informe"; octo-agent decir "algo anda mal" 2>&1 | r; F=$(ls /home/persona/Informes/*.txt); wc -l $F | r; grep -cE '([0-9a-f]{2}:){5}' $F | r; grep '=====' $F | tr '\n' ' ' | r; ls -l $F | r
echo "R == documento, en la jaula de verdad"; mkdir -p /home/persona/Documentos; printf 'cliente;monto\nPeña;1500\n' > /home/persona/Documentos/v.csv; octo-agent decir 'archivo="/home/persona/Documentos/v.csv" ¿cuánto debe Peña?' 2>&1 | r
echo "R == privado"; octo-agent decir "modo privado" >/dev/null; octo-agent decir "cuánta memoria tengo" >/dev/null 2>&1; echo "R guardado afuera: $(grep -c memoria /run/octopus/charla_ia.txt 2>/dev/null) adentro: $(grep -c memoria /run/octopus/privado/charla_ia.txt)"; octo-agent decir "salir del modo privado" | r; ls -d /run/octopus/privado 2>&1 | r
echo "R == sudo"; cat > /tmp/s.py <<'P'
import pty,os,time,select
def corre(cmd,resp,t=60):
    pid,fd=pty.fork()
    if not pid:
        for k in list(os.environ):
            if k.startswith('PYTHON'): del os.environ[k]
        os.execv('/bin/su',['su','-s','/bin/sh','persona','-c','export PATH=/usr/local/bin:/octopus/bin:/usr/sbin:/usr/bin:/sbin:/bin; '+cmd])
    o=b'';f=time.time()+t;r=list(resp);v=0
    while time.time()<f:
        if select.select([fd],[],[],.5)[0]:
            try: b=os.read(fd,4096)
            except OSError: break
            if not b: break
            o+=b
        if r and r[0][0].encode() in o[v:]: v=len(o); time.sleep(.6); os.write(fd,(r.pop(0)[1]+'\n').encode())
    print('R $',cmd); print('\n'.join('R    '+l for l in o.decode(errors='replace').replace('\r','').split('\n') if l.strip()),flush=True)
C=[('assword: ','pulpo88')]
corre('sudo id',[('nueva: ','pulpo88'),('Repetila: ','pulpo88')]+C); corre('sudo id',C); corre('sudo id',[('assword: ','otracosa')])
corre('sudo sh -c "echo lo-puso-el-dueno >> /etc/profile; tail -1 /etc/profile"',C); corre('sudo -s',C+[('#','whoami; exit')])
P
PY /tmp/s.py; echo "R espero 3 vueltas de la autorreparación"; sleep 40; echo "R sigue: $(tail -1 /etc/profile)"; printf '\n# rotura sin sudo\n' >> /octopus/bin/octo-volumen; sleep 45; echo "R lo que no hizo el dueño se repone: $(tail -1 /octopus/bin/octo-volumen | grep -q rotura && echo NO || echo SI)"
tail -5 /run/octopus/brazos.log | r
