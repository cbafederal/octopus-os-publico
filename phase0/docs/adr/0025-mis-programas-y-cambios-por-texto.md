# ADR 0025 — Mis programas, números argentinos y cambios a la computadora por texto

Fecha: 2026-12-16 · Estado: aceptada · Versión: 0.16.0 · Autor: Nicolás Bergese
Aportes: ChatGPT (rama `aportes-chatgpt`, `aportes/mis-programas/`: diseño, contrato de ventana y acciones naturales) y DeepSeek (`octo_ar.py`).

## Decisión

1. **Ventana declarativa**: la IA entrega `programa.py` y `ventana.json` (título, ícono, campos con tipo). `octo-agent` la rearma solo con lo
   permitido. La página la dibuja con `textContent`; nunca hay HTML ni código de la IA en la pantalla.
2. **Los números los resuelve OCTOPUS**: el programa llama a `octo_ar.entrada()` y recibe Decimal, fecha o sí/no ya convertidos. La IA no
   interpreta "15.000". Dato mal escrito = explicación y código de salida 2.
3. **2 a 4 pruebas por programa** (antes una), todas en la jaula y todas miradas por el revisor.
4. **Panel**: `GET/POST /api/programas` (correr, código, versión anterior, borrar) → `octo-agent`, sin shell. Mejorar va por la charla, con permiso.
5. **Cambios a la computadora**: no hay un motor nuevo. Se agregan a la lista cerrada de `octo-linux` `escritorio CLAVE VALOR` (programa `octo-aspecto`),
   `hora sincronizar` y `hora zona ZONA`. Heredan permiso, punto de retorno, comprobación y "deshacer".

## Cambios a lo entregado

- `octo_ar`: acepta `10.5` como tasa (vía texto, exacto); se corrigieron dos pruebas mal escritas; se agregó `entrada()`.
- `mis-programas.html`: tenía estilos y scripts adentro del HTML, que la política de seguridad del panel bloquea; pasó a `programas.css` y `programas.js`.

## Límites

- La ventana se abre dentro de la pantalla de inicio, no como ventana aparte del escritorio. Con menos de 2 GB de RAM no hay pantalla de inicio: usar el chat.
- El fondo "laboratorio" es claro y los títulos de la pantalla de inicio se leen mal encima: corregir.
- Aspecto: solo lo de la lista. No hay tema claro ni otros entornos (DJ, estudio) todavía.
- La hora se toma de internet sin firma (cabecera HTTP): alcanza para el reloj, no como hora de confianza.
