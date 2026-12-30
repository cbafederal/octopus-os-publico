# ADR 0028 — Que resuelva (0.18)

**Estado:** aceptado, 2026-12-25. Probado en la PC de desarrollo y en QEMU. Sin probar en máquinas de verdad ni con una IA de verdad (las pruebas usan una IA de guion).

## Qué se decidió
- **El trabajo sigue hasta terminar** (`agent/resolver.c`). Ya no hay 4 intentos: hay vueltas de hasta 12 pasos, con tope de 40. Corta antes si tres vueltas no traen nada nuevo o si iba a repetir un plan. Se guarda
  después de cada paso en `trabajo.json`: se frena (`/api/ia/frenar`), se retoma con «seguí» y sobrevive a un reinicio. Al retomar, los permisos se piden de nuevo.
- **Un permiso por tanda, con cada comando a la vista.** Se aprueba el comando exacto y una sola vez; lo que cambie después se vuelve a preguntar. «Uno por uno» sigue estando.
- **Recetas.** Lo resuelto y comprobado se guarda y se repite sin IA ni internet, en el mismo equipo (huella de placas). La de otro equipo es solo una pista. Las de fábrica están en `alpine/recetas.json`.
- **Cuaderno de errores** (`errores.jsonl`), por equipo, con lo que lo arregló. En un mismo trabajo no se repite lo que ya falló igual si nada cambió.
- **Investigar.** La IA solo abre lo que salió de una búsqueda o escribió el dueño (no puede armar una dirección con datos suyos) y nunca la red de la casa. Lo leído va marcado como información; si después propone un cambio,
  el permiso avisa que sale de internet. Los PDF se abren en la jaula.
- **Herramientas para el sistema.** El programa sigue en la jaula y no toca nada: pide (`octo_sistema`), y `octo-linux` hace, con permiso, punto de retorno y comprobación. Cada pedido corta el programa y se lo vuelve a correr con las
  respuestas dadas: por eso tiene que ser determinista. Una IA por MCP no las puede usar.
- **Lo instalado queda.** Los paquetes se guardan en `OCTODATA/octopus/paquetes` con su índice firmado y se reponen al arrancar, sin red. Servicios e impresoras también (`alpine/octo-equipo`).
- **Impresoras:** CUPS se instala recién cuando hace falta. USB por identificación IEEE 1284; de red por mDNS, sin controlador (IPP Everywhere).
- **Bibliotecas de PyPI** (`common/octo_biblio.py`): solo ruedas ya armadas, con su huella; no se corre nada al instalar; se prueban en la jaula y si no andan en ese procesador se sacan.
- **Equipo mínimo:** Celeron, 4 GB de RAM y 16 GB de disco. Con menos de 8 GB se usa memoria comprimida (zram).

## Límites
- Controladores de impresora: HP, Epson, Brother, Samsung/Xerox/Lexmark, Canon por gutenprint, y las de red sin controlador. Una USB que solo tenga controlador cerrado no se instala, y lo dice.
- Deshacer una impresora la quita, pero no desinstala CUPS.
- Frenar espera a que termine el paso en curso.
- En la versión de Windows entraron las vueltas largas y la búsqueda de siempre; recetas, cuaderno, herramientas y PyPI con permiso son de OCTOPUS PC.
