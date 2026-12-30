# ADR 0012 — Interfaz de Fase 0 en framebuffer, sin servidor gráfico

- Estado: aceptado (2026-12-11). La UI web del documento fundacional queda para perfiles con ≥ 2 GB.
- Contexto: con 256–512 MB, X11 o Wayland + un toolkit consumen la mayor parte de la RAM.
- Decisión: `octo-shell` escribe en `/dev/fb0` con doble búfer y lee el teclado por evdev; fuente Terminus embebida.
- Alternativas: X11 + toolkit liviano (30–100 MB), Wayland + cage (requiere DRM/KMS), SDL2 con kmsdrm/fbdev (viable, agrega bibliotecas), UI web (150–300 MB).
- Consecuencias: ~60 MB de RAM total en uso medido en QEMU; depende de VESA (vesafb), así que no hay aceleración ni cambio de resolución en caliente. Para soporte de mouse, imágenes y navegador gráfico se reevaluará SDL2 o un compositor mínimo.
