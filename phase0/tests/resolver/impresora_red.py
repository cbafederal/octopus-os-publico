#!/usr/bin/env python3
"""Impresora de red simulada: ippeveprinter de CUPS anunciada por Avahi (como una de verdad en el Wi-Fi). Uso: impresora_red.py CARPETA
Requiere (apt): cups-ipp-utils avahi-daemon dbus."""
import os, subprocess, sys, time
carpeta = sys.argv[1]; os.makedirs(carpeta, exist_ok=True); os.chmod(carpeta, 0o777); os.makedirs("/run/dbus", exist_ok=True)
if not os.path.exists("/run/dbus/system_bus_socket"): subprocess.run(["dbus-daemon", "--system", "--fork"])
subprocess.run(["avahi-daemon", "-D"], stderr=subprocess.DEVNULL); time.sleep(2)
so = "/tmp/sin_ipv6.so"; subprocess.run(["gcc", "-shared", "-fPIC", "-o", so, os.path.join(os.path.dirname(os.path.abspath(__file__)), "sin_ipv6.c"), "-ldl"], check=True)
if not os.path.exists("/proc/net/if_inet6"): os.environ["LD_PRELOAD"] = so
os.execvp("ippeveprinter", ["ippeveprinter", "-k", "-p", "8631", "-d", carpeta, "-M", "EPSON", "-m", "L3250 Series", "-f", "application/pdf,image/urf,image/pwg-raster,image/jpeg", "Epson de prueba"])
