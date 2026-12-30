# ADR 0023 — IA autónoma que mantiene el equipo: terminal con broker (octo-linux)

Fecha: 2026-12-13 · Estado: aceptada · Versión: 0.13.0 · Autor: Nicolás Bergese
Base: aporte 12 de ChatGPT (rama `aportes-chatgpt`, `aportes/12-ia-autonoma/`), revisado e integrado.

## Contexto

Prioridad máxima de Nicolás: que OCTOPUS deje de ser solo "un sistema operativo con IA" y pase a ser un sistema que
**se mantiene a sí mismo, en hardware y software**: que la IA use la terminal y todo Linux (drivers y firmware de
Alpine, apk, logs, servicios, red) para diagnosticar y arreglar el equipo. Cerebro: Groq (gratis) en equipos chicos
como una notebook; IA local en la HP. ChatGPT propuso no darle a la IA una terminal root libre, sino operaciones cerradas.

## Decisión

1. **Tentáculo `octo-linux`** (`phase0/linux/octo-linux.c`): una "terminal con broker". La IA escribe comandos de Linux
   reales, pero solo los de una **lista cerrada de patrones** (`lspci -nnk`, `dmesg --level=err,warn`, `apk add {P+}`,
   `modprobe {P}`, `rfkill unblock {RF}`, `iwctl station {IF} connect {SSID}`, `brillo {N}`…). Nunca hay shell:
   el texto se parte en palabras, se rechaza cualquier símbolo de shell (`; | & $ \` < > ( ) ' " * ?` …), cada palabra
   se valida contra su tipo (nombre, interfaz, número, ruta de una lista de lectura sin `..` ni escapes por enlaces)
   y se ejecuta con `execve` (entorno limpio, tiempo máximo, salida máx. 64 KB). `cat`, `ls`, `tail`, `dmesg` y `brillo`
   los hace el propio tentáculo en C.
2. **Tres niveles**, iguales para el agente local, Groq y cualquier IA por MCP/SSH:
   - LIBRE: solo miran. Se ejecutan.
   - CONFIRMAR: cambian algo. El dueño aprueba por el broker (pantalla de inicio o si/no). Antes se guarda un
     **punto de retorno** (world de apk, módulos, repositorios, comando y cómo deshacerlo; manifiesto con SHA-256,
     releído); si no se puede guardar, no se cambia nada. Después se **verifica** con una comprobación independiente
     (no alcanza con código de salida 0). Si no se cumplió, **vuelve atrás solo**. `deshacer` vuelve después.
   - PROHIBIDO: todo lo que no está en la lista, y con motivo explícito: borrar/formatear/particionar discos,
     instalar o tocar el arranque, shell, sudo, descargas, editar archivos, matar procesos, tocar programas de OCTOPUS,
     quitar paquetes del sistema base, descargar módulos que sostienen el pendrive o el teclado, apagar la red si hay
     una IA conectada por SSH.
3. **Acciones nuevas en el catálogo común** (`common/acciones.c`): `linux_diagnostico`, `linux_ver`, `linux_cambiar`,
   `linux_comandos`, `linux_cambios`, `linux_deshacer`. `chequeo_previo` clasifica antes de molestar al dueño: lo
   prohibido se rechaza sin pedido de permiso. No se creó `linux_ejecutar_comando` libre (como pidió el aporte).
4. **Cerebro del agente** (`octo-agent`): IA local si está lista; si no, la **IA externa** configurada (Groq) por
   `octo-cloud` en modo JSON (`OCTO_CLOUD_JSON=1`). La respuesta se valida igual. Sin ninguna, no hay reparación
   autónoma: queda `diagnostico` determinista. Prompts del aporte 12 (observar primero, IDs PCI/USB, no adivinar,
   un cambio por paso, no insistir en lo prohibido; el verificador no confunde salida 0 con arreglo). Hasta 4 rondas
   (la primera suele ser de observación); si el plan nuevo repite el anterior, se detiene.
5. **Diagnóstico determinista** sin IA ni programas externos: placas PCI/USB **sin driver con el módulo que las
   maneja** (buscado en `modules.alias`), red, ruta, DNS, radios bloqueados, firmware que falló, errores del kernel,
   sonido, batería, pantalla, brillo, servicios, RAM y espacio.
6. **Secretos**: la clave de IA y el tema de ntfy se tapan en toda salida; las líneas con claves Wi-Fi también. Las
   claves de Wi-Fi nunca pasan por la IA (`wifi conectar RED CLAVE` lo escribe el dueño).
7. Registro: `linux.ver`, `linux.rechazado`, `linux.snapshot.ok/fallo`, `linux.accion.inicio`,
   `linux.verificacion.ok/fallo`, `linux.rollback.inicio/ok/fallo`, `linux.diagnostico`.

## Límites conocidos

- La raíz es squashfs + capa en RAM: lo que se instala con `apk add` se pierde al reiniciar (persistencia de paquetes:
  etapa "Tienda"/persistencia). Los puntos de retorno sí quedan en OCTODATA si hay.
- `apk add` puede no tener vuelta atrás exacta si cambió dependencias compartidas: se deshace con `apk del` de lo que
  se agregó; para `apk upgrade`/`apk update` no hay vuelta atrás automática (se dice antes).
- Editar archivos de configuración (aporte: `linux_config_aplicar`) queda para una etapa con lista de archivos y diff.
- Groq gratis tiene límites por minuto: una reparación usa 2 a 3 pedidos por ronda.

## Pruebas

- PC: `tests/mcp/run.sh` 72/72 (incluye prohibidos por MCP sin pedido de permiso, mirar vs cambiar).
- QEMU con la ISO real: `tests/qemu-autorepair/run.sh` (diagnóstico sin escrituras, 14 prohibidos, apk add con punto
  de retorno + verificación + deshacer, modprobe, rfkill con radio simulado, verificación fallida, sin espacio, clave
  señuelo, MCP).

## Parámetro abierto: manifiesto del nodo (aporte 17)

`octo-linux capacidades` (acción/herramienta MCP `ver_capacidades`) publica el contrato `octopus.nodo/1`: identidad del
nodo, nivel de acceso (hoy L2: sistema propio), plataforma, cerebro, política y capacidades con su profundidad
(observación/interacción/administración/recuperación) y disponibilidad, incluidas las futuras en `false`. Es el punto de
encuentro para las otras formas de OCTOPUS (Android/Windows L3, embebido L1, UEFI L0, nodos L5): todas publican el mismo
contrato y respetan el mismo broker. Un perfil del hardware queda en OCTODATA para el próximo arranque.
