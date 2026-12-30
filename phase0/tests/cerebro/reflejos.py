#!/usr/bin/env python3
"""0.22: lo que falló en una notebook (2026-12-27). octo-agent de verdad, sin ningún cerebro: tiene que salir por reflejos, sin pensar. Uso: OCTO_AGENT=... reflejos.py (root)"""
import os, subprocess, sys
T = "/tmp/c22"; os.makedirs(T, exist_ok=True); os.makedirs("/run/octopus/agente", exist_ok=True); mal = 0
open(T + "/octo-linux", "w").write('#!/bin/sh\n[ "$1" = riesgo ] && { echo "CONFIRMAR\tx"; echo "deshacer\tnada"; exit 2; }\necho "$1 $2" >> /tmp/c22/hecho; echo "hecho $2"\n'); os.chmod(T + "/octo-linux", 0o755)
open(T + "/octo-equipo", "w").write('#!/bin/sh\necho "$@" >> /tmp/c22/hecho; echo "Listo: guardado."\n'); os.chmod(T + "/octo-equipo", 0o755)
[os.path.exists(f"/run/octopus/{x}") and os.unlink(f"/run/octopus/{x}") for x in ("config.txt", "hp.txt", "trabajo.json", "cerebro-elegido.txt", "charla_ia.txt")]
open(T + "/ia-local.txt", "w").write("estado=apagada\n")
E = dict(os.environ, OCTO_LINUX_BIN=T + "/octo-linux", OCTO_EQUIPO_BIN=T + "/octo-equipo", OCTO_IA_LOCAL=T + "/ia-local.txt", OCTO_SIN_RED="1", OCTO_CLOUD_BIN="/bin/false", OCTO_AGENT_ESPERA="0")
def ag(m, t): r = subprocess.run([os.environ["OCTO_AGENT"], m, t], env=E, capture_output=True, text=True, timeout=60); return r.stdout + r.stderr
def ok(t, c, d=""):
    global mal; mal += not c; print(("OK   " if c else "MAL  ") + t + ("" if c else "\n     " + str(d)[-500:]))
def pide(t, esperado):
    open(T + "/hecho", "w").close(); a = ag("decir", t); b = ag("responder", "si"); h = open(T + "/hecho").read().strip(); ok(f"«{t}» → {esperado}", h.endswith(esperado), f"{a} | {b} | {h}")
for t in ("hola que podes hacer", "Hola, ¿qué podés hacer?", "buenas octopus que sabes hacer"): s = ag("decir", t); ok(f"«{t}» muestra la ayuda", "Pedime cualquier cosa" in s and "guardad" not in s[:40], s)
for t in ("persistencia", "guardar en pendrive", "guardar en el pendrive", "guardá todo en el pendrive", "guarda todo", "quiero que quede guardado"): pide(t, "guardado crear")
for t in ("arreglame el volumen porque no lo puedo controlar subiendo o bajandolo", "el volumen de la barra no funciona, arreglalo", "no se escucha nada"): pide(t, "aplicar reparar sonido")
for t, r in (("la barra no responde", "reparar barra"), ("arreglá la computadora", "reparar todo"), ("no anda el wifi", "reparar wifi"), ("instalá vlc", "apk add vlc-qt"), ("instalame el gimp", "apk add gimp"), ("poné el volumen en 30", "amixer sset Master 30%"), ("subí el volumen", "amixer sset Master 10%+"), ("bajá el volumen", "amixer sset Master 10%-"), ("poné el reloj en hora", "hora sincronizar"), ("poné el brillo en 50", "brillo 50")): pide(t, "aplicar " + r)
print("TODO OK" if not mal else f"{mal} MAL"); sys.exit(mal > 0)
