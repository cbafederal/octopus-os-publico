# ADR 0018 — Tentáculo Python en jaula (`octo-py`) y biblioteca de tentáculos

Fecha: 2026-12-13 · Estado: aceptada

## Contexto
Pilar 3 de la visión ("lugar para crear"): las IA tienen que poder escribir herramientas nuevas, probarlas y guardarlas,
sin internet y sin poder romper el sistema. Python es el lenguaje que mejor escriben las IA.

## Decisión
- **Runtime sin internet:** `tools/armar-python.sh` copia el Python 3.12 del Ubuntu que compila (binario, `.so` que necesitan
  él y sus módulos, biblioteca estándar sin tests/IDE/tkinter, precompilada a `.pyc`) en `/octopus/python`, con forma de `/` mínimo.
  ~46 MB en RAM. Solo en la imagen x86_64; la i686 sigue sin Python.
- **Jaula (`octo-py`, C):** namespaces nuevos de montajes, red, procesos, IPC y nombre; raíz tmpfs de solo lectura con el runtime
  montado de solo lectura; solo se escribe en `/trabajo` y `/tmp` (tmpfs de 32 MB); `/dev` con null/zero/random/urandom;
  usuario `nobody`; `no_new_privs`; seccomp que niega ptrace, mount, chroot, unshare/setns, bpf, perf, módulos, kexec, io_uring, etc.;
  límites de CPU (10 s), memoria (512 MB), archivos (16 MB), procesos (16) y tiempo total (20 s, mata la jaula entera).
  El programa es el PID 1 de la jaula: cuando termina, muere todo lo que lanzó. La entrada llega por stdin y en `sys.argv[1]`.
  **Si el kernel no permite armar la jaula completa, no se corre el código** (nunca hay "modo sin aislamiento").
- **Kernel x86_64:** se agregan `NAMESPACES`, `UTS/IPC/PID/NET_NS`, `SYSVIPC`, `SECCOMP_FILTER`. **Sin `USER_NS`**: nadie sin
  privilegios arma namespaces propios.
- **Acciones nuevas en el catálogo común** (las ven el agente y MCP):
  `probar_python` (libre), `guardar_tentaculo` (pide permiso), `ver_biblioteca` (libre), `correr_tentaculo` (libre, en la jaula),
  `borrar_tentaculo` (pide permiso, va a la papelera).
- **Biblioteca** en `OCTODATA/octopus/biblioteca/<nombre>/` (`programa.py`, `tentaculo.manifest`, `programa.anterior.py` como
  punto de retorno). Sin pendrive va a RAM. Cada tentáculo se publica por MCP como herramienta `py_<nombre>` y el servidor avisa
  `notifications/tools/list_changed`.
- **Antes de molestar al dueño** (`chequeo_previo`): nombre válido, descripción y sintaxis revisada dentro de la jaula. El pedido
  de permiso muestra en `octo-shell` los primeros renglones del programa.
- El agente local todavía **no** escribe programas (no planifica acciones con `codigo`); sí puede usar `ver_biblioteca` y
  `correr_tentaculo`. Escribir Python desde una orden en criollo queda para cuando se pruebe el modelo real en la HP.

## Consecuencias
- Pruebas: `tests/py/run.sh` (18 casos: funciona, sin red, sin ver archivos, solo escribe donde debe, sin privilegios,
  CPU, tiempo, RAM, disco, bomba de procesos, limpieza, salida enorme); `tests/mcp/run.sh` (49 casos, 24 nuevos de Python);
  `tests/qemu-py/run.sh` corre ambas baterías dentro de la imagen x86_64 con su kernel en QEMU.
- Pendiente: biblioteca de paquetes de terceros (wheels) sin internet, que la IA local escriba programas, acceso a archivos
  del dueño elegidos con permiso (hoy la jaula no ve nada), cifrado de OCTODATA.

## Endurecimiento v0.8.1 (revisión de seguridad de ChatGPT, `aportes/01-seguridad-jaula` en la rama `aportes-chatgpt`)
- **RAM y procesos para toda la jaula:** cgroup v2 por ejecución (`memory.max` = `OCTO_PY_RAM_MB`, `pids.max` = 32, sin swap).
  Kernel x86_64 con `CGROUPS`, `MEMCG`, `CGROUP_PIDS`; `octo-init` monta cgroup2 en `/sys/fs/cgroup`. **Sin cgroup no corre**
  (solo un binario compilado con `-DOCTO_DESARROLLO` lo tolera, para probar en la PC de desarrollo). Si el kernel mata algo por
  falta de RAM, `octo-py` lo dice.
- **Seccomp:** solo sockets `AF_UNIX` (socket/socketpair); se suman `pidfd_getfd`, `kcmp`, `process_madvise`, `process_mrelease`,
  `fanotify_*`, `name_to_handle_at`. `close_range` cierra todo lo heredado; si falla el endurecimiento de `/dev`, no corre.
- **Permiso atado al código:** id de pedido aleatorio y de un solo uso (creación exclusiva); el pedido trae SHA-256, renglones y
  bytes; si no se puede guardar el código a mostrar, no se pide; después del "sí" se recalcula la huella y, si el programa cambió,
  se toma como "no" (`mcp.codigo_alterado`). El registro guarda la huella aprobada y el manifiesto del tentáculo también.
  `octo-shell` muestra huella y primeros 12 renglones; `ver codigo` muestra el programa entero antes de decidir.
- **Puerta MCP:** lectura con tope de 1 MB por mensaje (lo que sobra se descarta sin guardarlo), máximo de sesiones por socket
  (`OCTO_MCP_SESIONES`, 8) y cierre de sesiones calladas (`OCTO_MCP_INACTIVO`, 600 s). `escribir_archivo` informa errores reales.

## Paquetes sin internet (v0.8.2, aporte 05 de ChatGPT)
`phase0/py/paquetes.txt` lista los paquetes; `tools/armar-paquetes.sh` baja los wheels binarios (manylinux, cp312) una vez al compilar y
los instala en `/octopus/python/usr/lib/python3/dist-packages`, de solo lectura dentro de la jaula. El runtime suma las bibliotecas base
que manylinux da por sentadas (librt, libstdc++, libgcc_s, libz...). Para agregar un paquete: sumarlo a la lista, recompilar y correr
`tests/py/run.sh` y `tests/qemu-py/run.sh`.
