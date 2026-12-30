# ADR 0019 — Puerta SSH para IA remotas (`octo-ssh`)

Fecha: 2026-12-13 · Estado: aceptada

## Contexto
Claude Desktop no se puede portar a OCTOPUS (cerrado, Electron, necesita escritorio gráfico). Lo que sí se puede es que
Claude Desktop, en otra PC, use la puerta MCP de OCTOPUS. Claude Desktop lanza servidores MCP como comandos por stdio, así que
`ssh ... octo-mcp` alcanza, sin HTTP ni tokens nuevos.

## Decisión
- **Dropbear** 2026.95, estático con musl (`tools/armar-dropbear.sh`, ~360 KB, un solo binario `dropbearmulti` con `dropbearkey`).
  Compilado **sin** contraseñas, túneles TCP/stream, reenvío de agente, X11, sftp ni motd. Solo imagen x86_64.
- **`octo-ssh prender|apagar|estado|llave`**. Apagado por defecto en cada arranque; lo prende el dueño desde `octo-shell` (`ssh prender`).
  No prende sin al menos una llave. Llaves: `OCTODATA/octopus/ssh/llaves_autorizadas`, los `.pub` de esa carpeta y los de la raíz
  del pendrive. La llave del equipo (ed25519) se crea una vez en `OCTODATA/octopus/ssh/` (sin OCTODATA, en RAM).
- **Tres barreras para que solo exista MCP:** (1) usuario `octopus` (uid 1000) cuyo shell es `octo-mcp`, que llamado como shell
  (`-c ...` o `-octo-mcp`) siempre hace de **puente** al socket del broker; (2) dropbear con `-c "octo-mcp puente"` (comando forzado),
  `-w` (sin root), `-G octopus`, `-T 3`, `-I 1800`; (3) cada llave en `authorized_keys` con `restrict,command="octo-mcp puente"`.
- **El puente no tiene privilegios:** `octo-mcp puente` corre como `octopus` y solo conecta a `/run/octopus/mcp.sock`
  (ahora 0660, grupo octopus). La sesión la atiende `octo-mcp servir` (root) con el broker de siempre. El servidor reconoce la
  sesión remota por `SO_PEERCRED` (uid ≠ 0) y toma la IP del primer renglón que manda el puente; el cliente queda como
  `Nombre (ssh IP)` en el registro y en el pedido de permiso de la pantalla. `octo-mcp` por stdio directo solo lo abre root.
- **Apagar corta todo:** mata dropbear (su grupo de procesos) y todo proceso del usuario `octopus`.
- Registro: `ssh.prender` (puerto, llaves, huella), `ssh.apagar`, `ssh.llave_agregada`, `mcp.ssh_entra` (IP). Dropbear deja
  intentos y accesos en `/run/octopus/ssh/ssh.log`.

## Consecuencias
- Cualquier cliente MCP por stdio (Claude Desktop, Claude Code, otros) usa OCTOPUS desde otra PC sin cambios en OCTOPUS.
- Pruebas: `tests/ssh/run.sh` (PC, 32 casos, en un espacio de montajes propio sin tocar el sistema) y `tests/qemu-ssh/run.sh`
  (imagen x86_64 real en QEMU con red de usuario y puerto reenviado, 18 casos): entra con llave y usa MCP; pedir otro comando,
  consola, terminal, sftp o túnel no da nada más que MCP; otra llave, root y contraseña no entran; lo delicado se pregunta con la IP;
  apagar corta sesiones; la huella sobrevive.
- Pendiente: probar con Claude Desktop real contra la HP; la llave del equipo en OCTODATA no está cifrada (como el resto de la persistencia);
  acceso por internet (fuera de la red local) no está previsto: se usaría una VPN del dueño.
