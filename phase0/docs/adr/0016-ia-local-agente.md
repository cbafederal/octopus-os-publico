# ADR 0016 — IA local: imagen x86_64, octo-infer y octo-agent

Fecha: 2026-12-12 · Estado: aceptada

## Contexto
La IA local autónoma es el núcleo de OCTOPUS. La imagen i686 (BIOS, 32 bits) no puede usar 24 GB de RAM ni una GPU NVIDIA.

## Decisión
- Segunda imagen **x86_64**, arranque **UEFI + BIOS**, Live USB en RAM, sin montar discos internos. La i686 sigue para equipos viejos.
- Kernel x86_64 con todo integrado (sin módulos) e `IA32_EMULATION` para reusar `octo-cloud`/`octo-web` de 32 bits (BearSSL ya compilado).
- Tabla **MBR híbrida** (`tools/mbr-hibrido.py`) en lugar de la GPT de grub-mkrescue: con GPT, agregar OCTODATA rompía el arranque UEFI. `octo-persist` ahora se niega a tocar discos GPT.
- Motor: `llama-server` estático (llama.cpp), solo CPU AVX2 en la etapa 1, escuchando únicamente en 127.0.0.1.
- `octo-infer` decide el nivel por RAM/CPU (perfil de `octo-hal`) y por el modelo disponible.
- `octo-agent`: plan con esquema JSON (gramática), catálogo fijo de acciones, broker con 3 niveles de riesgo, verificación por paso y por IA, 3 intentos, auditoría.
- Modelos en `OCTODATA/modelos` (FAT32 → archivos < 4 GB o partidos).

## Consecuencias
- La IA no puede ejecutar nada fuera del catálogo; agregar capacidades = agregar acciones revisadas.
- Etapa 2: GPU (driver NVIDIA requiere módulos y firmware), biblioteca local de tentáculos, generación de tentáculos en sandbox.
