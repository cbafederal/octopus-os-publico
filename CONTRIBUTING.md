# Cómo aportar a OCTOPUS

No hace falta saber programar. Elegí el camino que te quede cómodo.

| Querés… | Hacé esto |
|---|---|
| Contar una falla | Issue → **Algo anduvo mal** |
| Contar cómo anduvo en tu PC | Issue → **Lo probé en mi máquina** |
| Proponer una idea | Issue → **Tengo una idea** |
| Mandar código, un diseño o un análisis | Un aporte, como se explica abajo |

## Mandar un aporte

1. Hacé un **fork** y creá una rama desde `main`.
2. Creá la carpeta `aportes/nombre-corto/` y copiá adentro [la plantilla](aportes/PLANTILLA.md) como `LEEME.md`.
3. Poné tus archivos ahí. **No cambies el resto del sistema:** si tu idea toca otro archivo, decí cuál y cómo en el `LEEME.md`, o agregá un `.patch`.
4. Abrí un **pull request** a `main` y completá la lista.

Va en una carpeta aparte para poder leerlo y probarlo sin riesgo. Si el cambio es chico y claro (una falta de ortografía, un arreglo de pocos renglones), mandalo directo sobre el archivo.

## Qué pasa después

1. **Control automático:** busca claves, archivos prohibidos y que el código compile.
2. **Revisión:** se lee completo, se contrasta con lo que ya hay y se prueba en una máquina virtual. La hace Nicolás con ayuda de Claude.
3. **Respuesta escrita** en `aportes/tu-aporte/REVISION.md`: qué se toma, qué se adapta, qué no y por qué.
4. **Integración:** lo que entra se adapta al sistema, y tu nombre queda en [COOPERADORES](COOPERADORES.md).

La decisión final es de Nicolás. Un «no» viene siempre con el motivo.

## Reglas que no se negocian

- **Tiene que andar en un Celeron con 4 GB de RAM.**
- **Todo cambio del sistema pasa por el permiso del dueño** y se puede deshacer. Nada de consola libre para la IA.
- **Sin internet primero.** Internet mejora, no es requisito.
- **El dibujo del pulpo no se cambia.** Mirá [MARCA](MARCA.md).
- **Nada hecho por una persona se presenta como creado por la IA de OCTOPUS.** Las reparaciones que vienen puestas figuran como «de fábrica».
- **Decí qué probaste de verdad y qué falta.** Una prueba que falla también sirve.
- **Sin claves, datos personales ni código sin licencia clara.**

## La mejor forma de empezar: enseñale una reparación

OCTOPUS arregla 30 de 30 roturas de nuestra lista, pero solo 3 de 15 de las que no conocía. Buscamos roturas reales:

1. Contá qué se rompió, cómo repetirlo y cómo se nota que quedó bien.
2. Si sabés, agregá el arreglo.
3. La prueba está en `phase0/tests/autorreparar/adentro.sh`: cada rotura es un renglón. El que repara es `phase0/cuida/octo-cuida.c`.

## Probar en tu PC

En Linux, con `qemu-system-x86_64`, desde `phase0/`:

```sh
tests/solucion/probar.py BINARIO        # el probador de soluciones
tests/autorreparar/qemu.sh CARPETA_ISO  # rompe el sistema y cuenta qué arregla
```

Al mandar un aporte aceptás el [acuerdo de aportes](CLA.md).

*In English: issues and pull requests in English are welcome. Put your work in `aportes/your-topic/` and fill in the template.*
