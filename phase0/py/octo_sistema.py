"""octo_sistema: herramientas para el sistema, desde la jaula. El programa NO toca la computadora: pide, y OCTOPUS hace.
    import octo_sistema as s
    s.ver("lsusb")                                  -> texto (solo comandos que miran)
    s.cambiar("rfkill unblock wifi", "por qué")     -> True/False (lo aprueba el dueño; punto de retorno y comprobación)
    s.salida    detalle del último pedido           s.prueba    True si se está probando (no se cambia nada)
Cada pedido corta el programa; OCTOPUS lo contesta y lo corre de nuevo desde el principio con las respuestas ya dadas.
Autor: Nicolás Bergese."""
import json, os, sys
_R, _i, prueba, salida = None, 0, False, ""

def _cargar(texto, probando):
    global _R, prueba
    _R, prueba = json.loads(texto), bool(probando)

def _pedir(tipo, cmd, motivo=""):
    global _i, salida
    if _R is None:
        print("Esta herramienta solo se usa desde OCTOPUS IA."); sys.stdout.flush(); os._exit(2)
    cmd = " ".join(str(cmd).split())
    if _i < len(_R):
        r = _R[_i]; _i += 1
        if (r["tipo"], r["cmd"]) != (tipo, cmd):
            raise RuntimeError(f"la herramienta no es determinista: antes pidió «{r['cmd']}» y ahora «{cmd}»")
        salida = r["txt"]; return r["ok"]
    sys.stdout.flush()
    sys.stdout.write("\n\x1eOCTO_PIDE " + json.dumps({"tipo": tipo, "cmd": cmd, "motivo": " ".join(str(motivo).split())[:300]}) + "\n"); sys.stdout.flush()
    os._exit(0)

def ver(cmd):
    _pedir("ver", cmd); return salida

def cambiar(cmd, motivo=""):
    return _pedir("cambiar", cmd, motivo)
