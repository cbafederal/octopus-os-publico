#!/usr/bin/env python3
"""Windows simulado para probar octo_win en Linux: powershell, netsh, winget, ipconfig, powercfg, pnputil, arp.
El estado vive en el JSON de OCTO_WIN_ESTADO. Los scripts de PowerShell se reconocen por su primera línea '# octo:NOMBRE'."""
import json, os, re, sys
E = os.environ["OCTO_WIN_ESTADO"]
st = json.load(open(E))
def guardar(): json.dump(st, open(E, "w"), indent=1)
prog, args = os.path.basename(sys.argv[0]), sys.argv[1:]
with open(E + ".log", "a") as f: f.write(prog + " " + " ".join(args)[:120].replace("\n", " ") + "\n")
P = lambda i: os.environ.get(f"OCTO_P{i}", "")
def fin(txt, rc=0): print(txt); guardar(); sys.exit(rc)
if prog == "powershell":
    import base64
    assert args[-2] == "-EncodedCommand", "octo_win tiene que mandar el script con -EncodedCommand"
    script = base64.b64decode(args[-1]).decode("utf-16-le")
    m = re.match(r"# octo:(\w+)", script); n = m.group(1)
    if "OCTO_P1" in os.environ and n == "volumen" and P(1) == "clixml": print("#< CLIXML\n<Objs Version=\"1.1.0.1\" xmlns=\"x\"><S S=\"Error\">sin placa de sonido_x000D__x000A_</S></Objs>"); sys.exit(1)
    sv = st["servicios"]; ad = st["adaptadores"]; dv = st["dispositivos"]
    if n == "servicio_estado":
        s = sv.get(P(1))
        fin(f"{s['estado']}|{s['inicio']}|{P(1)} servicio" if s else "no existe", 0 if s else 1)
    if n == "servicio_cambiar":
        s = sv[P(1)]; op = P(2)
        if s.get("roto"): fin("OK")                 # dice OK pero no hace nada
        if op in ("iniciar", "reiniciar"): s["estado"] = "Running"
        if op == "detener": s["estado"] = "Stopped"
        if op in ("automatico", "manual", "deshabilitado"): s["inicio"] = {"automatico": "Automatic", "manual": "Manual", "deshabilitado": "Disabled"}[op]
        fin("OK")
    if n == "adaptador_estado": a = ad[P(1)]; fin(f"{a}|{'Up' if a == 'Up' else 'Disabled'}|Intel Wi-Fi")
    if n == "adaptador_cambiar": ad[P(1)] = "Up" if P(2) == "activar" else "Down"; fin("OK")
    if n == "dispositivo_estado":
        d = dv.get(P(1)); fin(f"{d['codigo']}|{d['clase']}|OK|{d['nombre']}" if d else "ERROR no existe", 0 if d else 1)
    if n == "dispositivo_cambiar":
        d = dv[P(1)]; d["codigo"] = "22" if P(2) == "desactivar" else "0"; fin("OK")
    if n == "brillo":
        if P(1): st["brillo"] = int(P(1))
        fin(str(st["brillo"]))
    if n == "volumen":
        if P(1): st["volumen"] = int(P(1))
        if P(2): st["mudo"] = P(2)
        fin(f"{st['volumen']}|{st['mudo']}")
    if n == "punto": fin("OK" if not st.get("punto_hecho") else "YA: ya hay uno"); 
    if n == "red_propia": fin("192.168.1.50|24|192.168.1.1|Wi-Fi")
    if n == "diagnostico": fin("== equipo\nsistema: Windows 11 Pro build 22631\nadministrador: sí\n== dispositivos con error\nNet · Realtek PCIe GbE · código 28 · id: PCI\\VEN_10EC&DEV_8168\\01")
    if n == "dispositivos": fin("Error · Net · Realtek PCIe GbE · código 28 (sin driver)\n   id: PCI\\VEN_10EC&DEV_8168\\01")
    if n == "red": fin('adaptador: "Wi-Fi" · Up · 300 Mbps')
    fin(f"(falso: {n})")
if prog == "netsh":
    a = " ".join(args)
    if a == "wlan show interfaces": fin(f"    Nombre                 : Wi-Fi\n    Estado                 : {'conectado' if st['ssid'] else 'desconectado'}\n" + (f"    SSID                   : {st['ssid']}\n    BSSID                  : aa:bb:cc:dd:ee:ff\n    Señal                  : 88%\n" if st['ssid'] else ""))
    if a.startswith("wlan connect name="): st["ssid"] = a.split("=", 1)[1] if a.split("=", 1)[1] in st["perfiles"] else st["ssid"]; fin("Solicitud de conexión completada.")
    if a == "wlan disconnect": st["ssid"] = ""; fin("ok")
    fin("netsh falso: " + a)
if prog == "winget":
    a = args; i = a.index("--id") + 1 if "--id" in a else None
    if a[0] == "list" and i:
        v = st["winget"].get(a[i]); fin(f"Nombre  Id  Versión\n-----\nPrograma {a[i]} {v} winget" if v else "No se encontró", 0 if v else 1)
    if a[0] == "install": st["winget"][a[i]] = a[a.index("--version") + 1] if "--version" in a else "1.0"; fin("Instalado")
    if a[0] == "upgrade": st["winget"][a[i]] = "2.0"; fin("Actualizado")
    if a[0] == "uninstall": st["winget"].pop(a[i], None); fin("Desinstalado")
    if a[0] == "search": fin("Nombre Id Versión\nMozilla Firefox Mozilla.Firefox 133.0 winget")
    fin("winget falso")
if prog == "powercfg":
    if args[0] == "/getactivescheme": fin(f"GUID del plan de energía: {st['plan']}  (Equilibrado)")
    if args[0] == "/setactive":
        if args[1] != "SCHEME_CURRENT": st["plan"] = args[1]
        fin("")
    if args[0] == "/q": k = args[3]; ac, dc = st["tiempos"][k]; fin(f"  Índice de configuración de corriente alterna actual: 0x{ac:08x}\n  Índice de configuración de corriente continua actual: 0x{dc:08x}")
    if args[0] in ("/setacvalueindex", "/setdcvalueindex"): st["tiempos"][args[3]][0 if "ac" in args[0] else 1] = int(args[4]); fin("")
    if args[0] == "/list": fin("Plan: Equilibrado *")
if prog == "ipconfig": fin("Configuración IP de Windows\n   Dirección IPv4: 192.168.1.50")
if prog == "arp": fin("  192.168.1.1     aa-bb-cc-00-11-22     dinámico")
if prog == "pnputil": fin("Buscando cambios de hardware... listo")
fin("falso: " + prog, 1)
