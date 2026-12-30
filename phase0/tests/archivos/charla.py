#!/usr/bin/env python3
"""La charla: qué frases abren el buscador de archivos y cuáles siguen de largo. Con el octo-archivos de verdad y un octo-lado de mentira. Uso (root): charla.py OCTO_AGENT OCTO_ARCHIVOS"""
import os, pwd, shutil, subprocess, sys, tempfile
p = pwd.getpwnam("persona"); T = tempfile.mkdtemp(); os.chmod(T, 0o755); mal = 0
for d in ("/run/persona", "/run/octopus/agente", "/octopus/bin", T + "/casa"): os.makedirs(d, exist_ok=True)
os.chown("/run/persona", p.pw_uid, p.pw_gid); open("/run/persona/wayland-0", "w").close()
[open(f"{T}/casa/{n}", "w").close() for n in ("Presupuesto marzo 2026.xlsx", "foto cumple Ángela.jpg", "contrato alquiler.pdf")]
bin_ = T + "/arch"; open(bin_, "w").write(f'#!/bin/sh\nexport OCTO_CASA={T}/casa OCTO_LISTA=/run/persona/prueba-charla OCTO_RUN={T}/run\nexec {T}/real "$@"\n'); shutil.copy(sys.argv[2], T + "/real"); os.chmod(bin_, 0o755); os.chmod(T + "/real", 0o755)
E = dict(os.environ, OCTO_ARCHIVOS_BIN=bin_, OCTO_IA_LOCAL=T + "/no", OCTO_SIN_RED="1", OCTO_CLOUD_BIN="/bin/false", OCTO_AGENT_ESPERA="0")
def ag(t): r = subprocess.run([sys.argv[1], "decir", t], env=E, capture_output=True, text=True, timeout=60); return r.stdout + r.stderr
def ok(t, c, d):
    global mal; mal += not c; print(("OK   " if c else "MAL  ") + t + ("" if c else "\n     " + d[-300:]))
for t in ("buscá el presupuesto de marzo", "Buscame la foto del cumple de Ángela", "¿dónde está el contrato de alquiler?", "dónde guardé el presupuesto", "octopus, encontrá el archivo contrato", "buscar presupuesto"):
    s = ag(t); ok(f"«{t}» → panel", "Encontré 1" in s and ".xlsx" not in s and ".jpg" not in s and ".pdf" not in s, s)
s = ag("buscá el archivo inexistente xyz"); ok("un archivo que no está: lo dice y abre el buscador", "Todavía no encontré" in s, s)
for t in ("buscá en internet el precio del dólar", "buscá en la biblioteca qué es un volcán", "buscá el driver de la impresora", "buscá equipos en la red", "buscá información del presupuesto nacional", "dónde está Córdoba", "buscá", "creá un programa que busque archivos", "haceme un presupuesto", "buscá el archivo octopus.txt"):
    s = ag(t); ok(f"«{t}» sigue de largo", "en el panel de la izquierda" not in s and "Te abrí el buscador" not in s, s)
os.unlink("/run/persona/wayland-0"); shutil.rmtree(T); shutil.rmtree("/run/persona/prueba-charla", ignore_errors=True); print("TODO OK" if not mal else f"{mal} MAL"); sys.exit(mal > 0)
