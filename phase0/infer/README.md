# IA local (octo-infer + octo-agent) — Etapa 1

## Qué hace
- `octo-infer` lee el perfil de `octo-hal`, elige nivel y modelo, y levanta `llama-server` en 127.0.0.1:8080 (sin red externa).
- `octo-agent` recibe la orden en lenguaje natural y hace: **plan** (JSON forzado por esquema) → **broker** (libre / pide permiso / prohibido) → **acción** → **verificación** del paso → verificación final por la IA → hasta 3 intentos.
- La IA solo puede elegir acciones del catálogo fijo en `agent/octo-agent.c`. No ejecuta comandos libres.

## Niveles (automático)
| Nivel | Condición | Qué hace |
| --- | --- | --- |
| 1 | < 3,5 GB RAM, CPU sin 64 bits o sin AVX2, o sin modelo | Comandos sin IA |
| 2 | modelo < 3 GB | IA asistida: usa tentáculos existentes |
| 3 | modelo ≥ 3 GB (7B) | IA autónoma (base para programar tentáculos) |

Elige el `.gguf` más grande que ocupe menos del 55 % de la RAM.

## Cargar el modelo (desde Windows)
1. Arrancá OCTOPUS una vez y creá OCTODATA (`guardar en pendrive` → `si`).
2. En Windows, abrí la unidad **OCTODATA** del pendrive y creá la carpeta `modelos`.
3. Copiá ahí el modelo. OCTODATA es FAT32: **cada archivo debe pesar menos de 4 GB**.

Recomendado para la HP (i5, 24 GB, RTX 3050 6 GB):
- `Qwen2.5-7B-Instruct-IQ4_XS.gguf` (4,22 GB decimales = 3,93 GiB: entra en FAT32 y, en la etapa 2, entero en los 6 GB de la GPU)
  https://huggingface.co/bartowski/Qwen2.5-7B-Instruct-GGUF
- Alternativa más rápida en CPU: `Qwen2.5-7B-Instruct-Q3_K_L.gguf` (4,09 GB).
- Para equipos de 4–8 GB: `Qwen2.5-1.5B-Instruct-Q4_K_M.gguf` (~1 GB).

Modelos partidos (`-00001-of-0000N.gguf`) también sirven: copiá todas las partes.

## Comandos en OCTOPUS
- `ia local`: estado (cargando / lista / sin_modelo / no_compatible).
- Con la IA lista, cualquier frase de 4 palabras o más va al agente. Ej.: `fijate la memoria libre y guardala en una nota`.
- Pasos riesgosos (internet, escaneo, avisos) piden `si`/`no`. `apagar` está prohibido para la IA.
- Todo queda en el registro (`agente.*`).

## Compilar llama-server (estático, solo CPU AVX2)
```sh
git clone --depth 1 https://github.com/ggml-org/llama.cpp && cd llama.cpp
cmake -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF -DGGML_NATIVE=OFF -DGGML_AVX=ON -DGGML_AVX2=ON \
  -DGGML_FMA=ON -DGGML_F16C=ON -DGGML_OPENMP=OFF -DLLAMA_CURL=OFF -DLLAMA_OPENSSL=OFF -DLLAMA_BUILD_TESTS=OFF \
  -DLLAMA_BUILD_EXAMPLES=OFF -DCMAKE_EXE_LINKER_FLAGS="-static"
cmake --build build --target llama-server -j"$(nproc)"
```
Probado con llama.cpp b344b48 (2026-12-13).
