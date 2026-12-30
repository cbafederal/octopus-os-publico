#!/usr/bin/env python3
"""Pruebas de octo_win con el Windows simulado (falso.py). Uso: python3 prueba.py RUTA_A_banco"""
import json, os, socket, sys, tempfile, threading
AQUI = os.path.dirname(os.path.abspath(__file__))
T = tempfile.mkdtemp()
E = os.path.join(T, "estado.json")
json.dump({"servicios": {"Spooler": {"estado": "Stopped", "inicio": "Manual"}, "Roto": {"estado": "Stopped", "inicio": "Manual", "roto": True},
                         "WinDefend": {"estado": "Running", "inicio": "Automatic"}},
           "adaptadores": {"Wi-Fi": "Up", "Ethernet 2": "Down"},
           "dispositivos": {"PCI\\VEN_10EC&DEV_8168\\01": {"codigo": "0", "clase": "Net", "nombre": "Realtek"},
                            "USB\\VID_046D\\5": {"codigo": "0", "clase": "Keyboard", "nombre": "Teclado"}},
           "brillo": 40, "volumen": 30, "mudo": "si", "ssid": "Casa", "perfiles": ["Casa", "Oficina"],
           "winget": {}, "plan": "381b4222-f694-41f0-9685-ff5bb260df2e", "tiempos": {"VIDEOIDLE": [600, 300], "STANDBYIDLE": [1800, 900]}}, open(E, "w"))
os.environ.update(OCTO_WIN="1", OCTO_WIN_ADMIN="1", OCTO_WIN_ESTADO=E, PATH=AQUI + os.pathsep + os.environ["PATH"])
sys.path.insert(0, sys.argv[1])
import octo_win as w
regs = []
w.iniciar(T, lambda o, e, d="": regs.append(f"{o}.{e} {d}"))
fallas = 0
def chk(cond, txt):
    global fallas
    print(("ok   " if cond else "MAL  ") + txt)
    fallas += 0 if cond else 1
S = lambda: json.load(open(E))
# lista cerrada y prohibidos
chk("PROHIBIDO" in w.chequeo("linux_cambiar", "format C:"), "format prohibido")
chk("PROHIBIDO" in w.chequeo("linux_ver", "netsh wlan show profile name=Casa key=clear"), "claves de Wi-Fi prohibidas")
chk("PROHIBIDO" in w.chequeo("linux_cambiar", "del C:\\Windows\\x"), "borrar archivos prohibido")
chk("PROHIBIDO" in w.chequeo("linux_cambiar", "servicio detener WinDefend"), "antivirus prohibido")
chk("PROHIBIDO" in w.chequeo("linux_cambiar", "bcdedit /set x"), "arranque prohibido")
chk("sin shell" in w.chequeo("linux_ver", "ipconfig /all | findstr IPv4"), "pipe rechazado")
chk("no está en la lista" in w.chequeo("linux_ver", "net share"), "fuera de la lista rechazado")
chk("linux_cambiar" in w.chequeo("linux_ver", "servicio reiniciar Spooler"), "cambio por linux_ver rechazado")
chk("PROHIBIDO" in w.chequeo("linux_cambiar", "dispositivo desactivar USB\\VID_046D\\5"), "no desactiva el teclado")
chk(w.chequeo("linux_cambiar", 'red desactivar "Ethernet 2"') == "", "nombre con espacios entre comillas")
os.environ["OCTO_WIN_ADMIN"] = "0"
chk("administrador" in w.chequeo("linux_cambiar", "servicio iniciar Spooler"), "sin admin: avisa antes de pedir permiso")
rc, o = w.ejecutar("linux_cambiar", "brillo 70")
chk(rc == 0 and "no (hace falta abrir" in o and S()["brillo"] == 70, "sin admin: brillo igual anda, sin punto de restauración de Windows")
os.environ["OCTO_WIN_ADMIN"] = "1"
# mirar
rc, o = w.ejecutar("linux_ver", "wifi"); chk(rc == 0 and "SSID" in o, "mirar: wifi")
rc, o = w.ejecutar("linux_ver", "volumen"); chk("30% (silenciado)" in o, "mirar: volumen")
rc, o = w.ejecutar("linux_diagnostico", ""); chk("código 28" in o, "diagnóstico")
chk("winget instalar {ID}" in w.ejecutar("linux_comandos", "")[1], "lista de comandos")
# cambios con verificación
rc, o = w.ejecutar("linux_cambiar", "servicio iniciar Spooler")
chk(rc == 0 and S()["servicios"]["Spooler"]["estado"] == "Running" and "verificado: se cumplió" in o, "servicio iniciado y verificado")
chk("punto de restauración de Windows: hecho" in o, "punto de restauración antes del cambio")
rc, o = w.ejecutar("linux_cambiar", "servicio iniciar Roto")
chk(rc == 1 and "NO se cumplió" in o and "volví atrás" in o, "no se cumplió → vuelve atrás solo")
rc, o = w.ejecutar("linux_cambiar", "servicio inicio Spooler deshabilitado")
chk(S()["servicios"]["Spooler"]["inicio"] == "Disabled", "forma de inicio cambiada")
rc, o = w.ejecutar("linux_cambiar", "volumen 80"); chk(S()["volumen"] == 80 and S()["mudo"] == "no", "volumen y saca el silencio")
rc, o = w.ejecutar("linux_cambiar", "energia plan alto"); chk(S()["plan"].startswith("8c5e7fda"), "plan de energía")
rc, o = w.ejecutar("linux_cambiar", "energia pantalla 15"); chk(S()["tiempos"]["VIDEOIDLE"] == [900, 900], "minutos de pantalla")
rc, o = w.ejecutar("linux_cambiar", "wifi conectar Oficina"); chk(S()["ssid"] == "Oficina", "wifi a red guardada")
rc, o = w.ejecutar("linux_cambiar", "winget instalar Mozilla.Firefox"); chk(S()["winget"].get("Mozilla.Firefox") and rc == 0, "winget instala")
rc, o = w.ejecutar("linux_cambiar", 'red desactivar "Wi-Fi"'); chk(S()["adaptadores"]["Wi-Fi"] == "Down", "adaptador apagado")
rc, o = w.ejecutar("linux_cambiar", "dispositivo reiniciar PCI\\VEN_10EC&DEV_8168\\01"); chk(rc == 0, "dispositivo reiniciado (id con & y \\)")
lst = w.ejecutar("linux_cambios", "")[1]; chk("no se cumplió · volví atrás" in lst and "se puede deshacer" in lst, "lista de cambios")
# deshacer (el último y por número)
rc, o = w.ejecutar("linux_deshacer", ""); chk(rc == 0 and S()["adaptadores"]["Wi-Fi"] == "Up", "deshacer el último (adaptador)")
cid = next(x["id"] for x in json.load(open(os.path.join(T, "cambios", "cambios.json"))) if x["comando"].startswith("winget"))
rc, o = w.ejecutar("linux_deshacer", str(cid)); chk(rc == 0 and "Mozilla.Firefox" not in S()["winget"], "deshacer winget = desinstala")
for cmd, k in (("wifi", "ssid"), ("energia pantalla", "tiempos"), ("energia plan", "plan"), ("volumen", "volumen")):
    cid = next(x["id"] for x in json.load(open(os.path.join(T, "cambios", "cambios.json"))) if x["comando"].startswith(cmd) and x["estado"] == "hecho")
    w.ejecutar("linux_deshacer", str(cid))
s = S(); chk(s["ssid"] == "Casa" and s["tiempos"]["VIDEOIDLE"] == [600, 300] and s["plan"].startswith("381b") and s["volumen"] == 30 and s["mudo"] == "si",
             "deshacer wifi, pantalla, plan y volumen: quedó todo como antes")
cid = next(x["id"] for x in json.load(open(os.path.join(T, "cambios", "cambios.json"))) if x["comando"] == "servicio inicio Spooler deshabilitado")
w.ejecutar("linux_deshacer", str(cid)); chk(S()["servicios"]["Spooler"]["inicio"] == "Manual", "deshacer forma de inicio")
chk("No existe" in w.ejecutar("linux_deshacer", "99")[1] or "no existe" in w.ejecutar("linux_deshacer", "99")[1], "deshacer un número que no existe")
# red: solo privada, con un servicio escuchando
os.environ["OCTO_RED_PRUEBA"] = "127.0.0.1/30"
srv = socket.socket(); srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); srv.bind(("127.0.0.1", 8080)); srv.listen(8)
threading.Thread(target=lambda: [srv.accept()[0].close() for _ in iter(int, 1)], daemon=True).start()
rc, o = w.ejecutar("escanear_red", "")
chk(rc == 0 and "127.0.0.1" in o and "8080 web alternativa" in o, "escaneo encuentra el equipo y el puerto")
chk(os.path.exists(os.path.join(T, "Programas", "informe_red.txt")) and "127.0.0.0/30" in open(os.path.join(T, "red", "escaneos.log")).read(), "informe y registro del escaneo")
os.environ["OCTO_RED_PRUEBA"] = "8.8.8.8/24"
chk("no es una red privada" in w.ejecutar("escanear_red", "")[1], "red pública: no escanea")
chk(any("windows.escaneo " in r for r in regs) and any("windows.cambio " in r for r in regs), "todo queda en el registro")
rc, t = w._ps("volumen", "clixml")
chk(rc == 1 and "CLIXML" not in t and "sin placa de sonido" in t, "PowerShell va por -EncodedCommand y se limpia el XML de errores")
print("TODO OK (windows)" if not fallas else f"HAY {fallas} FALLAS (windows)")
sys.exit(1 if fallas else 0)
