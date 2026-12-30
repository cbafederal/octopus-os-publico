#!/usr/bin/env python3
# OCTOPUS · sorpresa de Navidad: le tira un video de YouTube a la TV (Chromecast / Google TV / stick Xiaomi)
# que esté en TU MISMA red Wi-Fi. Protocolo abierto (Cast). Solo tu red y tu TV.
# Instalar una vez (con internet):  pip3 install PyChromecast
# Usar:            python3 navidad-tv.py                  (busca las TV y te deja elegir)
#                  python3 navidad-tv.py VIDEO_ID         (manda ese video de YouTube)
import sys, time
try:
    import pychromecast
    from pychromecast.controllers.youtube import YouTubeController
except ImportError:
    sys.exit("Falta la biblioteca. Con internet, una vez:  pip3 install PyChromecast")

VIDEO = sys.argv[1] if len(sys.argv) > 1 else "dQw4w9WgXcQ"   # cambialo por el video que quieras

print("Buscando TVs en tu red… (tienen que estar en el mismo Wi-Fi)")
chromecasts, browser = pychromecast.get_chromecasts(timeout=8)
if not chromecasts:
    sys.exit("No encontré ninguna TV con Cast. ¿Está prendida y en el mismo Wi-Fi?")

for i, cc in enumerate(chromecasts):
    print(f"  {i}: {cc.cast_info.friendly_name}")
idx = 0
if len(chromecasts) > 1:
    try:
        idx = int(input("¿A cuál la mando? (número): ").strip())
    except (ValueError, EOFError):
        idx = 0

cc = chromecasts[idx]
cc.wait()
print(f"Mandando a «{cc.cast_info.friendly_name}»…")
yt = YouTubeController()
cc.register_handler(yt)
yt.play_video(VIDEO)
time.sleep(5)
print("Listo. Debería estar reproduciéndose en la TV. ¡Feliz Navidad!")
pychromecast.discovery.stop_discovery(browser)
