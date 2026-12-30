# ADR 0029 — Que piense sin internet (0.19) y OCTO cambia de forma (función 27)

**Estado:** aceptado, 2026-12-25. Probado en la PC de desarrollo y en QEMU con el motor real y un modelo de prueba. **Sin probar con el modelo definitivo, con una placa NVIDIA ni en máquinas de verdad.**

## Qué se decidió
- **Motor:** `llama-server` de Alpine. Trae una variante por procesador, desde x86-64 básico hasta AVX-512: ya no se exige AVX2 y anda en un Celeron o en una PC vieja. Escucha solo en 127.0.0.1 y corre con baja prioridad.
- **El modelo va aparte del repositorio.** Pesa más que todo OCTOPUS. `tools/sumar-cerebro.sh` lo mete en la ISO ya firmada sin tocar el arranque ni las firmas; lo corre el flujo «Publicar OCTOPUS» en GitHub. Desde OCTOPUS: `bajar cerebro` (una vez, con
  internet, con permiso). Siempre se compara el SHA-256 con `infer/cerebros.txt`.
- **Cuáles:** familia Qwen, archivos oficiales y con licencia Apache 2.0 (se pueden vender adentro de un producto). Los de 3B de Qwen 2.5 quedaron afuera porque su licencia no es esa. mini 0,5B · chico 1,5B (el de la ISO, para 4 GB) · mediano 4B (8 GB) · grande
  7B Coder (16 GB, o placa de 6 GB; viene en dos partes para entrar en FAT32).
- **Elegir según la máquina (8):** el más grande que entra; después **se mide**. Si escribe menos de 1,2 pedacitos por segundo y hay uno más chico, pasa a ese y lo recuerda (`cerebros-medidos.txt`). El dueño puede fijar uno.
- **Orden de los cerebros:** la HP → el local grande → Groq si hay internet → el local chico. Si Groq se corta, sigue el de este equipo y lo dice. Con `cerebro local` nada sale de la máquina.
- **El cerebro chico elige de un menú** (`agent/chico.c`): 31 cosas concretas. El comando exacto lo arma el programa, no la IA; permiso, punto de retorno y comprobación son los de siempre. No escribe programas: lo dice.
- **Reflejos:** un pedido corto y claro («poné el volumen al 45») se hace sin modelo, también en una PC vieja.
- **El menú ya leído se guarda** (`cerebro-cache`) para no leerlo de nuevo en cada arranque.
- **Placa NVIDIA (10):** nouveau + NVK (Vulkan), con el firmware GSP de la familia de la RTX 3050 adentro de la ISO. Si no entra, prueba con menos capas y al final sin placa. Si la pantalla queda negra, hay una entrada en el menú de arranque para no usarla.
- **OCTO (27):** una sola geometría (`banco/octo-vivo.js`) para PC, Windows y celular; el panel lateral usa dibujos sacados de ella. Cada forma sale de un hecho real: descansa, piensa, se estira al buscar, un brazo por paso, alerta al pedir permiso, tinta si algo
  falla, forma nueva y una mancha en la piel por cada cosa aprendida, dormido sin IA. Toma el color del sistema y la hora, y el tamaño de la máquina. En el instalador se achata o se agranda y los brazos se tiñen con lo que come. En máquinas livianas no se anima.

## Límites
- El cerebro chico entiende pedidos; no planifica arreglos largos ni programa. Para eso, HP o Groq.
- Un modelo de 1,5B puede elegir mal: por eso lo que cambia algo siempre pregunta antes.
- `octo-actualizar` desde la 0.18 no trae el modelo (el programa viejo no sabe copiarlo): hay que escribir `bajar cerebro` una vez.
- En la versión de Windows y en el celular entró OCTO vivo; el cerebro local elegido por máquina es de OCTOPUS PC.
