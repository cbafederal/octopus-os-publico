"""Ejercicios para que OCTOPUS practique solo. Cada uno trae un enunciado con números y nombres que cambian cada vez, y una solución de referencia que QUEDA ESCONDIDA:
a la jaula entran solo los datos, y lo que devuelve se compara afuera. Por eso no puede copiarse la respuesta. Autor: Nicolás Bergese."""
import datetime as F, random, re, unicodedata
E = {}
def ej(tema, como, *firma):
    """Los datos los arma 'como(r)'; la función decorada es la solución de referencia."""
    def d(f): E[f.__name__] = (tema, como, f, firma, f.__doc__); return f
    return d
NOM = "Ana Beto Carla Darío Elsa Fabio Gina Hugo Inés Julio Karina Luis Mora Nadia Omar Paula Quique Rocío Sergio Tania".split(); PRO = "yerba azúcar harina fideos aceite arroz leche queso pan café galletitas jabón lavandina funda cable cargador vidrio parlante".split()
pal = lambda r, a=3, b=7: [r.choice(PRO + [n.lower() for n in NOM]) for _ in range(r.randint(a, b))]
num = lambda r, a=1, b=200, n=(3, 8): [r.randint(a, b) for _ in range(r.randint(*n))]
ar = lambda x: f"{x:,.2f}".replace(",", "_").replace(".", ",").replace("_", ".")
llano = lambda t: "".join(c for c in unicodedata.normalize("NFD", t.lower()) if not unicodedata.combining(c))
@ej("números", lambda r: (r.randint(100, 99999), r.choice((21, 10.5, 27))), "precio", "iva")
def con_iva(p, i): "Devolvé el precio con el IVA sumado, redondeado a 2 decimales. 'iva' es el porcentaje."; return round(p * (1 + i / 100), 2)
@ej("números", lambda r: (r.randint(100, 9999), r.randint(5, 60)), "precio", "descuento")
def con_descuento(p, d): "Devolvé el precio con el porcentaje de descuento aplicado, redondeado a 2 decimales."; return round(p * (1 - d / 100), 2)
@ej("números", lambda r: (ar(r.uniform(1, 999999)),), "texto")
def leer_importe(t): "El texto es un importe escrito como en Argentina: el punto separa los miles y la coma los decimales, por ejemplo '1.234,56'. Devolvé el número (float)."; return float(t.replace(".", "").replace(",", "."))
@ej("números", lambda r: (round(r.uniform(1, 9999999), 2),), "numero")
def escribir_importe(x): "Devolvé el número escrito como en Argentina, con punto para los miles, coma para los decimales y siempre 2 decimales. Por ejemplo 1234.5 → '1.234,50'."; return ar(x)
@ej("números", lambda r: (r.randint(1000, 90000), r.randint(2, 12)), "total", "cuotas")
def cuotas_justas(t, c): "Repartí el total (entero) en esa cantidad de cuotas enteras lo más parejas posible, las más grandes primero. Devolvé la lista. La suma tiene que dar justo el total."; return [t // c + (i < t % c) for i in range(c)]
@ej("números", lambda r: (num(r),), "numeros")
def promedio(l): "Devolvé el promedio de la lista redondeado a 2 decimales."; return round(sum(l) / len(l), 2)
@ej("números", lambda r: (num(r),), "numeros")
def mediana(l): "Devolvé la mediana de la lista: el del medio al ordenarla, o el promedio de los dos del medio si la cantidad es par. Como float."; s = sorted(l); n = len(s); return float(s[n // 2]) if n % 2 else (s[n // 2 - 1] + s[n // 2]) / 2
@ej("números", lambda r: (r.randint(2, 300),), "n")
def es_primo(n): "Devolvé True si n es un número primo, y si no False."; return n > 1 and all(n % i for i in range(2, int(n ** .5) + 1))
@ej("números", lambda r: (r.randint(1, 3999),), "n")
def romano(n): "Devolvé el número n (de 1 a 3999) en números romanos."; s = ""; [s := s + t for v, t in ((1000, "M"), (900, "CM"), (500, "D"), (400, "CD"), (100, "C"), (90, "XC"), (50, "L"), (40, "XL"), (10, "X"), (9, "IX"), (5, "V"), (4, "IV"), (1, "I")) for _ in range(n // v) if not (n := n - v) < 0]; return s
@ej("textos", lambda r: (" ".join(pal(r)),), "texto")
def contar_palabras(t): "Devolvé un diccionario con cada palabra del texto y cuántas veces aparece."; d = {}; [d.__setitem__(p, d.get(p, 0) + 1) for p in t.split()]; return d
@ej("textos", lambda r: (r.choice(["Ñandú", "Pingüino", "Canción", "José de San Martín", "Árbol", "camión rápido", "Óscar"]),), "texto")
def sin_acentos(t): "Devolvé el texto en minúsculas y sin acentos ni diéresis. La ñ pasa a n."; return llano(t)
@ej("textos", lambda r: (" ".join(r.choice(NOM).lower() for _ in range(r.randint(2, 3))),), "nombre")
def nombre_propio(t): "Devolvé el nombre con la primera letra de cada palabra en mayúscula."; return " ".join(p.capitalize() for p in t.split())
@ej("textos", lambda r: (r.choice(["neuquen", "yerba", "reconocer", "Anita lava la tina", "somos", "octopus"]),), "texto")
def palindromo(t): "Devolvé True si el texto se lee igual al derecho y al revés, sin contar los espacios ni las mayúsculas; si no, False."; s = t.replace(" ", "").lower(); return s == s[::-1]
@ej("textos", lambda r: (f"Llamame al {r.randint(351, 354)}-{r.randint(1000000, 9999999)} o al {r.randint(3541, 3549)}-{r.randint(100000, 999999)}",), "texto")
def telefonos(t): "Devolvé la lista de teléfonos que hay en el texto, en orden. Un teléfono son 3 o 4 números, un guion y 6 o 7 números."; return re.findall(r"\b\d{3,4}-\d{6,7}\b", t)
@ej("textos", lambda r: (f"{r.choice(NOM).lower()}@{r.choice(['correo.com', 'mail.com.ar', 'sincorreo', ''])}",), "correo")
def correo_valido(t): "Devolvé True si el texto parece un correo: algo antes de una sola @ y, después, algo con al menos un punto en el medio. Si no, False."; return bool(re.fullmatch(r"[^@\s]+@[^@\s.]+(\.[^@\s.]+)+", t))
@ej("listas", lambda r: (pal(r, 5, 9),), "lista")
def sin_repetidos(l): "Devolvé la lista sin repetidos, conservando el orden en que aparecen por primera vez."; return list(dict.fromkeys(l))
@ej("listas", lambda r: ({r.choice(PRO): r.randint(1, 900) for _ in range(5)},), "ventas")
def ordenar_por_valor(d): "'ventas' es un diccionario producto → cantidad. Devolvé la lista de productos ordenada de mayor a menor cantidad; si empatan, por orden alfabético."; return [k for k, v in sorted(d.items(), key=lambda x: (-x[1], x[0]))]
@ej("listas", lambda r: (num(r, 1, 99, (5, 12)), r.randint(2, 4)), "lista", "n")
def partir_en_grupos(l, n): "Partí la lista en listas de n elementos, en orden; la última puede ser más corta. Devolvé la lista de listas."; return [l[i:i + n] for i in range(0, len(l), n)]
@ej("listas", lambda r: ([[r.choice(NOM), r.randint(1, 50) * 100] for _ in range(6)],), "movimientos")
def sumar_por_persona(m): "'movimientos' es una lista de [nombre, importe]. Devolvé un diccionario con el total de cada persona."; d = {}; [d.__setitem__(n, d.get(n, 0) + i) for n, i in m]; return d
@ej("listas", lambda r: (num(r), num(r)), "a", "b")
def en_las_dos(a, b): "Devolvé, ordenados de menor a mayor y sin repetir, los números que están en las dos listas."; return sorted(set(a) & set(b))
@ej("listas", lambda r: ([{"producto": r.choice(PRO), "cantidad": r.randint(0, 9), "minimo": r.randint(1, 6)} for _ in range(5)],), "stock")
def para_reponer(s): "Cada producto es un diccionario con 'producto', 'cantidad' y 'minimo'. Devolvé la lista de nombres de los que tienen una cantidad menor o igual al mínimo, en el mismo orden."; return [p["producto"] for p in s if p["cantidad"] <= p["minimo"]]
@ej("fechas", lambda r: ((F.date(2026, 1, 1) + F.timedelta(r.randint(0, 700))).isoformat(), r.randint(1, 400)), "fecha", "dias")
def sumar_dias(f, d): "'fecha' viene como 'AAAA-MM-DD'. Sumale esa cantidad de días y devolvela con la misma forma."; return (F.date.fromisoformat(f) + F.timedelta(d)).isoformat()
@ej("fechas", lambda r: ((F.date(2025, 1, 1) + F.timedelta(r.randint(0, 900))).isoformat(),), "fecha")
def dia_de_la_semana(f): "'fecha' viene como 'AAAA-MM-DD'. Devolvé el día de la semana en español, en minúsculas y con acento ('lunes', 'martes', 'miércoles'…)."; return "lunes martes miércoles jueves viernes sábado domingo".split()[F.date.fromisoformat(f).weekday()]
@ej("fechas", lambda r: ((F.date(2024, 1, 1) + F.timedelta(r.randint(0, 900))).strftime("%d/%m/%Y"),), "fecha")
def fecha_a_iso(f): "'fecha' viene como 'DD/MM/AAAA'. Devolvela como 'AAAA-MM-DD'."; return "-".join(f.split("/")[::-1])
@ej("fechas", lambda r: (r.randint(0, 200000),), "segundos")
def duracion(s): "Devolvé los segundos como 'H:MM:SS': las horas sin ceros adelante, y los minutos y segundos siempre con dos números."; return f"{s // 3600}:{s % 3600 // 60:02d}:{s % 60:02d}"
@ej("archivos", lambda r: ("producto;precio\n" + "\n".join(f"{p};{r.randint(1, 99)},{r.randint(10, 99)}" for p in pal(r, 3, 6)),), "texto")
def sumar_csv(t): "El texto es una tabla separada con ';' y la primera línea son los títulos. La columna 'precio' usa coma para los decimales. Devolvé la suma de los precios redondeada a 2 decimales."; return round(sum(float(l.split(";")[1].replace(",", ".")) for l in t.splitlines()[1:]), 2)
@ej("archivos", lambda r: ("\n".join(f"{k}={r.randint(1, 99)}" for k in dict.fromkeys(pal(r, 3, 6))) + "\n# comentario\n\n",), "texto")
def leer_config(t): "Cada línea del texto es 'clave=valor'. Las líneas vacías o que empiezan con # no cuentan. Devolvé un diccionario clave → valor, los dos como texto."; return dict(l.split("=", 1) for l in t.splitlines() if l.strip() and not l.startswith("#"))
@ej("archivos", lambda r: ([[n, r.randint(1, 99)] for n in pal(r, 2, 4)],), "filas")
def a_json(f): "Cada fila es [nombre, cantidad]. Devolvé un texto JSON con una lista de objetos {\"nombre\": ..., \"cantidad\": ...}, con los acentos escritos tal cual (sin \\u)."; import json; return json.dumps([{"nombre": a, "cantidad": b} for a, b in f], ensure_ascii=False)
TEMAS = sorted({v[0] for v in E.values()})
def armar(cual, semilla, casos=6):
    """{enunciado, firma, entradas (lo único que ve la jaula), esperado (queda afuera)}"""
    tema, como, f, firma, doc = E[cual]; r = random.Random(f"{cual}-{semilla}"); ent = [list(como(r)) for _ in range(casos)]
    import copy; esp = [f(*copy.deepcopy(e)) for e in ent]; m = f"{ent[0]!r}"[1:-1]
    return {"id": cual, "tema": tema, "enunciado": f"{doc}\nPor ejemplo: resolver({m}) → {esp[0]!r}", "firma": f"def resolver({', '.join(firma)}):", "entradas": ent, "esperado": esp}
