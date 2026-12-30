# ADR 0011 — Base mínima de Fase 0: kernel propio + initramfs + init propio

- Estado: aceptado (2026-12-11). Aplica solo a Fase 0; no reemplaza ADR de base Debian+systemd de la versión completa.
- Contexto: Fase 0 debe arrancar con 256 MB–1 GB en equipos de 2005. Debian+systemd+WebKit no entra.
- Decisión: kernel Linux 6.8 compilado para i686 sin módulos; todo el sistema en un initramfs; PID 1 propio (`octo-init`).
- Alternativas: Alpine (no descargable en el entorno de construcción; buena opción a reevaluar), Buildroot (requiere descargar fuentes), BusyBox init (se incorporará como herramienta de rescate, no como init), Debian i386 (bloqueado en el entorno y sin soporte en Debian 13).
- Consecuencias: imagen de 7,6 MB, arranque en segundos, cero dependencias en tiempo de ejecución. Mantener el `.config` del kernel es responsabilidad del proyecto. Sin persistencia hasta Fase D.
