# test_octo_ar.py
# ============================================================
import contextlib
import io
import json
import sys
import unittest
from unittest import mock
from decimal import Decimal
from datetime import date

from octo_ar import (
    leer_numero, plata, numero, sumar_iva, sacar_iva,
    porcentaje, con_ganancia, con_margen, leer_fecha, entrada,
)


class TestLeerNumero(unittest.TestCase):
    def test_basico_entero(self):
        self.assertEqual(leer_numero("1234"), Decimal("1234"))

    def test_miles_con_punto(self):
        self.assertEqual(leer_numero("15.000"), Decimal("15000"))

    def test_miles_dos_grupos(self):
        self.assertEqual(leer_numero("1.234.567"), Decimal("1234567"))

    def test_coma_decimal(self):
        self.assertEqual(leer_numero("1,5"), Decimal("1.5"))

    def test_punto_decimal_simple(self):
        self.assertEqual(leer_numero("1.5"), Decimal("1.5"))

    def test_punto_decimal_cuatro_digitos(self):
        self.assertEqual(leer_numero("1234.56"), Decimal("1234.56"))

    def test_mixto_miles_y_coma(self):
        self.assertEqual(leer_numero("1.234,56"), Decimal("1234.56"))

    def test_con_simbolo_pesos(self):
        self.assertEqual(leer_numero("$ 2.500,50"), Decimal("2500.50"))

    def test_con_palabra_pesos(self):
        self.assertEqual(leer_numero("2500 pesos"), Decimal("2500"))

    def test_con_pesos_y_simbolo(self):
        self.assertEqual(leer_numero("$ 1.500 pesos"), Decimal("1500"))

    def test_negativo(self):
        self.assertEqual(leer_numero("-1500"), Decimal("-1500"))

    def test_negativo_con_miles(self):
        self.assertEqual(leer_numero("- $ 1.234,56"), Decimal("-1234.56"))

    def test_espacios_internos(self):
        self.assertEqual(leer_numero("  1.234,56  "), Decimal("1234.56"))

    def test_cero(self):
        self.assertEqual(leer_numero("0"), Decimal("0"))

    def test_cero_decimal(self):
        self.assertEqual(leer_numero("0,00"), Decimal("0.00"))

    def test_punto_invalido_cuatro_digitos_decimal(self):
        # 1.234.56: el segundo punto no tiene 3 dígitos -> inválido
        with self.assertRaises(ValueError):
            leer_numero("1.234.56")

    def test_texto_no_numerico(self):
        with self.assertRaises(ValueError):
            leer_numero("abc")

    def test_vacio(self):
        with self.assertRaises(ValueError):
            leer_numero("")

    def test_solo_espacios(self):
        with self.assertRaises(ValueError):
            leer_numero("   ")

    def test_solo_simbolo(self):
        with self.assertRaises(ValueError):
            leer_numero("$")

    def test_solo_pesos(self):
        with self.assertRaises(ValueError):
            leer_numero("pesos")

    def test_dos_comas(self):
        with self.assertRaises(ValueError):
            leer_numero("1,2,3")

    def test_empieza_con_punto(self):
        with self.assertRaises(ValueError):
            leer_numero(".5")

    def test_termina_con_coma(self):
        with self.assertRaises(ValueError):
            leer_numero("5,")

    def test_doble_punto(self):
        with self.assertRaises(ValueError):
            leer_numero("1..234")

    def test_none(self):
        with self.assertRaises(ValueError):
            leer_numero(None)

    def test_no_string(self):
        with self.assertRaises(ValueError):
            leer_numero(123)

    def test_grupo_miles_mal_formado(self):
        # 12.34.567: el primer grupo tiene 2 dígitos
        with self.assertRaises(ValueError):
            leer_numero("12.34.567")


class TestPlata(unittest.TestCase):
    def test_redondeo_half_up(self):
        self.assertEqual(plata(Decimal("1.005")), "$ 1,01")

    def test_redondeo_half_up_negativo(self):
        self.assertEqual(plata(Decimal("-1.005")), "- $ 1,01")

    def test_entero(self):
        self.assertEqual(plata(Decimal("1500")), "$ 1.500,00")

    def test_miles_y_centavos(self):
        self.assertEqual(plata(Decimal("1234.5")), "$ 1.234,50")

    def test_cero(self):
        self.assertEqual(plata(Decimal("0")), "$ 0,00")

    def test_desde_int(self):
        self.assertEqual(plata(1500), "$ 1.500,00")

    def test_desde_string(self):
        self.assertEqual(plata("1.234,56"), "$ 1.234,56")

    def test_float_exacto(self):
        self.assertEqual(plata(1.005), "$ 1,01")


class TestNumero(unittest.TestCase):
    def test_default_dos_decimales(self):
        self.assertEqual(numero(Decimal("1234.5")), "1.234,50")

    def test_sin_decimales(self):
        self.assertEqual(numero(Decimal("1234.56"), decimales=0), "1.235")

    def test_negativo(self):
        self.assertEqual(numero(Decimal("-1234.5")), "-1.234,50")

    def test_decimales_invalidos(self):
        with self.assertRaises(ValueError):
            numero(Decimal("1"), decimales=-1)

    def test_redondeo_half_up(self):
        self.assertEqual(numero(Decimal("1.005")), "1,01")

    def test_cero(self):
        self.assertEqual(numero(Decimal("0")), "0,00")


class TestIVA(unittest.TestCase):
    def test_sumar_iva_21(self):
        neto, iva, total = sumar_iva(Decimal("100"))
        self.assertEqual(neto, Decimal("100.00"))
        self.assertEqual(iva, Decimal("21.00"))
        self.assertEqual(total, Decimal("121.00"))

    def test_sumar_iva_105(self):
        neto, iva, total = sumar_iva(Decimal("100"), 10.5)
        self.assertEqual(iva, Decimal("10.50"))
        self.assertEqual(total, Decimal("110.50"))

    def test_sumar_iva_redondeo(self):
        neto, iva, total = sumar_iva(Decimal("10.03"), 21)
        self.assertEqual(neto + iva, total)

    def test_sumar_iva_consistencia(self):
        for v in ["1", "7.77", "99.99", "1234.56", "0.01"]:
            neto, iva, total = sumar_iva(Decimal(v))
            self.assertEqual(neto + iva, total)

    def test_sacar_iva_21(self):
        neto, iva, total = sacar_iva(Decimal("121"))
        self.assertEqual(neto, Decimal("100.00"))
        self.assertEqual(iva, Decimal("21.00"))
        self.assertEqual(total, Decimal("121.00"))

    def test_sacar_iva_consistencia(self):
        for v in ["121", "110.50", "1234.56", "0.01"]:
            neto, iva, total = sacar_iva(Decimal(v))
            self.assertEqual(neto + iva, total)

    def test_tasa_negativa(self):
        with self.assertRaises(ValueError):
            sumar_iva(Decimal("100"), -5)

    def test_sacar_iva_tasa_negativa(self):
        with self.assertRaises(ValueError):
            sacar_iva(Decimal("100"), -1)


class TestPorcentaje(unittest.TestCase):
    def test_porcentaje_simple(self):
        self.assertEqual(porcentaje(Decimal("100"), 21), Decimal("21.00"))

    def test_porcentaje_redondeo(self):
        self.assertEqual(porcentaje(Decimal("10.03"), 21), Decimal("2.11"))

    def test_porcentaje_cero(self):
        self.assertEqual(porcentaje(Decimal("100"), 0), Decimal("0.00"))

    def test_con_ganancia(self):
        self.assertEqual(con_ganancia(Decimal("100"), 30), Decimal("130.00"))

    def test_con_ganancia_redondeo(self):
        self.assertEqual(con_ganancia(Decimal("99.99"), 30), Decimal("129.99"))

    def test_con_margen(self):
        # costo 70, margen 30% sobre venta -> venta = 100
        self.assertEqual(con_margen(Decimal("70"), 30), Decimal("100.00"))

    def test_con_margen_invalido(self):
        with self.assertRaises(ValueError):
            con_margen(Decimal("70"), 100)

    def test_con_margen_negativo(self):
        with self.assertRaises(ValueError):
            con_margen(Decimal("70"), -5)


class TestFecha(unittest.TestCase):
    def test_fecha_valida(self):
        self.assertEqual(leer_fecha("25/12/2024"), date(2024, 12, 25))

    def test_fecha_un_digito(self):
        self.assertEqual(leer_fecha("1/2/2024"), date(2024, 2, 1))

    def test_fecha_invalida_mes(self):
        with self.assertRaises(ValueError):
            leer_fecha("31/02/2024")

    def test_fecha_formato_iso(self):
        with self.assertRaises(ValueError):
            leer_fecha("2024-12-25")

    def test_fecha_vacia(self):
        with self.assertRaises(ValueError):
            leer_fecha("")

    def test_fecha_no_string(self):
        with self.assertRaises(ValueError):
            leer_fecha(20241225)


class TestEntrada(unittest.TestCase):
    def leer(self, **campos):
        with mock.patch.object(sys, "argv", ["p", json.dumps(campos)]):
            return entrada()

    def test_tipos(self):
        d = self.leer(a=dict(tipo="plata", valor="$ 15.000"), b=dict(tipo="porcentaje", valor="10,5%"), c=dict(tipo="fecha", valor="2026-12-16"),
                      d=dict(tipo="si_no", valor="si"), e=dict(tipo="texto", valor=" hola "), f=dict(tipo="numero", valor=""))
        self.assertEqual(d, dict(a=Decimal(15000), b=Decimal("10.5"), c=date(2026, 12, 16), d=True, e="hola", f=None))

    def test_error_explica(self):
        out = io.StringIO()
        with self.assertRaises(SystemExit) as s, contextlib.redirect_stdout(out):
            self.leer(a=dict(tipo="plata", valor="1.234.56", etiqueta="Precio"), b=dict(tipo="texto", valor="", etiqueta="Cliente", obligatorio=True))
        self.assertEqual(s.exception.code, 2)
        self.assertIn("Precio", out.getvalue()); self.assertIn("Cliente: falta", out.getvalue())


if __name__ == "__main__":
    unittest.main()