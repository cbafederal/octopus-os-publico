# ADR 0026 — Lo del banco 0.5.0 en OCTOPUS y escritorio limpio (0.16.4)

Estado: aceptado (2026-12-23). Autor: Nicolás Bergese.

## Decisiones

1. **Red local de los programas: la corta el kernel, no Python.** El banco la filtra con ganchos de auditoría (Windows no da más). En OCTOPUS,
   `octo-py` ata dos filtros BPF al cgroup de cada jaula: uno sobre cada paquete que sale y otro sobre `connect()`. Pasa solo la /24 privada del adaptador;
   no pasan internet, este mismo equipo (panel, IA local), IPv6, sockets del sistema ni la escucha de conexiones. Si el filtro no se puede poner, el programa no corre.
2. **Las capacidades salen del código**, no de lo que declare la IA (`capacidades_de` en `common/acciones.c`): `red_local` y `archivo`. El dueño las ve en el pedido de
   guardar; quedan en el manifiesto y valen para esa huella. Si el código cambia o pide más, no corre.
   Al probar lo que pidió el dueño hay red propia sin DNS; `probar_python` (libre para cualquier IA por MCP) sigue sin red.
3. **Archivo elegido:** copia en RAM, de solo lectura, en `/archivo`. Lo elige solo el dueño (`usar X archivo=RUTA`, o la lista de la pantalla); una IA por MCP no puede.
   Sale de su carpeta personal (nada oculto), de `OCTODATA/Archivos` o de un disco externo.
4. **Bibliotecas adentro de la ISO** en vez de bajarlas: para eso OCTOPUS es offline. +100 MB de ISO, nada de RAM (se leen del squashfs).
5. **Ventana HTML propia:** misma idea que el banco (CSP `sandbox`, `octopus.usar`). `/api/ia/app/NOMBRE` es lo único del panel que se sirve sin token y lo único que se puede enmarcar.
6. **La HP:** `hp.txt` aparte de `config.txt` (que reescribe el asistente). Al buscarla no se manda la clave. La clave viaja por HTTP en la red de casa, como en el banco.
7. **Copias (`octo_copia.py`)**: mismo formato `octopus.ia/1`. Se prueba ida y vuelta con el banco. No se traen registro, configuración ni puntos de retorno de Windows.
8. **Escritorio:** arranca vacío, con íconos. Los íconos son un segundo `waybar` transparente en la capa de abajo: no suma paquetes. El panel queda a pedido.
   Como el panel ya no está siempre a la vista, si una IA pide permiso aparece solo el asistente.

## Límites

- Después de aprobar `red_local`, el programa puede usar el DNS del router: por ahí un nombre puede salir a internet.
- El archivo elegido tiene tope: un cuarto de la RAM libre, hasta 256 MB.
- En OCTOPUS el código de la IA llega entero, no de a pedazos.
