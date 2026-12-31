<p align="center"><img src="docs/presentacion/portada.jpg" alt="OCTOPUS OS: el sistema operativo donde la IA es el sistema" width="100%"></p>

<p align="center"><a href="#qué-hace-hoy">Qué hace</a> · <a href="#video">Video</a> · <a href="#instalar">Instalar</a> · <a href="../../releases/latest"><b>Descargar</b></a> · <a href="CONTRIBUTING.md">Aportar</a></p>

<p align="center"><a href="../../releases/latest"><img src="docs/presentacion/descargar.svg" alt="Descargar OCTOPUS OS: ISO para PC, con la IA adentro" width="380"></a></p>

**OCTOPUS OS** es un sistema operativo para PC donde la inteligencia artificial no es un programa más: es el sistema. Le hablás en criollo, trabaja sin internet, pide permiso antes de cambiar algo importante y, cuando algo se rompe, trata de arreglarse solo.

Arranca desde un pendrive, sin tocar lo que tenés en el disco.

> **In English:** OCTOPUS OS is a bootable, offline-first operating system built around a local AI. It repairs itself, asks before risky changes and targets modest PCs. The project is written in Spanish; issues and contributions in English are welcome.

## Video

<p align="center"><a href="https://cbafederal.github.io/octopus-os-publico/presentacion/octopus-os.mp4"><img src="docs/presentacion/video-play.jpg" alt="Ver el video: todo lo que hace OCTOPUS y cómo instalarlo" width="85%"></a></p>

Dura 2 minutos: qué hace y cómo se instala. Las pantallas son del sistema andando en una máquina virtual.

## Se repara solo

<p align="center"><img src="docs/presentacion/reparacion.gif" alt="Una luz sale del ícono de OCTOPUS y llega hasta la pieza que está reparando" width="80%"></p>

La luz va del ícono de OCTOPUS a lo que está arreglando. Son capturas del sistema andando en una máquina virtual: dañamos el programa de la IA, cortamos la red y nadie tocó nada más.

[Resultados completos, con las fallas](phase0/tests/autorreparar/resultados/LEEME.md)

| Prueba (QEMU, 4 GB) | Resultado |
|---|---|
| Roturas de nuestra lista | 30 de 30, casi todas en menos de 20 segundos |
| Roturas que todavía no conocía | 3 de 15 |

El segundo número es el que queremos subir. [Ahí podés ayudar](CONTRIBUTING.md).

### Ahora también en una PC real

<p align="center"><img src="docs/presentacion/pc-real/tentaculo.jpg" alt="Un tentáculo de luz sale del ícono de OCTOPUS y cruza el escritorio en una notebook real" width="85%"></p>

El tentáculo cruzando el escritorio en una notebook, el 30 de diciembre de 2026. En ese momento avisaba por el pendrive, que después de un corte de luz seguía fallando aunque decía «Me reparé». Esa falla está en arreglo: una reparación que se repite no cuenta como reparación.

<p align="center"><img src="docs/presentacion/pc-real/bluetooth-causa.jpg" alt="OCTOPUS explica que el Bluetooth no anda porque falta el archivo rtl8852btu_fw.bin" width="49%"> <img src="docs/presentacion/pc-real/bluetooth-arreglo.jpg" alt="OCTOPUS pide permiso, instala el paquete del Bluetooth y comprueba que quedó" width="49%"></p>

El Bluetooth de esa notebook no andaba. OCTOPUS, conectado a Groq, encontró el archivo que faltaba. Con el nombre del paquete como pista, pidió permiso, lo instaló y comprobó que estuviera. El último paso, recargar el controlador, lo hicimos a mano: el objetivo es que lo haga solo.

**Queremos más tentáculos:** [ideas para el escritorio vivo](docs/IDEAS-VISUALES.md).

## Qué hace hoy

- **Charla sin internet** con una IA que ya viene adentro de la ISO. Es chica. Con otra PC más potente en tu red, o con Groq, piensa mejor.
- **Escribe programas en Python:** le das dos ejemplos, los prueba en una jaula y los guarda con su propia ventana.
- **Da soluciones con código:** explica la falla, prueba el arreglo en una copia y pregunta antes de aplicarlo. Se puede deshacer.
- **Busca tus archivos** hablando, también en el disco de Windows, solo para leer.
- **Suma brazos:** bases como Wikipedia guardadas en pendrives, para consultar sin internet.

## Qué no hace todavía

- No repara cualquier cosa: casi siempre falla con lo que no conoce.
- La IA local chica entiende pedidos simples. Escribe programas cortos; para algo más largo, o para la solución con código, necesita un cerebro más grande.
- La autorreparación y la solución con código **recién empiezan a probarse en PC reales**. Los números de arriba son de máquina virtual.
- Está en desarrollo. No lo uses como único sistema ni con archivos que no tengas copiados.

## Instalar

1. **[Descargá la ISO](../../releases/latest).** Pesa unos 2 GB y trae la IA adentro.
2. **Grabala en un pendrive de 8 GB o más** con Rufus (modo DD) o balenaEtcher. **Se borra lo que tenga el pendrive.**
3. **Apagá la PC y prendela** apretando `F12`, `F11`, `F10`, `F9`, `F7` o `Esc`, según la marca. Elegí el pendrive y después «Arrancar OCTOPUS OS».
4. **Si sale una pantalla azul** (Secure Boot): `Enroll key from disk` → `OCTO_EFI` → `OCTOPUS.cer` → `Continue` → `Yes` → `Reboot`. Es una sola vez por PC.
5. **Tocá «Sin guardar»** en la barra para que quede lo que hagas.

Pide una PC de 64 bits con 4 GB de RAM. En el menú también está «Instalar OCTOPUS en el disco»: eso **borra ese disco**. Más detalles en [arranque](docs/arranque.md) y [limitaciones](docs/limitaciones.md).

## Aportar

Fallas, ideas, reparaciones, pruebas en tu máquina: todo sirve, aunque no programes. Empezá por [cómo aportar](CONTRIBUTING.md).

## Autoría y licencia

**OCTOPUS OS fue creado por Nicolás Bergese** (Córdoba, Argentina), con ayuda de inteligencias artificiales para programar. El código propio está bajo [AGPL-3.0](LICENSE), con [autoría visible obligatoria](AUTORIA.md). El nombre, el logo y el pulpo tienen [sus propias reglas](MARCA.md). Los programas de terceros que incluye la ISO conservan sus licencias.
