#!/bin/sh
# Arranque por BIOS (legacy, como una PC vieja) de la ISO Alpine real, desde pendrive, CON el menú de GRUB a la vista.
# Las otras pruebas arrancan el kernel directo y no ven el menú: así se escapó el error de "insmod test" de la 0.16.1.
# Saca capturas del menú y del escritorio, y lee el menú con OCR (tesseract): tiene que estar la entrada para instalar
# y no tiene que haber errores de GRUB. Uso: sh tests/qemu-arranque/bios.sh [CARPETA_CAPTURAS]   (requiere build-alpine.sh hecho)
set -u
cd "$(dirname "$0")/../.."
ISO=${ISO:-out-alpine/octopus-alpine-x86_64.iso}; T=/tmp/octo-bios; C=${1:-$T}; rm -rf $T; mkdir -p $T "$C"
foto() {   # nombre: captura de la pantalla de la virtual en PNG
    python3 -c "import socket,time;s=socket.socket(socket.AF_UNIX);s.connect('$T/mon');s.sendall(b'screendump $T/$1.ppm\n');time.sleep(1.5)"
    python3 -c "from PIL import Image; Image.open('$T/$1.ppm').save('$C/$1.png')" && echo "  captura: $C/$1.png"
}
qemu-system-x86_64 -m 2560 -smp 2 -display none -vga std -serial file:$T/serie.log -no-reboot \
    -drive if=none,id=u,format=raw,file=$ISO,snapshot=on -device qemu-xhci -device usb-storage,drive=u -device usb-tablet \
    -monitor unix:$T/mon,server=on,wait=off & Q=$!
sleep 6; foto bios-1-menu-grub
i=0; while [ $i -lt 14 ]; do      # en una PC simulada cargada el escritorio tarda más: espera hasta 4 minutos, no un tiempo fijo
    sleep 17; i=$((i+1)); foto bios-2-escritorio >/dev/null
    python3 -c "import sys; from PIL import Image, ImageStat; sys.exit(ImageStat.Stat(Image.open('$C/bios-2-escritorio.png').convert('L')).stddev[0] <= 12)" && break
done; echo "  escritorio a los $((i * 18)) s"; sleep 15; foto bios-2-escritorio
kill $Q 2>/dev/null; wait $Q 2>/dev/null
R=0; ok() { if [ "$1" = 0 ]; then echo "  OK    $2"; else echo "  FALLA $2"; R=1; fi; }
if command -v tesseract >/dev/null; then
    tesseract "$C/bios-1-menu-grub.png" $T/menu -l spa >/dev/null 2>&1 || tesseract "$C/bios-1-menu-grub.png" $T/menu >/dev/null 2>&1
    tr -s ' \n' ' ' < $T/menu.txt > $T/menu1.txt; echo "  menú leído: $(cut -c1-300 $T/menu1.txt)"
    grep -qi "Instalar OCTOPUS" $T/menu1.txt; ok $? "BIOS: el menú muestra «Instalar OCTOPUS en el disco»"
    grep -qi "Arrancar OCTOPUS\|OCTOPUS OS" $T/menu1.txt; ok $? "BIOS: el menú muestra la entrada para arrancar"
    ! grep -qi "can't find command\|not found\|error" $T/menu1.txt; ok $? "BIOS: sin errores de GRUB en pantalla"
else
    echo "  (sin tesseract: mirá las capturas a ojo)"
fi
python3 - "$C/bios-1-menu-grub.png" "$C/bios-2-escritorio.png" <<'PY'
import sys
from PIL import Image, ImageStat
a, b = (ImageStat.Stat(Image.open(p).convert("L")).stddev[0] for p in sys.argv[1:3])
print(f"  pantalla con contenido: menú {a:.0f}, escritorio {b:.0f}"); sys.exit(0 if a > 5 and b > 5 else 1)
PY
ok $? "BIOS: hay imagen en el menú y después en el escritorio"
exit $R
