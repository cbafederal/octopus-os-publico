# ADR 0021 — OCTOPUS sobre base Alpine Linux

Fecha: 2026-12-13 · Estado: aceptada (etapa 1 hecha)

## Contexto
Con kernel y userland 100 % propios, cada cosa básica de un sistema operativo (Wi-Fi, drivers, sonido, navegador gráfico)
costaba una etapa entera. En la notebook de prueba OCTOPUS arrancó pero no tenía red (solo Wi-Fi). se pidió que "se vuelva
más un sistema operativo" usando lo mejor de Linux.

## Decisión
- **Base Alpine Linux 3.25** (`build-alpine.sh`, `tools/armar-alpine.sh`, `alpine/`): kernel LTS, módulos, firmwares
  (Intel, i915, Realtek, Atheros, MediaTek, Broadcom, AMD), eudev, dbus, iwd, seatd, cage y Firefox. Paquetes en `alpine/paquetes.txt`.
- **Capa propia intacta arriba:** octo-init (PID 1), octo-shell, octo-hal, octo-net (Ethernet/anclaje), octo-persist, broker/MCP,
  octo-ssh + dropbear, jaula Python, agente, nube. octo-drv no va: los drivers los carga udev.
- **Arranque:** initramfs propio y chico (busybox + 174 módulos para encontrar el medio). Busca el pendrive/CD con `/.octopus-x64`,
  monta `octopus.sfs` (squashfs xz) de solo lectura con overlay en RAM y hace switch_root a octo-init. El sistema **no se copia
  entero a la RAM**: anda con 2 GB (Firefox incluido) y deja la puerta abierta a equipos chicos. Mismo arranque universal
  (`tools/armar-iso.sh`: BIOS, UEFI 32/64, Secure Boot con el kernel de Alpine firmado con la llave de OCTOPUS).
- `octo-init` corre `/etc/octopus/arranque.sh antes` (udev, dbus, seatd) y `despues` (iwd, con las redes guardadas en
  OCTODATA/octopus/wifi). Sin ese archivo, se comporta como la imagen vieja.
- **Wi-Fi:** iwd con DHCP propio; `octo-wifi` + comando `wifi` (redes, conectar, olvidar). La clave nunca va al registro.
  octo-net informa el Wi-Fi a la shell sin manejarlo.
- **Navegador:** `navegador [dirección]` corre Firefox a pantalla completa con cage, como el usuario sin privilegios `navegante`
  (seatd presta pantalla y teclado). Ctrl+Q vuelve a octo-shell. Políticas de Firefox sin telemetría, inicio DuckDuckGo.
  `web` sigue siendo el navegador de texto con resumen por IA.

## Consecuencias
- ISO de ~690 MB (antes 50 MB). Achicar después: firmwares por familia, sacar lo que no se use.
- Pruebas: `tests/qemu-alpine/run.sh`: UEFI hasta la shell, teclado, Firefox mostrando una página servida desde la PC (se mira la
  pantalla) y vuelta con Ctrl+Q, Secure Boot con OCTOPUS.cer, Wi-Fi con punto de acceso simulado (mac80211_hwsim + iwd en modo AP):
  ve la red, clave mala no entra, conecta con DHCP, ping, octo-net lo informa, registro sin la clave, olvidar.
- Pendiente: probar en una notebook; SSH/MCP y jaula Python dentro de esta imagen; IA local (llama.cpp) en esta base; i686 (Alpine x86)
  para equipos viejos; escritorio gráfico (etapa 2, con el aporte 07 de ChatGPT).
