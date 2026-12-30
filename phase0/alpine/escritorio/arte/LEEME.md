# OCTOPUS OS — Escritorio / aporte 07

Paquete visual para Alpine Linux + Wayland/labwc. Continuidad de **Papel de laboratorio** (aporte 06): papel hueso, tinta carbón, verde musgo y acento óxido. Diseño liviano para 1366×768, Celeron y 4 GB.

## Piezas publicadas en esta rama
- `mockups/*.svg`: barra inferior (1366×768 y 1920×1080), menú de inicio y panel lateral OCTOPUS. Son fuentes vectoriales escalables.
- `fondos/*.svg`: tres fondos vectoriales 1920×1080: claro, oscuro y laboratorio.
- `iconos/svg/*.svg`: 28 iconos de línea en SVG vectorial; se pueden rasterizar a 24×24 y 48×48 sin pérdida.
- `labwc/claro/themerc` y `labwc/oscuro/themerc`: propuesta de decoración Openbox; validar compatibilidad con labwc.
- `tokens.json`: colores, tipografías OFL, tamaños, radios y sombras.
- `ESPECIFICACION.md`: medidas y comportamiento.

**Pendiente de exportación:** los PNG de mockups y fondos solicitados deben generarse desde estas fuentes SVG para su entrega raster final; no se incluyen como PNG en este commit.

## Barra inferior
Altura 54 px (1366×768) y 64 px (1920×1080), fondo #F7F2E7, borde superior #B8AD98. Inicio 42×38 px, apps abiertas 126×38 px, OCTOPUS 140×38 px; radios 8–9 px. Orden: Inicio, apps, espacio flexible, OCTOPUS y bandeja Wi-Fi/batería/volumen/reloj.

## Menú de inicio
Panel 454×400 px, anclado a 16 px del borde izquierdo y 10 px sobre la barra. Buscador “Buscar una app o escribir una orden…”, apps Firefox, Archivos, Terminal, Configuración y OCTOPUS; pie Apagar/Reiniciar. El texto natural se deriva al asistente y las acciones sensibles requieren confirmación.

## Asistente
Panel lateral de referencia 408 px, cabecera oscura, conversación, estado de IA y tarjeta de permiso con pregunta explícita “¿Lo permito?” y botones Sí/No. El mockup no sustituye al broker de permisos.

## Paleta
Papel #EDE5D2 · papel claro #F7F2E7 · tinta #242820 · grafito #53564D · línea #B8AD98 · verde musgo #526B4C · verde terminal #78966A · óxido #B7653D · alerta #A44736 · terminal #202820 / #C4D6B6.

## Rendimiento
Sin blur, transparencias, partículas ni animaciones complejas. SVG simples; renderizar a PNG al instalar si el shell no consume SVG. Texto habitual 12–14 px; metadatos 10 px. Contraste y etiquetas textuales acompañan los colores.

## Licencias
Gráficos, iconos, fondos, mockups, tokens y documentación originales de este aporte: **CC0 1.0**. Tipografías recomendadas Noto Sans y JetBrains Mono: **SIL Open Font License 1.1**; no se incluyen fuentes. No se usan logos de terceros. Firefox aparece solo como nombre de aplicación; el símbolo de navegador es genérico.

## Integración
Claude debe mapear las piezas a widgets reales de octo-shell y validar la decoración en labwc. Probar escalado, legibilidad y memoria en hardware real. La IA propone, el sistema valida y la persona decide.
