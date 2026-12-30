# Código de OCTOPUS

El nombre `phase0` viene de la primera etapa del proyecto. Acá está el sistema completo.

| Carpeta | Qué hay |
|---|---|
| `init`, `alpine`, `iso`, `kernel` | Arranque y sistema base |
| `agent`, `infer`, `aprende`, `bases` | La IA: charla, cerebro local, práctica y base de programas |
| `common/acciones.c`, `linux`, `mcp` | Qué puede hacer la IA y con qué permiso |
| `py`, `solucion` | Las jaulas donde se prueba código |
| `cuida` | El que repara solo |
| `archivos`, `biblioteca` | Buscador de archivos y consultas sin internet |
| `panel`, `shell`, `alpine/escritorio` | Pantallas, escritorio y luces |
| `banco`, `celular` | Versiones para Windows y Android |
| `tests`, `tools` | Pruebas y armado de la ISO |
| `docs/adr` | Por qué se decidió cada cosa |

Para armar la ISO en Linux, como root: `build-alpine.sh`. Sin llave de firma propia, cada armado crea una.
