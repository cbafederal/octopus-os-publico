# ADR 0014 — Tentáculo de drivers: catálogo verificado + carga automática

- Estado: aceptado (2026-12-11).
- Contexto: la visión pide que OCTOPUS "arme sus drivers". Generar drivers de kernel con IA no es fiable ni seguro: un error cuelga la máquina o abre un agujero con máximo privilegio.
- Decisión: los drivers son módulos del kernel compilados con la imagen (catálogo). `octo-drv` lee los modalias de PCI y USB, los cruza con `modules.alias`, resuelve `modules.dep`/`softdep` y carga con `finit_module`, también en caliente (uevents). Cada carga queda registrada.
- Evolución: la IA (Fase E+) explicará qué falta y propondrá descargar módulos **firmados** de un repositorio OCTOPUS, con aprobación del usuario. Nunca compilará ni cargará código de kernel generado.
- Consecuencias: RAM mínima (solo se carga lo necesario), funciona sin red; el catálogo crece con cada versión de la imagen.
