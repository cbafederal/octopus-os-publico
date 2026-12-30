# octo-banco — banco de pruebas de la IA de OCTOPUS en Windows

Prueba la IA de OCTOPUS en Windows (la PC con Windows) sin máquina virtual ni pendrive, y después pasa todo a OCTOPUS.

## Qué es igual a OCTOPUS

- **Mismo cerebro:** cada vez que arranca lee de `octo-agent.c` y `acciones.c` el prompt del planificador, el del verificador,
  el del programador, el del revisor, el esquema del programa y el catálogo de acciones. Si se cambia el C, el banco cambia solo.
- **Mismo ciclo:** orden → plan JSON → broker → acción → verificación → hasta 4 intentos → registro.
- **Mismo broker:** lo libre corre solo, lo que pide permiso pregunta sí/no, lo prohibido se rechaza y queda en el registro.
- **Misma biblioteca:** `OCTOPUS\biblioteca\NOMBRE\` con `programa.py`, `ventana.json`, `tentaculo.manifest` y la versión anterior.

## Instalar (una vez)

1. Python 3.12 o más nuevo de **python.org** (marcá "Add python.exe to PATH"). No uses el de Microsoft Store ni un venv.
2. Paquetes para los programas (opcional): `py -m pip install openpyxl python-docx pypdf Pillow beautifulsoup4 lxml python-dateutil`
3. Descomprimí `octo-banco.zip` donde quieras y abrí **iniciar.cmd**: se abre la pantalla en el navegador (`http://127.0.0.1:7080`, solo en esta PC). La consola de antes sigue en **consola.cmd**.
4. Escribí `clave gsk_...` en la barra de la pantalla (o en la consola). Queda guardada en `OCTOPUS\octopus.txt`.

## Programas largos (en partes)

Si el pedido es largo o dice «en partes», «varios archivos», «módulos», «sistema de…» o «gestión de…», la IA:
1. arma el **plano** (2 a 6 archivos, cada uno con una tarea; `programa.py` es el que corre e importa a los otros);
2. escribe **cada archivo en su propia llamada**, que se ve en vivo en la pantalla;
3. **pasada 1**: el revisor lee todo el código sin correrlo (imports, cuentas, partes sin hacer);
4. **pasada 2**: corre las pruebas y tus ejemplos en la jaula y el revisor compara los resultados con la cuenta;
5. si algo falla, el corrector arregla un solo archivo y vuelve a revisar (hasta 5 vueltas).

Se guarda en `biblioteca\NOMBRE\programa.py` + `partes\*.py` (la versión anterior en `partes.anterior`).

## Cerebro: llama-server y Groq

- `cerebro auto` (normal): usa llama-server si responde en `http://127.0.0.1:8080`; si no, Groq.
- `cerebro hp` / `cerebro local` / `cerebro groq`: fuerza uno. Se guarda en `OCTOPUS\config.txt`.
- Otro puerto: `llama_url=http://127.0.0.1:8081` en `octopus.txt`. Groq usa el mismo modelo que OCTOPUS (`openai/gpt-oss-20b`).
- llama-server en Windows: `llama-server -m modelo.gguf --host 127.0.0.1 --port 8080` (Qwen2.5-7B-Instruct, igual que en OCTOPUS).

## Usar

```
cuánta memoria tengo                      orden: planea, pide permiso si hace falta y ejecuta
creá un programa que sume el IVA a un precio
usar sumar_iva 15.000; 21
mejorá sumar_iva: que muestre el neto. ejemplo: 15.000; 21 => $ 18.150,00
ejemplo sumar_iva: 1.000; 10,5 => $ 1.105,00     agrega un ejemplo fijo
ejemplos sumar_iva                         corre los ejemplos ahora
ver codigo sumar_iva · version anterior sumar_iva · borrar programa sumar_iva · programas
estado · registro · ayuda · salir
```

Cuando te muestra un programa podés contestar `si`, `no`, `ver codigo`, o decirle qué cambiar (también con ejemplos).

**Ejemplos fijos (nuevo):** cada ejemplo queda en `ejemplos.json`. En cada mejora se corren todos: si el programa nuevo
rompe uno, la IA lo corrige sola (hasta 5 intentos) antes de ofrecerte guardarlo.
Un ejemplo pasa si lo que esperás aparece en la salida. Los datos van en el orden de los casilleros, separados con `;`.

## Windows de verdad (banco 0.4.0, `octo_win.py`)

En Windows las acciones `linux_*` y `escanear_red` ya NO se simulan: manejan Windows con una **lista cerrada** (la ves con `comandos`).

- **Mirar (libre):** `diagnostico`, `equipo`, `dispositivos` (los que tienen error, con código e id), `drivers`, `servicios`, `servicio NOMBRE`,
  `programas`, `inicio`, `eventos`, `procesos`, `red`, `wifi`, `wifi redes`, `wifi perfiles`, `energia`, `brillo`, `volumen`, `puntos`,
  y comandos de Windows como `ipconfig /all`, `netsh wlan show interfaces`, `driverquery /v`, `pnputil /enum-devices /problem`, `winget search X`, `ping -n 4 X`.
- **Cambiar (pide sí):** servicios (iniciar, detener, reiniciar, forma de inicio), adaptador de red (activar/desactivar), `red renovar`, `red dns limpiar`,
  `wifi conectar PERFIL` (solo redes ya guardadas), `winget instalar/actualizar ID`, `dispositivo activar/desactivar/reiniciar ID`, `dispositivos buscar`,
  plan de energía, minutos de pantalla y suspensión, `brillo N`, `volumen N`.
  Cada cambio: **punto de restauración de Windows** (una vez por sesión; necesita administrador) + **punto de retorno propio** (`OCTOPUS\cambios\cambios.json`,
  escrito ANTES de tocar nada) → cambio → **verificación** independiente → si no se cumplió, **vuelve atrás solo**. Después: `cambios` y `deshacer [N]`.
- **Prohibido** (aunque la IA insista): formatear, discos y particiones, arranque, antivirus y firewall, borrar o mover archivos, registro, otras terminales,
  usuarios, apagar, desinstalar (salvo deshacer algo que instaló ella), mostrar claves de Wi-Fi, servicios de seguridad o del núcleo,
  desactivar disco, teclado, mouse o pantalla. Sin shell: nada de `|`, `;`, `&&`, `>`, `%`.
- **Red (pide sí, solo mira):** `escanear red` busca equipos, nombres, MAC y puertos abiertos SOLO en la red privada del equipo (si no es privada, no escanea;
  si es más grande que /24, solo la parte /24 propia) y el Wi-Fi al que está conectado. Informe en `OCTOPUS\Programas\informe_red.txt`, cada escaneo en `OCTOPUS\red\escaneos.log`.
- **Administrador:** servicios, red, dispositivos y puntos de restauración lo necesitan → abrí **iniciar-admin.cmd** (Windows pregunta una vez).
  Sin administrador igual andan mirar, brillo, volumen, energía, Wi-Fi y winget; si algo lo necesita, avisa antes de pedirte permiso.
- **Vos directo:** `windows COMANDO` (misma lista; los cambios te piden sí y quedan en el registro como «dueño»).
- Los scripts de PowerShell se probaron con un Windows simulado (`tests/banco/win/`), no en un Windows real: si alguno falla en la PC con Windows, mandame lo que dice.

## Llevar la IA a otro lado (pendrive, otro disco, la nube, OCTOPUS)

`exportar [CARPETA]` arma `octopus-ia-FECHA.zip` con lo que la IA aprendió: biblioteca de programas con sus ejemplos y versiones, recuerdos, notas,
registro, configuración, informes de red y cambios. Cada archivo lleva su huella SHA-256. **La clave de Groq no viaja** salvo `exportar con clave`.
En otra PC: `importar RUTA.zip` (comprueba todo antes; lo que había queda en `OCTOPUS\.anterior-FECHA`). Mismo formato que `OCTODATA/octopus`.

## La jaula de Python en Windows

Sin virtualización no hay bwrap. Cada programa corre en un proceso aparte con `python -I`, en una carpeta de trabajo propia que se borra al terminar:

- **Job Object de Windows:** 10 s de CPU, 512 MB de RAM, ningún proceso hijo, se cierra si se cierra el banco.
- **Auditoría de Python:** bloquea red, `subprocess`, `os.system`, `ctypes`, el registro de Windows, abrir el navegador, y leer o escribir fuera de su carpeta
  (salvo leer Python y sus librerías).
- Los archivos que crea un programa al usarlo (Excel, Word…) se copian a `OCTOPUS\Programas`.

Sirve para probar, pero **no es tan fuerte como bwrap**: un programa hecho a propósito para escaparse podría lograrlo. Por eso el banco
siempre te muestra el programa y su huella antes de guardarlo, y no corre programas que no vengan de la IA o de vos.

## La HP como cerebro (banco 0.5.0)

- En la HP: copiá la carpeta del banco y abrí **`servidor-ia.cmd`** (pide administrador una vez). Baja UNA vez llama.cpp (CUDA si hay NVIDIA, si no Vulkan)
  y Qwen2.5-Coder-7B-Instruct Q4_K_M (4,7 GB), comprueba las huellas, abre el puerto 8080 **solo para la red privada propia** y escucha en la IP privada
  (nunca 0.0.0.0) con clave. La red de Windows tiene que estar como «Privada».
- En la PC con Windows: `hp clave CLAVE` (la que muestra la HP) y `cerebro hp`. `buscar hp` la encuentra si cambia de IP. Si la HP no contesta, usa Groq de respaldo.

## Capacidades, bibliotecas offline y ventanas (banco 0.5.0)

- Rechazado sin correr: `input()`, `eval`, `exec`, `sys.argv`, `float(d[...])` y colores ANSI (lista única en `octo-agent.c`); `octo_ar` bloquea `input()`.
- **Capacidades**: salen del código y el dueño las aprueba al guardar: *red local* (solo equipos de tu /24 privada; probando, sin DNS) y *archivo*
  (`usar NOMBRE DATOS archivo=RUTA`, solo lectura). Si el programa después pide más, no corre.
- **Bibliotecas**: `bibliotecas` · `bibliotecas bajar documentos|datos|seguridad|todo` (una vez, con internet) · `bibliotecas instalar` (sin internet, verifica huellas).
  documentos = PDF, Word, Excel, PowerPoint, DXF, IFC · seguridad = auditoría de TU red estilo Kali (impacket, dnspython, paramiko, cryptography, dpkt…) ·
  interfaz = ventana HTML propia + tkinter. Las ruedas viajan en `exportar`.
- **Ventana propia**: `interfaz NOMBRE: cómo la querés` (o sola si el pedido habla de estilo). Corre en un recuadro aislado (iframe sandbox + CSP sin red)
  y solo puede correr SU programa con `octopus.usar([...])`. Se abre en Mis programas → Ventana.
- **Forma de hablar**: cada orden que sale bien enseña cómo pedís; `forma de hablar`, `olvidá la última`, `forma de hablar exportar` (para LoRA en la HP).

## Pasarlo a OCTOPUS

- **Programas:** copiá `OCTOPUS\biblioteca\*` a `OCTODATA\octopus\biblioteca\` (mismo formato). `ejemplos.json` viaja también
  (OCTOPUS todavía no lo usa).
- **Prompts:** se mejoran en `octo-agent.c` y el banco los toma solo (en el ZIP, reemplazá `fuente\octo-agent.c`).

## Pruebas

`sh phase0/tests/banco/run.sh`: IA de guion que hace de llama-server y de Groq, el flujo completo y 9 intentos de escaparse de la jaula.
