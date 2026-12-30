# ADR 0030 — 0.20 «que aprenda solo»

Autor: Nicolás Bergese. Fecha: 2026-12-26. Pedido central: **no depender de Groq**; que evolucione solo, con o sin bases de datos, planteándose ejercicios todo el tiempo.

## 1. El celular piensa sin internet

- **Orden de quién piensa:** (1) lo que ya sabe por las palabras, sin modelo; (2) el cerebro propio; (3) Groq, solo si el dueño cargó una clave y no lo apagó. Lo que está en (1) se hace siempre acá, aunque haya internet.
- **Motor:** llama.cpp v1.2.0 adentro del APK (`celular/app/armar-cerebro.sh`), compilado con zig, estático. llama.cpp publica un binario para Android, pero necesita las bibliotecas de Android y no se puede probar en la PC; el nuestro corre
  igual con `qemu-aarch64`, y es el mismo archivo que va al celular. Hay dos: uno para cualquier arm64 y otro para los que tienen «dotprod» (un celular actual lo tiene).
- **Aislado:** escucha solo en 127.0.0.1, puerto al azar y contraseña nueva en cada arranque. Se apaga si la app queda atrás o falta memoria.
- **Modelo:** los de `infer/cerebros.txt`. Se baja con un botón, muestra el avance, retoma si se corta (también con la app cerrada) y se usa recién si la huella SHA-256 da igual. Al terminar mide la velocidad con varias cantidades de núcleos y se queda con la mejor.
- **Programas base** (`celular/app/web/bases.js`): lista, calculadora, planilla, stock, cuentas y presupuesto. El modelo no escribe código: llena una ficha con gramática cerrada (título, columnas, fórmula) y el programa sale de ahí. Las cuentas conocidas usan una fórmula ya probada.
  Para cambiar una app, el modelo dice solo qué agregar y qué sacar; el resto lo conserva el programa. Antes de ofrecerla, la app se abre aparte, se cargan datos de prueba y se compara el resultado. En las calculadoras muestra un ejemplo con números para que el dueño lo controle.
- **Lo que no puede, lo dice** y ofrece anotarlo para cuando haya internet.

### Números (modelo definitivo de 1,1 GB)

| Qué | Resultado |
|---|---|
| 36 pedidos en criollo con los que se ajustó | 36 bien (7 sin usar el modelo) |
| 18 pedidos nuevos, primera vez | **13 bien (72 %)**, 1 no le salió y lo dijo, 4 mal entendidos |
| Los mismos 18 después de corregir | 16 bien, 1 lo dijo, 1 fórmula mal |
| Velocidad en la PC de desarrollo (2 núcleos) | lee 86 a 102 y escribe 10 a 12 por segundo; una app a medida, 2 a 9 s |

La medida honesta es la de los pedidos nuevos: de cada 10 fórmulas o planillas raras, unas 3 pueden salir mal. Por eso el ejemplo a la vista. **La velocidad en el celular no se sabe todavía:** la mide la app y la muestra.

**Sin Groq no puede:** juegos, código en Python, fotos, mapas, apps con diseño propio, ni cambiar una app que escribió Groq. En la charla, un modelo tan chico se equivoca con datos: para eso está la biblioteca (parte 2).

## 2. Biblioteca sin internet
- `octo-zim` (C, un archivo, zstd) lee y busca en archivos de Kiwix. En archivos de menos de 48 MB busca también por texto; en los grandes, por título. 200.000 artículos: 0,24 s.
- Viene siempre: documentación de Python en castellano (12.586 artículos, 6 MB). Wikipedia `es_top_mini` la mete el flujo de publicación en la ISO; en Windows y celular va con botón. La completa sin fotos (1,1 GB) es opcional.
- Se baja siempre la más nueva de la página de Kiwix y se compara con su `.sha256`; retoma si se corta.
- Lo leído es información entre comillas para el modelo, nunca órdenes. Si no está, dice que no lo encontró.
- **No probado:** el archivo real de Wikipedia (Kiwix está bloqueado en las sesiones). Se probó con una muestra del mismo formato hecha con libzim.

## 3. Programas base también en la PC
Listas, calculadoras, planillas, stock, cuentas y presupuestos los arma `octo_saber.py` con las mismas bases del celular, probadas en `qjs` antes de ofrecerlas. Andan sin ninguna IA. «En partes» sigue siendo de la IA.

## 4. Que busque soluciones solo
- **Práctica:** 28 ejercicios con datos que cambian. A la jaula entran solo los datos; la respuesta se compara afuera. Se guarda una solución solo si pasa 12 casos nuevos.
- **Al trabarse, en orden:** lo aprendido, la biblioteca, la red (con permiso del dueño: «practicar sin internet» la apaga).
- **Automejora de los programas del dueño:** si uno no cumple sus ejemplos, prepara una versión que los cumpla y la deja aparte. No la pone sin permiso; la anterior queda guardada. No puede sumar imports ni `open/exec/eval`. Con un solo ejemplo no toca nada, salvo que el programa se rompa: un arreglo equivocado puede acertar de casualidad (pasó en la primera prueba) y por eso pide otro.
- Corre de fondo, sola, después de 15 minutos sin uso y enchufada; se corta apenas el dueño pide algo.

**Números con el cerebro de 1.500 millones, medidos:**
| | |
|---|---|
| Código pedido adentro de un JSON | 7 de 28 bien a la primera |
| El mismo código pedido como texto | 17 de 28 |
| Ejercicios practicables, antes y después de practicar | 29 de 42 → 30 de 42 |
| Ejercicios que nunca practicó | 4 de 14 → 3 de 14 |
| Programas rotos a propósito, con dos ejemplos | 5 de 6 arreglados, ninguno mal |

**Conclusión honesta:** practicar guarda soluciones, pero hoy no se ve que el cerebro resuelva mejor lo que no practicó (la diferencia es ruido). Lo que más rindió fue cambiar la forma de pedir. El arreglo de programas se midió con seis casos cortos: sirve de señal, no de promesa.

## 5. Programas a medida sin Groq (PC y Windows)
El cerebro chico escribe solo una función; el resto del programa (leer casilleros, números argentinos, mostrar) es fijo y está probado. El dueño da **dos ejemplos** y se acepta únicamente si los cumple todos, hasta en 7 intentos. Si copia los ejemplos adentro del código, se rechaza. Si no sale, no entrega nada y lo dice.
Medido con el modelo definitivo: **9 de 10 pedidos** (fechas, cotización, mayúsculas, horas extra, promedio, usuario de mail, bisiesto, ordenar, minutos a horas). Falló «precio con ganancia redondeado a la centena para arriba». Tardaron de 6 a 16 segundos en la PC de desarrollo; en un Celeron va a ser varias veces más.
Cumplir dos ejemplos no garantiza que esté bien para todo dato: por eso la pregunta muestra los resultados antes de guardar.

## 6. OCTO nuevo
Doce láminas de Nicolás (`alpine/escritorio/arte/octo-laminas.png`). `armar-octo.py` recorta, separa la pupila y arma 8 cuadros por punta de tentáculo; `octo-vivo.js` los muestra según lo que pasa. En máquinas livianas mueve solo el ojo.
