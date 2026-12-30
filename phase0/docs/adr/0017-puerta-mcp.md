# ADR 0017 — Puerta MCP (`octo-mcp`)

Fecha: 2026-12-13 · Estado: aceptada

## Contexto
Visión central: OCTOPUS es el sistema operativo hecho para que lo usen las IA (local o externas). Hacía falta un idioma
común para que cualquier IA descubra y use los tentáculos sin adaptaciones, con las mismas reglas que la IA local.

## Decisión
- **MCP (Model Context Protocol)**, JSON-RPC 2.0. `octo-mcp` en C con cJSON, sin dependencias nuevas.
  Métodos: `initialize` (versiones 2025-11-25, 2025-06-18, 2025-03-26, 2024-11-05), `ping`, `tools/list`, `tools/call`.
- **Catálogo único** en `common/acciones.c`: lo usan `octo-agent` y `octo-mcp`. Una acción nueva aparece para todas las IA.
- **Transportes:** stdio (estándar MCP) y socket Unix `/run/octopus/mcp.sock` (0600, solo la máquina). `octo-init` lo levanta.
  **Sin HTTP en red** en esta etapa: entrar desde otra máquina exigirá token y activación del dueño.
- **Broker igual para toda IA:** LIBRE se ejecuta; CONFIRMAR deja un pedido en `/run/octopus/mcp/pendientes`,
  `octo-shell` pregunta "¿Lo permito? (si/no)" y la herramienta espera (120 s, `OCTO_MCP_ESPERA`); PROHIBIDO no se publica
  y pedirlo devuelve "herramienta desconocida". Si el dueño dice que no o no contesta, la IA recibe un error y no se hace nada.
- **Registro** con el nombre de la IA (`clientInfo.name`): `mcp.accion`, `mcp.pide_permiso`, `mcp.permitido`, `mcp.denegado`, `mcp.rechazado`.

## Consecuencias
- La IA local podrá pasar a ser un cliente MCP más (etapa siguiente), y los tentáculos nuevos (Python, nmap…) se suman al catálogo una vez.
- Pruebas: `tests/mcp/run.sh` (25 casos por stdio y socket). Probado arrancando la ISO i686 en QEMU: `mcp.servir` en el registro.
- Pendiente: acceso remoto con token, recursos/prompts MCP, que el catálogo crezca desde la biblioteca de tentáculos.
