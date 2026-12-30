# OCTOPUS Celular — escritorio Linux + OCTOPUS en Android (sin root)

Convierte un Android (probado para apuntar al **celular de 8 GB**) en un
**escritorio Linux con ventanas** donde OCTOPUS es una app más. No borra Android, no pide root:
corre **arriba** de Android con Termux + Debian + XFCE.

> Reemplazar Android *del todo* es otra cosa (una ROM tipo LineageOS, que se flashea y borra el
> teléfono). El Note 12S es MediaTek, así que es casi seguro que no tenga ROM oficial; queda para
> más adelante y con el teléfono en mano. Esto de acá anda en cualquier Android.

## Qué queda instalado
- Escritorio **XFCE**: menú de inicio, varias ventanas, explorador de archivos, terminal.
- **OCTOPUS** como app, con su ícono (abre la pantalla del banco en el navegador).
- Navegador, Python y git, para programar en el celular.
- **Cerebro:** con Wi-Fi usa la HP (`cerebro hp` adentro de OCTOPUS). Sin red, más adelante, un
  modelo chico local (el Note 12S con 8 GB aguanta un 3B).

## Instalación (una vez, con internet)
1. Instalá dos apps **por fuera de Play Store** (desde F-Droid o su GitHub):
   **Termux** y **Termux:X11** (las dos del mismo origin, si no, no se hablan).
2. En **OCTOPUS CELULAR**: menú → **Escritorio Linux** → **Preparar**. Deja todo en `Descargas/OCTOPUS` y copia el comando.
3. Abrí **Termux**, pegá y Enter:
   ```
   termux-setup-storage; sleep 8; bash /sdcard/Download/OCTOPUS/instalar-en-termux.sh
   ```
   Si se corta, se puede correr de nuevo: Debian no se baja otra vez.
4. Cuando termine: abrí **Termux:X11**, volvé a Termux y escribí **`octopus-escritorio`**.
   Vas a ver el escritorio y el ícono de **OCTOPUS**.

## La sorpresa de Navidad (hacker ético, en TU red)
`navidad-tv.py` le tira un video de YouTube a la TV con Cast (el stick Xiaomi lo tiene).
Solo tu TV y tu Wi-Fi, con permiso de la casa.
```
pip3 install PyChromecast
python3 navidad-tv.py            # busca las TV y elegís
python3 navidad-tv.py VIDEO_ID   # manda ese video
```

## Límite (para que sea ético y vendible)
Laboratorio en **tu propia red**, con aparatos **propios o con permiso**. Nada de redes ajenas,
contraseñas de otros, ni nada que rompa o deje algo sin andar. La gracia es sorprender, no dañar.

## Probado
Los scripts están revisados de sintaxis, y el banco corre en Linux. **Falta probarlo en el
celular de verdad** (no se puede desde acá): ese paso es tuyo.
