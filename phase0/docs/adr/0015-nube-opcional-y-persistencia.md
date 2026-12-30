# ADR 0015 — IA externa opcional y persistencia FAT32 en el pendrive

- Estado: aceptado (2026-12-11).
- Contexto: el hardware objetivo no puede ejecutar un modelo local útil a velocidad razonable y el usuario no quiere pagar por ahora. Tipear una clave larga en el equipo es impráctico.
- Decisión: tentáculo `nube` con cliente HTTPS propio (BearSSL estático, certificados raíz de Mozilla en la imagen) hacia APIs compatibles con OpenAI (Groq gratis por defecto, OpenRouter). Persistencia en una partición FAT32 `OCTODATA` creada por OCTOPUS con permiso, editable desde Windows. Importación de `octopus.txt` desde cualquier pendrive.
- Alternativas: IA local (lenta en Sempron/Pentium M), ext4 (no editable desde Windows), cifrado desde ya (complejidad; queda para después).
- Consecuencias: OCTOPUS sigue siendo offline-first: sin red ni clave funciona en nivel 1. Las respuestas de la IA se rotulan como externas. Riesgo aceptado temporalmente: datos sin cifrar en el pendrive.
