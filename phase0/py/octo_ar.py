# ============================================================
# octo_ar.py
# Módulo de utilidades numéricas y de formato para OCTOPUS OS.
# Solo biblioteca estándar. Usa Decimal, nunca float.
# Autor: DeepSeek a pedido de Nicolás Bergese; revisado e integrado (entrada(), float en tasas) por Claude.
# ============================================================

from decimal import Decimal, ROUND_HALF_UP, InvalidOperation
from datetime import date
import json
import re
import sys

__all__ = [
    "leer_numero", "plata", "numero", "sumar_iva", "sacar_iva",
    "porcentaje", "con_ganancia", "con_margen", "leer_fecha", "entrada", "porciento", "archivo",
]

def _sin_input(*_a):
    raise RuntimeError("Este programa no puede pedir datos con input(): los datos llegan solos con d = entrada().")


import builtins
builtins.input = _sin_input

_CENTAVOS = Decimal("0.01")
_UNIDAD = Decimal("1")


def _a_decimal(valor):
    """Convierte int/str/Decimal a Decimal sin pasar por float."""
    if isinstance(valor, Decimal):
        return valor
    if isinstance(valor, bool):
        raise ValueError("No se acepta un booleano como número.")
    if isinstance(valor, int):
        return Decimal(valor)
    if isinstance(valor, str):
        return leer_numero(valor)
    if isinstance(valor, float):
        return Decimal(str(valor))      # 10.5 escrito en el programa vale 10.5 exacto
    raise ValueError(f"Tipo no soportado para número: {type(valor).__name__}")


def _redondear(n):
    return n.quantize(_CENTAVOS, rounding=ROUND_HALF_UP)


def _no_entiendo(texto):
    return f"no entiendo «{str(texto).strip()[:40]}» como número. Escribilo así: 15.000 o 1.234,56"


def leer_numero(texto):
    """
    Convierte un texto en Decimal.
    Acepta $, espacios, signo menos y la palabra 'pesos'.
    Reglas:
      - Punto seguido de exactamente 3 dígitos = separador de miles.
      - Coma = separador decimal.
      - Punto que NO va seguido de exactamente 3 dígitos = decimal.
      - No se adivina: formatos ambiguos o inválidos -> ValueError.
    """
    if texto is None:
        raise ValueError("Texto vacío: no se puede leer un número.")
    if not isinstance(texto, str):
        raise ValueError("leer_numero espera un string.")

    s = texto.strip()
    if not s:
        raise ValueError("Texto vacío: no se puede leer un número.")

    if re.search(r"(?i)(us\$|u\$s|usd|d[oó]lar)", s):
        raise ValueError("está en dólares: pasalo a pesos primero.")
    # Formas de escribir plata: "ARS 15.000", "15.000 pesos", "$15.000.-", "15 mil", "2,5 millones"
    s = re.sub(r"(?i)\b(ars|pesos?)\b", "", s)
    s = s.replace("$", "").replace("\u00a0", " ").strip()
    s = re.sub(r"[.,]-$", "", s)
    m = re.fullmatch(r"(?i)(.+?)\s*(mil|mill[oó]n|millones)", s)
    if m:
        return leer_numero(m.group(1)) * (1000 if m.group(2).lower() == "mil" else 1000000)
    s = s.replace(" ", "")

    if not s:
        raise ValueError(_no_entiendo(texto))

    # Signo
    negativo = False
    if s.startswith("-"):
        negativo = True
        s = s[1:]
    elif s.startswith("+"):
        s = s[1:]
    if not s:
        raise ValueError(_no_entiendo(texto))

    # Validar caracteres permitidos
    if not re.fullmatch(r"[0-9.,]+", s):
        raise ValueError(_no_entiendo(texto))

    # No puede empezar ni terminar con separador
    if s[0] in ".," or s[-1] in ".,":
        raise ValueError(_no_entiendo(texto))

    # No puede haber dos separadores seguidos
    if re.search(r"[.,]{2}", s):
        raise ValueError(_no_entiendo(texto))

    # Regla del punto: punto seguido de exactamente 3 dígitos = miles.
    # Si hay comas, la coma es el separador decimal y los puntos son miles.
    tiene_coma = "," in s
    tiene_punto = "." in s

    if tiene_coma and tiene_punto:
        # La coma debe ser el separador decimal: solo una coma, y después
        # de la coma no puede haber puntos.
        if s.count(",") != 1:
            raise ValueError(_no_entiendo(texto))
        parte_entera, parte_dec = s.split(",")
        if "." in parte_dec:
            raise ValueError(_no_entiendo(texto))
        # Los puntos de la parte entera deben ser separadores de miles válidos
        if not _miles_validos(parte_entera):
            raise ValueError(_no_entiendo(texto))
        normalizado = parte_entera.replace(".", "") + "." + parte_dec
    elif tiene_coma:
        # Solo comas: debe haber una sola, como separador decimal.
        if s.count(",") != 1:
            raise ValueError(_no_entiendo(texto))
        parte_entera, parte_dec = s.split(",")
        if not parte_entera.isdigit() or not parte_dec.isdigit():
            raise ValueError(_no_entiendo(texto))
        normalizado = parte_entera + "." + parte_dec
    elif tiene_punto:
        # Solo puntos. Cada punto debe ir seguido de exactamente 3 dígitos
        # para ser separador de miles. Si no, es decimal (y debe haber uno solo).
        if _miles_validos(s):
            normalizado = s.replace(".", "")
        else:
            # Puede ser un único punto decimal
            if s.count(".") != 1:
                raise ValueError(_no_entiendo(texto))
            parte_entera, parte_dec = s.split(".")
            if not parte_entera.isdigit() or not parte_dec.isdigit():
                raise ValueError(_no_entiendo(texto))
            normalizado = s
    else:
        if not s.isdigit():
            raise ValueError(_no_entiendo(texto))
        normalizado = s

    try:
        valor = Decimal(normalizado)
    except InvalidOperation:
        raise ValueError(_no_entiendo(texto))

    if negativo:
        valor = -valor
    return valor


def _miles_validos(parte):
    """True si 'parte' es solo dígitos o grupos de miles con punto."""
    if not parte:
        return False
    if "." not in parte:
        return parte.isdigit()
    grupos = parte.split(".")
    if not grupos[0].isdigit() or len(grupos[0]) == 0:
        return False
    if len(grupos[0]) > 3:
        return False
    for g in grupos[1:]:
        if len(g) != 3 or not g.isdigit():
            return False
    return True


def plata(n):
    """Formatea como '$ 1.234,50' con ROUND_HALF_UP."""
    n = _redondear(_a_decimal(n))
    negativo = n < 0
    if negativo:
        n = -n
    entero, dec = _partir(n)
    cuerpo = f"{_miles(entero)},{dec}"
    return f"- $ {cuerpo}" if negativo else f"$ {cuerpo}"


def numero(n, decimales=2):
    """Formatea como '1.234,50' con la cantidad de decimales pedida."""
    if not isinstance(decimales, int) or decimales < 0:
        raise ValueError("decimales debe ser un entero >= 0.")
    n = _a_decimal(n)
    cuant = Decimal(1).scaleb(-decimales)
    n = n.quantize(cuant, rounding=ROUND_HALF_UP)
    negativo = n < 0
    if negativo:
        n = -n
    entero, dec = _partir(n, decimales)
    cuerpo = _miles(entero)
    if decimales > 0:
        cuerpo += "," + dec
    return f"-{cuerpo}" if negativo else cuerpo


def porciento(p):
    """30 -> '30%'; 10.5 -> '10,5%'."""
    p = _a_decimal(p)
    return format(p.normalize(), "f").replace(".", ",") + "%"


def _partir(n, decimales=2):
    """Devuelve (parte_entera_str, parte_decimal_str) de un Decimal >= 0."""
    s = format(n, "f")
    if "." in s:
        entero, dec = s.split(".")
    else:
        entero, dec = s, ""
    dec = (dec + "0" * decimales)[:decimales]
    return entero, dec


def _miles(entero):
    """Agrupa dígitos con puntos cada 3, de derecha a izquierda."""
    out = []
    while len(entero) > 3:
        out.append(entero[-3:])
        entero = entero[:-3]
    out.append(entero)
    return ".".join(reversed(out))


def _tasa(tasa):
    t = _a_decimal(tasa)
    if t < 0:
        raise ValueError("La tasa de IVA no puede ser negativa.")
    return t


def sumar_iva(neto, tasa=21):
    """
    Devuelve (neto, iva, total) con neto + iva == total exactamente.
    El IVA se redondea a centavos y el total se calcula como neto + iva.
    """
    neto = _redondear(_a_decimal(neto))
    t = _tasa(tasa)
    iva = _redondear(neto * t / Decimal(100))
    total = neto + iva
    return neto, iva, total


def sacar_iva(final, tasa=21):
    """
    Devuelve (neto, iva, total) a partir del total con IVA incluido.
    neto = final / (1 + tasa/100), redondeado a centavos.
    iva = final - neto (para que neto + iva == total exactamente).
    """
    final = _redondear(_a_decimal(final))
    t = _tasa(tasa)
    divisor = Decimal(1) + t / Decimal(100)
    neto = _redondear(final / divisor)
    iva = final - neto
    return neto, iva, final


def porcentaje(n, p):
    """Devuelve el p% de n, redondeado a centavos."""
    n = _a_decimal(n)
    p = _a_decimal(p)
    return _redondear(n * p / Decimal(100))


def con_ganancia(costo, p):
    """Precio de venta aplicando p% de ganancia SOBRE EL COSTO."""
    costo = _redondear(_a_decimal(costo))
    p = _a_decimal(p)
    return _redondear(costo * (Decimal(1) + p / Decimal(100)))


def con_margen(costo, p):
    """
    Precio de venta con p% de margen SOBRE EL PRECIO DE VENTA.
    venta = costo / (1 - p/100). p debe ser < 100.
    """
    costo = _redondear(_a_decimal(costo))
    p = _a_decimal(p)
    if p >= Decimal(100):
        raise ValueError("El margen debe ser menor a 100%.")
    if p < 0:
        raise ValueError("El margen no puede ser negativo.")
    return _redondear(costo / (Decimal(1) - p / Decimal(100)))


def leer_fecha(texto):
    """Lee 'día/mes/año' y devuelve datetime.date."""
    if not isinstance(texto, str):
        raise ValueError("leer_fecha espera un string.")
    s = texto.strip()
    if not s:
        raise ValueError("Fecha vacía.")
    m = re.fullmatch(r"(\d{1,2})/(\d{1,2})/(\d{4})", s)
    if not m:
        raise ValueError(f"Formato de fecha inválido (usá día/mes/año): {texto!r}")
    dia, mes, anio = (int(x) for x in m.groups())
    try:
        return date(anio, mes, dia)
    except ValueError as e:
        raise ValueError(f"Fecha inválida: {texto!r} ({e})")


def archivo():
    """Ruta del archivo que eligió el dueño al usar el programa (solo lectura), o None si no eligió ninguno."""
    import os
    return os.environ.get("OCTO_ARCHIVO") or None


def _leer_tabla(texto, c, errores):
    """'Cable | 1.500 | 10 // Ficha | 800 | 4' -> [{"producto": "Cable", "precio": Decimal(1500), ...}, ...]. Las filas vacías no cuentan."""
    columnas, filas = c.get("columnas") or [], []
    for i, linea in enumerate(re.split(r"\s*//\s*|\n", texto), 1):
        celdas = [x.strip() for x in linea.split("|")]
        if not any(celdas):
            continue
        if len(celdas) > len(columnas):
            errores.append(f"{c.get('etiqueta', 'Tabla')}, fila {i}: sobran datos (van {len(columnas)} por fila).")
            continue
        fila = {}
        for n, col in enumerate(columnas):
            v, t = celdas[n] if n < len(celdas) else "", col["tipo"]
            try:
                if t in ("plata", "numero", "porcentaje"):
                    if not v:
                        raise ValueError("falta completarlo.")
                    v = leer_numero(v.replace("%", ""))
                    if v < 0 and not c.get("negativos"):
                        raise ValueError("no puede ser negativo.")
                elif t == "fecha":
                    v = leer_fecha(v) if v else None
                fila[col["id"]] = v
            except ValueError as e:
                errores.append(f"{c.get('etiqueta', 'Tabla')}, fila {i}, {col.get('etiqueta', col['id'])}: {e}")
        filas.append(fila)
    return filas


def entrada():
    """
    Lo que completó el dueño en la ventana, ya convertido según el tipo de cada campo:
    plata, numero y porcentaje -> Decimal; fecha -> date; si_no -> bool; texto y opcion -> str; tabla -> lista de filas (dict por columna).
    Un campo opcional vacío vale None. Si algo está mal escrito, lo explica y termina.
    """
    try:
        campos = json.loads(sys.argv[1]) if len(sys.argv) > 1 else {}
        if not isinstance(campos, dict) or not all(isinstance(c, dict) and "tipo" in c and "valor" in c for c in campos.values()):
            raise ValueError
    except ValueError:
        print("Los datos no llegaron como los espera el programa. Abrilo desde Mis programas o con: usar NOMBRE DATO")
        sys.exit(2)
    datos, errores = {}, []
    for clave, c in campos.items():
        tipo, valor = c["tipo"], str(c["valor"]).strip()
        try:
            if tipo == "tabla":
                datos[clave] = _leer_tabla(valor, c, errores)
                if not datos[clave] and c.get("obligatorio") and not errores:
                    raise ValueError("cargá por lo menos una fila.")
            elif tipo == "si_no":
                datos[clave] = valor.lower() in ("si", "sí", "true", "1", "s")
            elif not valor:
                if c.get("obligatorio"):
                    raise ValueError("falta completarlo.")
                datos[clave] = None
            elif tipo in ("plata", "numero", "porcentaje"):
                datos[clave] = leer_numero(valor.replace("%", ""))
                if datos[clave] < 0 and not c.get("negativos"):
                    raise ValueError("no puede ser negativo.")
            elif tipo == "fecha":
                iso = re.fullmatch(r"(\d{4})-(\d{2})-(\d{2})", valor)
                datos[clave] = leer_fecha("/".join(reversed(iso.groups())) if iso else valor)
            else:
                datos[clave] = valor
        except ValueError as e:
            errores.append(f"{c.get('etiqueta', clave)}: {e}")
    if errores:
        print("\n".join(errores))
        sys.exit(2)
    return datos


class _NoExiste:
    """Un nombre que octo_ar no tiene. Importarlo sin usarlo no rompe el programa; usarlo dice qué hay en su lugar."""

    def __init__(self, nombre):
        self.__dict__["_n"] = nombre

    def _avisar(self, *_a, **_k):
        hay = [k for k, v in globals().items() if callable(v) and not k.startswith("_") and getattr(v, "__module__", "") == __name__]
        raise NameError("octo_ar no tiene «%s». Tiene: %s. Los datos del dueño ya vienen convertidos en entrada()." % (self.__dict__["_n"], ", ".join(hay)))

    __call__ = __getattr__ = __str__ = __repr__ = __format__ = __bool__ = __iter__ = __getitem__ = __eq__ = __add__ = __radd__ = _avisar
    __hash__ = None


def __getattr__(nombre):
    if nombre.startswith("_"):
        raise AttributeError(nombre)
    return _NoExiste(nombre)
