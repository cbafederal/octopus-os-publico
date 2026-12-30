# Aprende la forma de hablar del dueño: órdenes que salieron bien → ejemplos para el planificador. Uso: python3 forma.py RUTA/octo-banco.py
import importlib.util, json, os, sys, tempfile, zipfile
T = tempfile.mkdtemp(); os.environ["OCTO_BANCO_DIR"] = os.path.join(T, "OCTOPUS")
sp = importlib.util.spec_from_file_location("bfor", sys.argv[1]); m = importlib.util.module_from_spec(sp); sp.loader.exec_module(m)
m.preparar()
mal = 0
def chk(c, t):
    global mal; print(("ok   " if c else "MAL  ") + t); mal += not c
class IAGuion:
    def __init__(self, ok=True): self.ok, self.pedidos = ok, []
    def elegir(self): return 2
    def nombre(self): return "IA de guion"
    def motivo(self): return ""
    def paciente(self, sis, usr, esq, *a):
        self.pedidos.append(usr)
        if "pasos" in json.dumps(esq): return {"entendi": "querés saber la memoria", "pasos": [{"accion": "ver_memoria", "dato": ""}]}
        return {"cumplido": self.ok, "respuesta": "Tenés RAM de sobra."}
ia = IAGuion(); ag = m.Agente(ia, lambda t: "si")
ag.orden("che fijate cuanta ram me queda")
chk(len(m.forma_leer()) == 1 and m.forma_leer()[0]["plan"]["pasos"][0]["accion"] == "ver_memoria", "una orden que salió bien queda aprendida")
ag2 = m.Agente(IAGuion(ok=False), lambda t: "si"); ag2.orden("qué onda el disco rígido")
chk(len(m.forma_leer()) == 1, "lo que no se cumplió no se aprende")
ia.pedidos.clear(); ag.orden("fijate la ram que tengo")
chk("Así habla el dueño" in ia.pedidos[0] and "che fijate cuanta ram me queda" in ia.pedidos[0], "el planificador recibe cómo pidió algo parecido")
chk(len(m.forma_leer()) == 2, "cada forma distinta suma un ejemplo")
ag.orden("che fijate cuanta ram me queda")
chk(len(m.forma_leer()) == 2, "la misma orden dicha igual no se repite")
chk(m.forma_ejemplos("poné una alarma") == "", "para algo que nunca pidió no mete ejemplos")
chk("Aprendí 2" in m.forma_comando("forma de hablar"), "«forma de hablar» muestra lo aprendido")
r = m.forma_comando("forma de hablar exportar"); l = open(m.ruta("forma_de_hablar_lora.jsonl"), encoding="utf-8").read().splitlines()
chk(len(l) == 2 and json.loads(l[0])["messages"][2]["role"] == "assistant", "exporta los ejemplos para entrenar (LoRA) en la HP")
chk("olvidé" in m.forma_comando("olvidá la última") and len(m.forma_leer()) == 1, "«olvidá la última» borra lo mal entendido")
arch, n = m.exportar(os.path.join(T, "pendrive"))
chk("octopus/forma_de_hablar.jsonl" in zipfile.ZipFile(arch).namelist(), "viaja en exportar")
sys.exit(1 if mal else 0)
