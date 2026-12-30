#!/usr/bin/env python3
"""Ejemplos fijos (ejemplos.json) y código largo en partes en octo-agent, con una IA de guion y la jaula real.
Lo corre run.sh (root) y también tests/qemu-criollo dentro de la ISO. Mismo formato de biblioteca que el banco."""
import hashlib, json, os, shutil, subprocess
G = "/tmp/partes-guion.json"; P = "/tmp/partes-salida"; EV = "/tmp/partes-eventos.jsonl"; mal = 0
BIB = "/data/octopus/biblioteca" if os.path.isdir("/data/octopus") else "/run/octopus/biblioteca"
for n in ("precio_x", "presupuesto", "sueldo"):
    shutil.rmtree(f"{BIB}/{n}", ignore_errors=True)
shutil.rmtree(P, ignore_errors=True); os.makedirs("/run/octopus", exist_ok=True)
open("/run/octopus/config.txt", "w").write("ia_clave=prueba\n")
env = dict(os.environ, GUION=G, OCTO_CLOUD_BIN=os.path.abspath("tests/criollo/nube_falsa.py"), OCTO_AGENT_ESPERA="0", OCTO_PROGRAMAS=P, OCTO_IA_PUERTO="9", OCTO_EVENTOS=EV)


def ag(*a, guion=()):
    json.dump(list(guion), open(G, "w"))
    for f in (G + ".pedidos", EV):
        if os.path.exists(f):
            os.unlink(f)
    r = subprocess.run([os.environ["OCTO_AGENT"], *a], env=env, capture_output=True, text=True, timeout=300)
    ped = open(G + ".pedidos").read() if os.path.exists(G + ".pedidos") else ""
    return r.returncode, r.stdout + r.stderr, ped


def eventos():
    return [json.loads(l) for l in open(EV)] if os.path.exists(EV) else []


def ok(t, c, d=""):
    global mal
    mal += not c
    print(("OK   " if c else "MAL  ") + t + ("" if c else "\n" + str(d)[:1500]))


V = dict(titulo="Precio", icono="$", categoria="Cálculos", texto_boton="Calcular", campos=[dict(id="precio", tipo="plata", etiqueta="Precio", ejemplo="15.000", obligatorio=True)])
SI = dict(cumplido=True, respuesta="bien")


def prog(codigo, nombre="precio_x", **k):
    return dict(dict(posible=True, explicacion="Suma el IVA.", nombre=nombre, descripcion="precio con IVA", ventana=V,
                     pruebas=[{"precio": "15.000"}, {"precio": "1.234,56"}], codigo=codigo), **k)


IVA = "from octo_ar import entrada, plata, sumar_iva\nd = entrada()\nn, i, t = sumar_iva(d['precio'], %s)\nprint('Total:', plata(t))\n"

# ---- ejemplos fijos
rc, o, p = ag("crear", "creá un programa que sume el IVA a un precio, ejemplo: 15.000 => $ 18.150",
              guion=[prog(IVA % "12"), prog(IVA % "21"), SI])
ok("el ejemplo del pedido se corre y corrige al programa", rc == 2 and "1 ejemplo fijo" in o and "¿Lo guardo?" in o, o)
ok("la IA recibe el ejemplo y el aviso de que no lo cumplió", "15.000 → $ 18.150" in p and "NO da lo que pidió el dueño en sus ejemplos" in p, p[-2000:])
tipos = [e["tipo"] for e in eventos()]
ok("eventos para la pantalla: código, pruebas, ejemplos, revisión y pregunta", all(t in tipos for t in ("codigo", "prueba", "ejemplos", "revision", "pregunta", "fase")), tipos)
ag("continuar", "si")
ej = json.load(open(f"{BIB}/precio_x/ejemplos.json"))
ok("con el sí, guarda ejemplos.json", ej == [{"entrada": "15.000", "espera": "$ 18.150"}], ej)
rc, o, p = ag("crear", "mejorá precio_x: que muestre también el neto", guion=[prog(IVA % "27"), prog((IVA % "21") + "print('Neto:', plata(n))\n"), SI])
ok("una mejora que rompe el ejemplo guardado se corrige sola", rc == 2 and "Neto: $ 15.000,00" in o and "NO da lo que pidió" in p and "Versión nueva de «precio_x»" in o, o + p[-800:])
ag("continuar", "si")
rc, o, _ = ag("ejemplos", "precio_x", "2.000 => $ 2.420, ejemplo 1.000 => $ 1.210")
ok("ejemplo NOMBRE: suma dos y los corre", rc == 0 and o.count("OK ") == 3 and "Todos dan bien" in o and len(json.load(open(f"{BIB}/precio_x/ejemplos.json"))) == 3, o)
rc, o, _ = ag("ejemplos", "precio_x", "1.000 => $ 9.999")
ok("un ejemplo que no se cumple lo marca MAL", "MAL Precio: 1.000" in o and "próxima mejora" in o, o)
ag("anterior", "precio_x")
ok("versión anterior también vuelve los ejemplos", len(json.load(open(f"{BIB}/precio_x/ejemplos.json"))) == 1)
ag("anterior", "precio_x")
ok("Mis programas cuenta los ejemplos", [x for x in json.loads(ag("programas-json")[1]) if x["id"] == "precio_x"][0]["ejemplos"] == 4)

# ---- código largo en partes
VP = dict(titulo="Presupuesto", icono="▤", categoria="Cálculos", texto_boton="Calcular",
          campos=[dict(id="costo", tipo="plata", etiqueta="Costo", ejemplo="10.000", obligatorio=True), dict(id="ganancia", tipo="porcentaje", etiqueta="Ganancia", ejemplo="30", obligatorio=True)])
PLANO = dict(posible=True, explicacion="Arma el presupuesto en dos archivos.", nombre="presupuesto", descripcion="presupuesto con ganancia e IVA", ventana=VP,
             pruebas=[{"costo": "10.000", "ganancia": "30"}, {"costo": "1.234,50", "ganancia": "10"}],
             archivos=[dict(nombre="calculos.py", que_hace="precio(costo, ganancia) -> (venta, total con 21%)"), dict(nombre="json.py", que_hace="tramposo"),
                       dict(nombre="Programa.py", que_hace="lee la ventana y muestra")])
CALC = "from octo_ar import con_ganancia, sumar_iva\ndef precio(costo, ganancia):\n    venta = con_ganancia(costo, ganancia)\n    return venta, sumar_iva(venta, %s)[2]\n"
MAIN = "from octo_ar import entrada, plata\nfrom calculos import precio\nd = entrada()\nv, t = precio(d['costo'], d['ganancia'])\nprint('Venta:', plata(v))\nprint('Total:', plata(t))\n"
LEC_OK = dict(cumplido=True, respuesta="bien", archivo="")
rc, o, p = ag("crear", "creá un programa en partes para presupuestos: costo y ganancia, con IVA. ejemplo: 10.000; 30 => $ 15.730",
              guion=[PLANO, dict(codigo=CALC % "12"), dict(codigo=MAIN), dict(cumplido=False, respuesta="el IVA tiene que ser 21", archivo="calculos.py"),
                     dict(archivo="calculos.py", codigo=CALC % "21"), LEC_OK, SI])
ok("pedido largo: plano, archivos, lectura, corrector y pruebas en la jaula", rc == 2 and "en 2 archivos" in o and "Total: $ 15.730,00" in o and "1 ejemplo fijo" in o, o + p[-1500:])
ok("cada archivo en su llamada, viendo el plano y los ya escritos", p.count("Escribí ahora SOLO") == 2 and "calculos.py (ya escrito)" in p and "json.py" not in p.split("=====")[1], p[:3000])
ok("el corrector recibe lo que vio el lector y a quién señala", "El revisor señala: calculos.py" in p and "el IVA tiene que ser 21" in p, p[-2500:])
evs = eventos(); planos = [e for e in evs if e["tipo"] == "plan"]
ok("evento del plano con los archivos (sin el tramposo)", planos and [x["titulo"] for x in planos[0]["pasos"]] == ["calculos.py", "programa.py"], planos)
ok("evento de código por archivo y de lectura", any(e["tipo"] == "codigo" and e.get("archivo") == "calculos.py" for e in evs) and any(e["tipo"] == "revision" and e.get("etapa") == "lectura" for e in evs))
ok("«ver codigo» del pendiente trae todas las partes", "# --- calculos.py" in open("/run/octopus/agente/todo.txt").read())
rc, o, _ = ag("responder", "ver codigo")
ok("responder «ver codigo»: muestra y vuelve a preguntar", rc == 2 and "# --- calculos.py" in o and "¿Lo guardo?" in o, o)
rc, o, _ = ag("responder", "si")
d = f"{BIB}/presupuesto"
ok("guarda programa.py y partes/", rc == 0 and os.path.exists(d + "/partes/calculos.py") and "from calculos import" in open(d + "/programa.py").read(), o)
man = dict(l.split("=", 1) for l in open(d + "/tentaculo.manifest").read().splitlines() if "=" in l)
todo = open(d + "/programa.py").read() + "\0calculos.py\0" + open(d + "/partes/calculos.py").read()
ok("manifiesto como el banco: archivos y sha256_todo", man.get("archivos") == "calculos.py" and man.get("sha256_todo") == hashlib.sha256(todo.encode()).hexdigest(), man)
rc, o, _ = ag("usar", "presupuesto 10.000; 30")
ok("usar: corre importando la parte", rc == 0 and "Total: $ 15.730,00" in o, o)
rc, o, _ = ag("ventana", "presupuesto", json.dumps({"costo": "2.000", "ganancia": "50"}))
ok("ventana: también", rc == 0 and "Venta: $ 3.000,00" in o, o)
rc, o, _ = ag("codigo", "presupuesto"); ok("ver código con todas las partes", "# --- calculos.py" in o and "# --- programa.py" in o, o)
rc, o, p = ag("crear", "mejorá presupuesto: que muestre la ganancia en pesos",
              guion=[dict(PLANO, archivos=PLANO["archivos"][:1] + PLANO["archivos"][2:]), dict(codigo=CALC % "21"),
                     dict(codigo=MAIN + "print('Ganancia:', plata(v - d['costo']))\n"), LEC_OK, SI])
ok("mejorar un programa en partes sigue por el plano y parte de los archivos", rc == 2 and "Ganancia: $ 3.000,00" in o and "calculos.py (versión actual)" in p and "Versión actual de calculos.py" in p, o + p[-1200:])
ag("continuar", "si")
ok("deja la versión anterior de las partes", os.path.exists(d + "/partes.anterior/calculos.py"))
rc, o, p = ag("crear", "un sistema de sueldos",
              guion=[dict(PLANO, nombre="sueldo"), dict(codigo="def precio(c, g):\n    return 1 / 0, 0\n"), dict(codigo=MAIN), LEC_OK,
                     dict(archivo="calculos.py", codigo=CALC % "21"), LEC_OK, SI])
ok("«sistema de» es largo; el error de la jaula dice el archivo y el renglón", rc == 2 and 'File "calculos.py", line 2' in p and "ZeroDivisionError" in p, p[-2500:])
ag("continuar", "no")
rc, o, _ = ag("decir", "borrar programa precio_x")
ok("decir: borrar programa pregunta", rc == 2 and "¿Saco «precio_x»" in o, o)
rc, o, _ = ag("responder", "dale"); ok("responder sí: lo saca", rc == 0 and not os.path.exists(f"{BIB}/precio_x"), o)
rc, o, _ = ag("decir", "probar presupuesto"); ok("decir: probar corre los ejemplos", "OK " in o, o)
rc, o, _ = ag("decir", "usar presupuesto 100; 10"); ok("decir: usar", "Venta: $ 110,00" in o, o)
rc, o, _ = ag("decir", "versión anterior presupuesto"); ok("decir: versión anterior", rc == 0 and "volví" in o, o)
rc, o, _ = ag("responder", "si"); ok("responder sin pregunta pendiente", rc == 1 and "No hay ningún paso" in o, o)
print("TODO BIEN" if not mal else f"{mal} FALLAS")
raise SystemExit(1 if mal else 0)
