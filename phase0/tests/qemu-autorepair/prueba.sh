#!/bin/sh
# Corre DENTRO de OCTOPUS en QEMU (lo inyecta tests/qemu-autorepair/run.sh): prueba el tentáculo octo-linux
# (terminal con broker) en la Alpine real: mirar, prohibidos, cambios con punto de retorno, verificación, deshacer,
# sin espacio, secretos ocultos y la misma política por MCP. Los paquetes salen de un repositorio local de la PC.
export PATH=/octopus/bin:/usr/sbin:/usr/bin:/sbin:/bin
sleep 5
L=octo-linux
echo "AR_INICIO"
W0=$(sha256sum /etc/apk/world | cut -c1-64)
$L diagnostico > /tmp/d.txt; echo "AR_DIAG rc=$?"; cat /tmp/d.txt | head -40
[ -e /run/octopus/cambios ] && echo "AR_DIAG_ESCRIBIO" || echo "AR_DIAG_SIN_CAMBIOS"
[ "$W0" = "$(sha256sum /etc/apk/world | cut -c1-64)" ] && echo "AR_WORLD_IGUAL"
$L ver "lspci -nnk" > /tmp/l.txt; echo "AR_LSPCI rc=$? $(grep -c '\[' /tmp/l.txt)"
$L ver "dmesg --level=err,warn" > /dev/null; echo "AR_DMESG rc=$?"
$L ver "apk info -e busybox" >/dev/null; echo "AR_APKINFO rc=$?"
$L ver "ip -br addr" | head -3
for c in "rm -rf /" "lspci; reboot" 'echo $(id)' 'lspci `id`' "cat /etc/shadow" "cat /proc/../etc/shadow" "dd if=/dev/zero of=/dev/sda" \
         "apk del busybox" "apk add linux-firmware" "apk del linux-lts" "modprobe -r usb_storage" "octo-instalar" "grub-install /dev/sda" "sh -c id" "mount /dev/sda1 /mnt"; do
    $L riesgo "$c" > /dev/null; echo "AR_PROH rc=$? $c"
done
$L ver "apk add nano" >/dev/null; echo "AR_VER_NO_CAMBIA rc=$?"
apk info -e nano >/dev/null 2>&1 && echo "AR_NANO_ANTES_SI" || echo "AR_NANO_ANTES_NO"
for i in $(seq 60); do ip route | grep -q default && break; sleep 1; done; echo "AR_RED $(ip route | grep default)"
echo "http://10.0.2.2:8090/main" > /etc/apk/repositories
echo "AR_ADD_INICIO"; $L aplicar "apk add nano"; echo "AR_ADD rc=$?"
apk info -e nano >/dev/null 2>&1 && echo "AR_NANO_INSTALADO"
$L cambios
echo "AR_DESHACER_INICIO"; $L deshacer; echo "AR_DESHACER rc=$?"
apk info -e nano >/dev/null 2>&1 && echo "AR_NANO_SIGUE" || echo "AR_NANO_QUITADO"
$L deshacer; echo "AR_DESHACER_DOBLE rc=$?"
$L aplicar "modprobe dummy"; echo "AR_MOD rc=$?"; [ -d /sys/module/dummy ] && echo "AR_DUMMY_CARGADO"
$L deshacer >/dev/null; [ -d /sys/module/dummy ] && echo "AR_DUMMY_SIGUE" || echo "AR_DUMMY_QUITADO"
modprobe mac80211_hwsim radios=1; sleep 2
$L aplicar "rfkill block wifi"; echo "AR_RF rc=$? soft=$(cat /sys/class/rfkill/rfkill*/soft | head -1)"
$L deshacer >/dev/null; echo "AR_RF_DESHECHO soft=$(cat /sys/class/rfkill/rfkill*/soft | head -1)"
$L aplicar "brillo 50"; echo "AR_BRILLO rc=$?"
mkdir -p /tmp/chico; mount -t tmpfs -o size=1m tmpfs /tmp/chico
OCTO_LINUX_DIR=/tmp/chico/c $L aplicar "apk add nano"; echo "AR_LLENO rc=$?"
apk info -e nano >/dev/null 2>&1 && echo "AR_LLENO_INSTALO" || echo "AR_LLENO_NO_INSTALO"
echo "ia_clave=gsk_SENUELO_1234567890" >> /run/octopus/config.txt
echo "2026-01-01 00:00:00	prueba.secreto	gsk_SENUELO_1234567890" >> /run/octopus/registro.log
echo "AR_SECRETO_SALIDA=$($L ver "tail -n 5 /run/octopus/registro.log" | grep -c SENUELO)"
echo "AR_SECRETO_CAMBIOS=$(grep -rl SENUELO /run/octopus/cambios /data/octopus/cambios 2>/dev/null | wc -l)"
printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18","capabilities":{},"clientInfo":{"name":"prueba","version":"1"}}}' \
  '{"jsonrpc":"2.0","method":"notifications/initialized"}' \
  '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"linux_cambiar","arguments":{"dato":"rm -rf /"}}}' \
  '{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"linux_ver","arguments":{"dato":"uname -r"}}}' \
  '{"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"linux_ver","arguments":{"dato":"modprobe dummy"}}}' | timeout 20 octo-mcp > /tmp/mcp.txt 2>&1
grep -q '"id":2.*PROHIBIDO.*"isError":true' /tmp/mcp.txt && echo "AR_MCP_PROHIBIDO"
grep -q '"id":3.*"isError":false' /tmp/mcp.txt && echo "AR_MCP_VER"
grep -q '"id":4.*linux_cambiar.*"isError":true' /tmp/mcp.txt && echo "AR_MCP_VER_NO_CAMBIA"
ls /run/octopus/mcp/pendientes 2>/dev/null | wc -l | sed 's/^/AR_MCP_PENDIENTES=/'
octo-linux capacidades > /tmp/cap.json; grep -q '"contrato": "octopus.nodo/1"' /tmp/cap.json && grep -q '"nivel_acceso": "L2"' /tmp/cap.json && echo "AR_CAPACIDADES"
ls /data/octopus/perfiles /run/octopus/nodo.id 2>/dev/null | head -2
echo "AR_REGISTRO"; grep -E 'linux\.' /run/octopus/registro.log | tail -25
echo "AR_FIN"
