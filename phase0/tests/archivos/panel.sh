#!/bin/bash
# El buscador dentro del panel lateral, con el escritorio de tests/escritorio/run.sh (correrlo antes una vez). Uso (root): tests/archivos/panel.sh [RAIZ]. Capturas en /tmp/octo-archivos-panel
cd "$(dirname "$0")/../.." || exit 1; R=${1:-/tmp/chroot-esc}; O=/tmp/octo-archivos-panel; mkdir -p $O; mal=0; ok() { if [ "$2" = 0 ]; then echo "OK   $1"; else echo "MAL  $1"; mal=$((mal+1)); fi; }
p() { chroot $R su -s /bin/sh persona -c "export XDG_RUNTIME_DIR=/run/persona WAYLAND_DISPLAY=wayland-0 PATH=/octopus/bin:\$PATH; cd; $1"; }
foto() { p "grim /tmp/$1.png"; cp $R/tmp/$1.png $O/; python3 -I - $O/$1.png > $O/$1.txt <<'P'
# lee la captura; los renglones de archivos (claros sobre gris) se leen de a uno, debajo de ARCHIVOS. "fila Y texto"
import subprocess, sys
from PIL import Image, ImageOps
t = lambda im, *a: subprocess.run(["tesseract", "-", "-", *a], input=(lambda b: (im.save(b, "PNG"), b.getvalue())[1])(__import__("io").BytesIO()), capture_output=True).stdout.decode()
im = Image.open(sys.argv[1]).convert("L"); print(t(im, "--psm", "11")); lado = ImageOps.autocontrast(ImageOps.invert(im.crop((12, 0, 342, 768)).resize((1320, 3072)))); print(t(lado, "--psm", "11"))
y = next((int(c[7]) // 4 + 5 for l in t(lado, "--psm", "11", "tsv").split("\n") if len(c := l.split("\t")) == 12 and c[11].strip().startswith("ARCHIV")), 0)
for k in range(4 if y else 0):
    z = y + 36 + k * 47; f = im.crop((72, z - 21, 288, z + 21)); print("fila", z, " ".join(t(ImageOps.expand(ImageOps.autocontrast(ImageOps.invert(f.resize((864, 168)))), 20, 255), "--psm", "6").split()))
P
}
lee() { grep -qi -- "$2" $O/$1.txt; }
Y() { awk '$1=="fila"{print $2; exit}' $O/$1.txt; }
clic() { p "wlrctl pointer move -4000 -4000; wlrctl pointer move $1 $2; sleep 0.3; wlrctl pointer click left"; sleep "${3:-1}"; }
abrir() { chroot $R pkill -x octo-lado; sleep 0.5; (p "octo-lado $1" >/dev/null 2>&1 &); sleep 2.5; }
matar() { chroot $R sh -c 'pkill -x octo-archivos; pkill -x octo-lado; pkill -x labwc; pkill -x octo-escritorio; pkill -x octo-panel; pkill -x octo-shell-gui; pkill -x firefox; pkill -x pcmanfm' 2>/dev/null; sleep 1; }
for d in proc sys dev; do mountpoint -q $R/$d || mount --rbind /$d $R/$d; done; mountpoint -q $R/dev/shm || mount -t tmpfs shm $R/dev/shm
matar; tests/escritorio/preparar.sh $R /tmp/octo-escritorio/octo-panel >/dev/null || exit 1; rm -rf $R/run/octopus $R/run/persona $R/home/persona/.config $R/home/persona/Prueba; mkdir -p $R/run/octopus $R/home/persona/Prueba/Clientes
python3 -c "
from PIL import Image, ImageDraw; i=Image.new('RGB',(700,500),'#208040'); ImageDraw.Draw(i).text((200,220),'FOTO ABIERTA',fill='white',font_size=50); i.save('$R/home/persona/Prueba/Clientes/Cumpleaños de Ángela.png')"
echo "texto de prueba" > "$R/home/persona/Prueba/Presupuesto marzo 2026.txt"; echo "touch /tmp/ejecutado" > $R/home/persona/Prueba/instalador_raro.sh; chmod 755 $R/home/persona/Prueba/instalador_raro.sh; rm -f $R/tmp/ejecutado; chroot $R chown -R persona /home/persona/Prueba
chroot $R sh -c 'cd /; WLR_BACKENDS=headless setsid /octopus/bin/octo-escritorio >/dev/null 2>&1 </dev/null &'; (chroot $R /octopus/bin/octo-archivos servicio >/dev/null 2>&1 &)
for i in $(seq 50); do [ -S $R/run/persona/wayland-0 ] && break; sleep 0.2; done; sleep 1; p "wlr-randr --output HEADLESS-1 --custom-mode 1366x768"; sleep 5
printf 'sda3\t243000\tlibre\nsdb1\t476000\tbitlocker\n' > $R/run/octopus/archivos/discos.txt
abrir; p "wtype 'marzo presu'"; sleep 1.5; foto buscar; lee buscar "Presupuesto marzo" && lee buscar "Mi carpeta"; ok "encuentra el archivo y dice dónde está" $?
lee buscar "Buscar también" || lee buscar "Buscar tambien"; ok "ofrece el disco de Windows" $?; lee buscar "BitLocker"; ok "avisa el cifrado" $?
y=$(($(Y buscar) + 47)); chroot $R pkill -STOP -f 'octo-archivos servicio'; clic 170 "$y" 1; [ -e $R/run/octopus/archivos/pedidos/sda3 ]; ok "el botón deja el pedido para el servicio" $?
chroot $R pkill -CONT -f 'octo-archivos servicio'; sleep 0.5; [ ! -e $R/run/octopus/archivos/pedidos/sda3 ]; ok "y el servicio lo toma" $?
abrir "buscar 'angela cumple'"; foto charla; lee charla "Cumplea"; ok "se abre con la búsqueda puesta (desde la charla)" $?
y=$(Y charla); clic 150 "${y:-150}" 14; foto foto; p lswt | grep -q 'ngela.png'; ok "clic: abre la foto" $?; chroot $R pgrep -x octo-lado >/dev/null; [ $? = 1 ]; ok "y el panel se cierra" $?
chroot $R pkill -x firefox; abrir "buscar 'angela cumple'"; foto carpeta; y=$(Y carpeta); clic 310 "${y:-150}" 3; p lswt | grep -qi clientes; ok "el botón de al lado abre su carpeta" $?; chroot $R pkill -x pcmanfm
abrir "buscar instalador"; foto sh; y=$(Y sh); clic 150 "${y:-150}" 3; [ ! -e $R/tmp/ejecutado ] && p lswt | grep -qi prueba; ok "un .sh no se ejecuta: muestra la carpeta" $?; chroot $R pkill -x pcmanfm
mkdir -p $R/home/persona/Prueba/muchos; python3 -I - $R/home/persona/Prueba/muchos <<'P'
import os, sys
for d in range(1500):
    p = f"{sys.argv[1]}/c{d:04d}"; os.mkdir(p)
    for i in range(200): open(f"{p}/informe {d}-{i}.txt", "w").close()
P
rm -rf $R/run/persona/archivos; abrir; p "wtype informe" & sleep 0.45; while ! chroot $R pkill -STOP -f 'octo-archivos lista'; do sleep 0.02; done; wait $!; sleep 1.5; foto arma; lee arma "Sigo buscando" && lee arma "informe"; ok "a medio armar muestra lo que hay y «Sigo buscando»" $?
chroot $R pkill -CONT -f 'octo-archivos lista'; sleep 4; foto fin; ! lee fin "Sigo buscando"; ok "cuando termina, el aviso se va solo" $?
awk '/^VmRSS/{print "     panel: " int($2/1024) " MB"}' /proc/"$(pgrep -x octo-lado | head -1)"/status
matar; rm -rf $R/home/persona/Prueba; [ $mal = 0 ] && echo "TODO OK" || { echo "$mal MAL"; exit 1; }
