# ADR 0022 — Pantalla de inicio web local (interfaz opción A) y arreglos del escritorio

Fecha: 2026-12-13 · Estado: aceptada (etapas 1 y 2 hechas; 3 en parte; 4 pendiente)

## Contexto
Nicolás aprobó la opción A para la interfaz nueva: una pantalla de inicio en HTML/CSS local mostrada con Firefox (ya está en la
ISO), con la dirección visual de los aportes 10 y 11 de ChatGPT (charla con OCTOPUS IA al centro, menú lateral, estado del equipo
y de la puerta MCP a la derecha, accesos rápidos). En la prueba de la v0.11.0 en una notebook aparecieron fallas del escritorio.

## Decisión
- **`octo-panel`** (`panel/octo-panel.c`, C estático, ~1 MB): servidor HTTP chico, **solo en 127.0.0.1:7070**, un pedido por vez.
  Sirve la página (`/usr/share/octopus/panel`) y una API JSON con **datos reales** (/proc, /sys, getifaddrs, iwctl, registro,
  estado de la IA y de la puerta MCP). Lo que no se puede medir va como `null` y la página dice "No disponible".
- **Seguridad:** token de 256 bits por sesión (lo genera `octo-escritorio`; lo leen solo root y `persona`), comparación en tiempo
  constante, Host = 127.0.0.1/localhost (contra DNS rebinding), Origin y Sec-Fetch-Site del mismo origen, POST solo JSON,
  límites de tamaño (cabecera 8 KB, cuerpo 16 KB, mensaje 700 B), cabeceras CSP estrictas (sin scripts en línea), sin CORS.
  No ejecuta comandos libres: abre una **lista cerrada** (navegador, terminal, archivos, Wi-Fi, menú, ventana del asistente)
  como `persona`, sin argumentos del pedido. Nunca devuelve claves, MAC, contenido de archivos ni el socket MCP.
- **La charla no se rehace: se refleja.** `octo-shell` (el asistente de siempre) escribe cada mensaje en
  `/run/octopus/panel/charla.jsonl` y procesa como si se tipearan los mensajes que la página deja en `/run/octopus/panel/entrada`.
  Mismos comandos, misma IA externa/local, mismas confirmaciones si/no. La ventana del asistente y la página muestran la misma charla.
- **Permisos:** el broker y MCP no se tocan. El asistente publica qué confirmación espera (`/run/octopus/panel/espera`); la página
  muestra la tarjeta (quién, qué, detalle, riesgo) y "Permitir una vez" / "Rechazar" / "Ver código" mandan si / no / ver codigo al
  asistente, que contesta al broker como siempre. El panel rechaza (409) una decisión para un pedido que ya no es el pendiente.
- **Página** (`panel/www`): HTML/CSS/JS sin dependencias ni recursos remotos; todo texto como texto (nunca HTML del agente);
  token en el fragmento `#t=` (no viaja al servidor) y en sessionStorage de esa pestaña; 1366×768 y 1024×600; teclado (escribir en
  cualquier lado va a la caja; Esc rechaza un permiso). Entornos de la barra lateral marcados "pronto" (no fingen funcionar).
- **Ventana:** Firefox aparte (`octo-inicio`): perfil propio sin barras (userChrome.css), `--name octopus-inicio`, `--no-remote`;
  la dirección con el token va en el perfil (0700), no en la línea de comandos. labwc la deja sin marco, maximizada y fuera del
  Alt+Tab; waybar no la lista. Botón Inicio de la barra / Super+H la trae al frente.
- **Menos de ~2 GB de RAM:** no se levanta panel ni Firefox de inicio; queda la ventana del asistente visible como en la v0.11.0.

## Arreglos del escritorio (prueba en una notebook)
- El asistente "no se iba": cerrar la ventana ahora la **oculta** (sigue atendiendo la página y los permisos de las IA); se vuelve
  a mostrar con "Asistente OCTOPUS" (menú) o el botón Asistente (SIGUSR1 vía octo-escritorio/octo-panel). Solo se relanza si se cae.
- Teclas que iban al menú: fuzzel con `keyboard-focus=on-demand` + clic en una ventana cierra el menú (labwc `pkill -x fuzzel`);
  Super solo abre/cierra al soltarlo (`onRelease`); `octo-menu` abre o cierra.
- Barra: clic en una app minimizada la sube (`minimize-raise`); botón **Escritorio** y Super+D minimizan todo y dejan el inicio
  (`octo-mostrar-escritorio`, wlrctl); red se refresca cada 5 s; colores de la interfaz nueva en barra, menú y bordes.
- Clic izquierdo en el fondo ya no abre el menú (queda en el derecho).
- **Terminal no abría:** faltaba `/dev/pts` (devpts). Se monta en `arranque.sh`.
- Idioma: `LANG=es_AR.UTF-8` en la sesión. iwgtk no trae traducción al español (queda en inglés; reemplazo propio pendiente).

## Pruebas
`tests/escritorio/run.sh`: Alpine 3.25 real en chroot con labwc sin pantalla a 1366×768: la página abre sola, el asistente arranca
oculto, 11 pruebas de seguridad del panel, datos reales, charla ida y vuelta, pedido MCP visible y "Permitir" llega al broker (.si),
terminal, mostrar/ocultar asistente, mostrar escritorio y cierre del menú con clic. Falta probarlo en una notebook.

## Pendiente
- Etapa 4 (entornos generados por la IA con vista previa, aprobación y vuelta atrás): usar `entorno.schema.json` del aporte 11.
- Wi-Fi desde la página (hoy abre iwgtk), plan/pasos estructurados del agente (hoy llega como texto), notificaciones.
