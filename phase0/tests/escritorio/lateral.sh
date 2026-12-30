#!/bin/sh
# Prueba el panel lateral (octo-lado) con mouse y teclado de verdad, dentro del escritorio de run.sh (labwc headless) y con un
# Wi-Fi de mentira (iwd_falso.py). Uso: tests/escritorio/lateral.sh [RAIZ]. Capturas en /tmp/octo-escritorio/lado-*.png
# El teclado virtual (wtype) no dispara Enter ni flechas en GTK: eso se prueba en QEMU con teclado real (tests/qemu-instalar/ventanas.py).
# Necesita antes una corrida de tests/escritorio/run.sh (arma la raíz) y python con dbus y gi (PYDBUS=/usr/bin/python3.12).
cd "$(dirname "$0")/../.."; R=${1:-/tmp/chroot-esc}; O=/tmp/octo-escritorio; REG=/tmp/iwd.reg; PYDBUS=${PYDBUS:-/usr/bin/python3.12}; RES=0; mkdir -p $O
ok() { if [ "$2" = 0 ]; then echo "  OK    $1"; else echo "  FALLA $1"; RES=1; fi; }
p() { chroot $R su -s /bin/sh persona -c "export XDG_RUNTIME_DIR=/run/persona WAYLAND_DISPLAY=wayland-0 DBUS_SYSTEM_BUS_ADDRESS=unix:path=/run/dbus-prueba/s PATH=/tmp/falso:/octopus/bin:\$PATH; cd; $1"; }
foto() { p "grim /tmp/$1.png"; cp $R/tmp/$1.png $O/; }
clic() { p "wlrctl pointer move -4000 -4000; wlrctl pointer move $1 $2; sleep 0.3; wlrctl pointer click left"; sleep ${3:-1}; }
abierto() { chroot $R pgrep -x octo-lado >/dev/null; }
abrir() { abierto && { chroot $R pkill -x octo-lado; sleep 0.5; }; (p "octo-lado $1" >/tmp/lado.log 2>&1 &); sleep 2.5; }
texto() { python3 - "$O/$1.png" "$2" <<'PY'
import subprocess, sys, unicodedata
from PIL import Image, ImageOps
im = Image.open(sys.argv[1]).convert("L").crop((12, 0, 342, 710)); im = ImageOps.autocontrast(ImageOps.invert(im.resize((1320, 2840)))); im.save("/tmp/ocr.png")
t = subprocess.run(["tesseract", "/tmp/ocr.png", "-", "--psm", "11"], capture_output=True, text=True).stdout
n = lambda s: "".join(c for c in unicodedata.normalize("NFKD", s).lower() if c.isalnum())
sys.exit(0 if n(sys.argv[2]) in n(t) else (print("       leí:", " | ".join(t.split("\n"))[:600]) or 1))
PY
}
violeta() { python3 -c "
from PIL import Image; im=Image.open('$O/$1.png').convert('RGB')
print(next((y+14 for y in range(${Y:-435}+30,640) if (lambda p: p[2]>235 and p[0]>165 and p[1]<p[0]<p[2]-20)(im.getpixel((78,y)))),0))"; }
donde() { python3 - "$O/$1.png" "$2" <<'PY'
import subprocess, sys
from PIL import Image, ImageOps
im = ImageOps.autocontrast(ImageOps.invert(Image.open(sys.argv[1]).convert("L").crop((12, 0, 342, 710)).resize((1320, 2840)))); im.save("/tmp/ocr.png")
for l in subprocess.run(["tesseract", "/tmp/ocr.png", "-", "--psm", "11", "tsv"], capture_output=True, text=True).stdout.split("\n"):
    c = l.split("\t")
    if len(c) == 12 and c[11].strip() == sys.argv[2] and int(c[6]) < 800: print((int(c[7]) + int(c[9]) // 2) // 4); break
PY
}
for d in proc sys dev; do mountpoint -q $R/$d || mount --rbind /$d $R/$d; done; mountpoint -q $R/dev/shm || mount -t tmpfs shm $R/dev/shm
chroot $R sh -c 'pkill -x octo-escritorio; pkill -x labwc; pkill -x octo-panel; pkill -x octo-shell-gui; pkill -x octo-lado; pkill -x firefox' 2>/dev/null; pkill -f iwd_falso.py; sleep 1
[ -x $O/octo-panel ] || gcc -m64 -O2 -static -s -Wno-format-truncation -o $O/octo-panel panel/octo-panel.c agent/cJSON.c common/acciones.c
tests/escritorio/preparar.sh $R $O/octo-panel >/dev/null || exit 1
rm -rf $R/run/octopus $R/run/persona $R/home/persona/.octopus-ia $R/home/persona/.config $REG $R/run/dbus-prueba; mkdir -p $R/run/octopus $R/run/dbus-prueba $R/tmp/falso; echo 0.17.0-alpine-x86_64 > $R/etc/octopus/version
i=0; for t in "Precio con IVA" "Lista de precios" "Presupuesto"; do i=$((i+1)); B=$R/run/octopus/biblioteca/prog$i; mkdir -p $B; echo 'print(1)' > $B/programa.py
    printf 'nombre=prog%s\nversion=1\ndescripcion=%s\n' $i "$t" > $B/tentaculo.manifest; echo "{\"titulo\":\"$t\",\"icono\":\"\$\",\"categoria\":\"Cálculos\",\"texto_boton\":\"Calcular\",\"campos\":[]}" > $B/ventana.json; done
# placa de sonido de mentira: guarda lo que le piden
cat > $R/tmp/falso/amixer <<'X'
#!/bin/sh
echo "$*" >> /tmp/amixer.reg
case "$*" in *sget*Master*) echo "  Mono: Playback 40 [62%] [-20.00dB] [on]" ;; *sget*) exit 1 ;; esac
X
chmod 755 $R/tmp/falso/amixer; rm -f $R/tmp/amixer.reg
cp tests/escritorio/bus.conf $R/tmp/; BUS=$(chroot $R dbus-daemon --config-file=/tmp/bus.conf --fork --print-pid); sleep 1; chmod 666 $R/run/dbus-prueba/s
$PYDBUS tests/escritorio/iwd_falso.py unix:path=$R/run/dbus-prueba/s $REG >/tmp/iwd.out 2>&1 & IWD=$!
chroot $R sh -c 'cd /; WLR_BACKENDS=headless setsid /octopus/bin/octo-escritorio >/dev/null 2>&1 </dev/null &'
for i in $(seq 50); do [ -S $R/run/persona/wayland-0 ] && break; sleep 0.2; done; sleep 1; p "wlr-randr --output HEADLESS-1 --custom-mode 1366x768"; sleep 8

echo "Panel lateral"
abrir; foto lado-abierto; abierto; ok "abre" $?
texto lado-abierto "Mis programas" && texto lado-abierto "Lista de precios" && texto lado-abierto "Presupuesto"; ok "muestra los programas del dueño" $?
texto lado-abierto "Volumen"; ok "muestra el volumen cuando hay placa de sonido" $?
p octo-lado; sleep 0.7; abierto; [ $? = 1 ]; ok "abrirlo de nuevo lo cierra (tecla Super o Inicio)" $?
abrir; clic 900 300; abierto; [ $? = 1 ]; ok "se cierra al hacer clic afuera" $?
abrir; p "wtype presup"; sleep 1; foto lado-buscar; texto lado-buscar "Resultados" && texto lado-buscar "Presupuesto"; ok "el buscador encuentra un programa" $?
p "wtype -k Escape"; sleep 0.6; abierto; ok "Escape primero borra la búsqueda" $?; p "wtype -k Escape"; sleep 0.8; abierto; [ $? = 1 ]; ok "y después cierra" $?

echo "Wi-Fi"
abrir wifi; foto lado-wifi; texto lado-wifi "Casa Nico" && texto lado-wifi "Apagar el Wi-Fi"; ok "lista las redes" $?
grep -q '^scan' $REG; ok "busca redes nuevas" $?
Y=$(donde lado-wifi Casa); [ -n "$Y" ]; ok "ubica «Casa Nico» en la pantalla" $?
clic 150 ${Y:-435}; foto lado-clave; BY=$(violeta lado-clave); texto lado-clave "Clave del Wi-Fi"; ok "pide la clave ahí mismo" $?
p "wtype -s 500 corta"; clic 112 ${BY:-540}; sleep 1; foto lado-corta; texto lado-corta "entre 8 y 63"; ok "avisa si la clave es muy corta" $?
BY=$(violeta lado-corta); clic 200 $((BY-66)) 0.3; p "wtype -k BackSpace -k BackSpace -k BackSpace -k BackSpace -k BackSpace; sleep 0.4; wtype -s 500 clave-mala-999"; clic 112 ${BY:-540}; sleep 0.8; ps ax -o args | grep -v grep | grep -v wtype | grep -q 'clave-mala'; [ $? = 1 ]; ok "la clave no aparece en la lista de procesos" $?
sleep 3; foto lado-mala; texto lado-mala "Revisá la clave" && grep -q '^fallo Casa Nico' $REG; ok "clave equivocada: lo dice claro y deja probar de nuevo" $?
BY=$(violeta lado-mala); p "wtype -s 500 clave-buena-123"; clic 112 ${BY:-540}; sleep 5; foto lado-conectado; grep -q '^conectada Casa Nico' $REG; ok "clave correcta: conecta" $?
grep -rqs 'clave-buena-123' $R/run/octopus $R/run/persona $R/home/persona; [ $? = 1 ]; ok "la clave no queda escrita en ningún archivo de OCTOPUS" $?
Y2=$(donde lado-conectado Casa); clic 150 $Y2; foto lado-opciones; texto lado-opciones "Desconectar" && texto lado-opciones "Olvidar"; ok "en la red actual ofrece desconectar u olvidar" $?
chroot $R pkill -x octo-lado; sleep 0.5

echo "Volumen, noche y apagar"
abrir sonido; foto lado-volumen; YV=$(donde lado-volumen Volumen); clic 290 $YV; grep -q 'sset Master [89][0-9]%' $R/tmp/amixer.reg; ok "el volumen se cambia con el mouse" $?
foto lado-antes
Y=$(python3 -c "
from PIL import Image; im=Image.open('$O/lado-antes.png').convert('RGB')
print(next((y for y in range(690,300,-1) if all(min(im.getpixel((x,y)))>235 for x in (268,272,276))),0))"); clic 290 $((Y-6)) 2
[ -f $R/home/persona/.config/octopus-noche ] && [ "$(readlink $R/run/persona/fondo.png)" = /usr/share/octopus/fondo-noche.png ]; ok "modo noche cambia el fondo y queda guardado" $?
chroot $R pgrep -x swaybg >/dev/null; ok "el fondo vuelve a dibujarse" $?; foto lado-noche
clic 307 673; foto lado-apagar; texto lado-apagar "Apagar?"; ok "apagar pide confirmación" $?
[ ! -f $R/run/octopus/sesion/pedido ] && chroot $R pgrep -x labwc >/dev/null; ok "y no apaga por un solo clic" $?
echo "Tiempo y memoria"
chroot $R pkill -x octo-lado; sleep 0.5; (p "G_MESSAGES_DEBUG= octo-lado" >/dev/null 2>&1 &); t0=$(date +%s%N); while ! abierto; do sleep 0.02; done; sleep 1.5; M=$(awk '/^VmRSS/{print int($2/1024)}' /proc/$(pgrep -x octo-lado | head -1)/status); c1=$(awk '{print $14+$15}' /proc/$(pgrep -x octo-lado | head -1)/stat); sleep 4; c2=$(awk '{print $14+$15}' /proc/$(pgrep -x octo-lado | head -1)/stat)
echo "       memoria: $M MB · procesador para abrir: $((c1*10)) ms · quieto 4 s: $(((c2-c1)*10)) ms"; [ "$M" -lt 120 ] && [ $((c2-c1)) -le 12 ]; ok "liviano: menos de 120 MB y casi nada de procesador quieto" $?
chroot $R sh -c 'pkill -x octo-lado; pkill -x labwc; pkill -x octo-escritorio; pkill -x octo-panel; pkill -x octo-shell-gui' 2>/dev/null; kill $BUS $IWD 2>/dev/null
exit $RES
