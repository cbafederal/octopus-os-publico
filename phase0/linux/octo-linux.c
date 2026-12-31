/* octo-linux: tentáculo "terminal con broker" de OCTOPUS (aporte 12 de ChatGPT, adaptado).
 * La IA (local, Groq o cualquiera por MCP) usa comandos de Linux reales, pero solo los de una lista cerrada:
 *   LIBRE      solo miran (lspci, dmesg, apk search, ip, iwctl ... show): se ejecutan.
 *   CONFIRMAR  cambian algo (apk add, modprobe, rfkill unblock, rc-service ...): el dueño aprueba por el broker,
 *              antes se guarda un punto de retorno, después se verifica y si falla se deshace solo.
 *   PROHIBIDO  todo lo demás (borrar/formatear discos, instalar, shell, sudo, descargas, tocar OCTOPUS).
 * Nunca hay shell: el texto se parte en palabras, cada palabra se valida contra el patrón y se ejecuta con execv.
 *   octo-linux riesgo "CMD"      clasifica (LIBRE/CONFIRMAR/PROHIBIDO y por qué)
 *   octo-linux ver "CMD"         corre un comando LIBRE
 *   octo-linux aplicar "CMD"     corre un comando CONFIRMAR ya aprobado (solo root): punto de retorno + verificación
 *   octo-linux deshacer [ID]     vuelve al punto de retorno de un cambio (último si no se dice)
 *   octo-linux cambios           lista los cambios hechos y si se pueden deshacer
 *   octo-linux diagnostico       informe del equipo (sin cambiar nada)
 *   octo-linux comandos          lista de comandos permitidos
 *   octo-linux capacidades       manifiesto del nodo (aporte 17): identidad, nivel de acceso, plataforma, cerebro y
 *                                capacidades con su profundidad (observación/interacción/administración/recuperación)
 * Códigos: 0 bien, 1 falló, 2 riesgo no corresponde, 3 prohibido.
 * Autor: Nicolás Bergese. */
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <fnmatch.h>
#include <limits.h>
#include <net/if.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/klog.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "../common/acciones.h"

#define MAXOUT 65536
#define MAXTOK 12

/* ---------- salida acotada ---------- */
typedef struct { char *b; size_t n, l; int recortado; } buf_t;
static void bput(buf_t *o, const char *f, ...) {
    if (o->l + 1 >= o->n) { o->recortado = 1; return; }
    va_list a; va_start(a, f); int k = vsnprintf(o->b + o->l, o->n - o->l, f, a); va_end(a);
    if (k < 0) return;
    if ((size_t)k >= o->n - o->l) { o->l = o->n - 1; o->recortado = 1; } else o->l += (size_t)k;
}

/* ---------- reglas ---------- */
enum { T_NADA, T_APK_ADD, T_APK_DEL, T_APK_OTRO, T_MOD_ADD, T_MOD_DEL, T_SRV, T_RF, T_LINK, T_BRILLO, T_IW_CON, T_IW_DES, T_VOL, T_DHCP, T_ASP, T_HORA, T_ZONA, T_IMP, T_IMPQ, T_IMPP, T_SRVO, T_BT, T_BTC };
typedef struct { const char *patron; int riesgo, tipo, espera; const char *para; } regla_t;
#define ASPECTO "barra abajo|arriba · barra_alto 30-80 · reloj hora|segundos|fecha (fecha = fecha y hora) · letra 80-160 (por ciento) · tema azul|verde|violeta|rojo · " \
    "fondo atardecer|liso|octopus|laboratorio|oscuro · efectos auto|altos|livianos · bateria|red|terminal|ventanas mostrar|ocultar (qué se ve en la barra)"
static const regla_t REGLAS[] = {
    /* ---- LIBRE: solo miran ---- */
    {"uname", LIBRE, 0, 5, "sistema"}, {"uname -a", LIBRE, 0, 5, "kernel y arquitectura"}, {"uname -r", LIBRE, 0, 5, "versión del kernel"}, {"uname -m", LIBRE, 0, 5, "arquitectura"},
    {"cat {R}", LIBRE, 0, 5, "leer un archivo de sistema (/proc, /sys, /etc/apk, registros)"},
    {"ls {D}", LIBRE, 0, 5, "listar una carpeta de sistema (/lib/firmware, /sys, /dev)"}, {"ls -l {D}", LIBRE, 0, 5, ""}, {"ls -la {D}", LIBRE, 0, 5, ""},
    {"tail {R}", LIBRE, 0, 5, ""}, {"tail -n {N} {R}", LIBRE, 0, 5, "últimas líneas de un registro (máx. 200)"},
    {"dmesg", LIBRE, 0, 5, "mensajes del kernel (admite --level=err,warn o -l err,warn)"},
    {"lspci", LIBRE, 0, 5, "placas PCI"}, {"lspci -nn", LIBRE, 0, 5, ""}, {"lspci -k", LIBRE, 0, 5, ""}, {"lspci -nnk", LIBRE, 0, 5, "placas PCI con IDs y driver"}, {"lspci -v", LIBRE, 0, 5, ""}, {"lspci -vnn", LIBRE, 0, 5, ""},
    {"lsusb", LIBRE, 0, 5, "dispositivos USB"}, {"lsusb -t", LIBRE, 0, 5, ""}, {"lsusb -v", LIBRE, 0, 10, ""},
    {"lsmod", LIBRE, 0, 5, "módulos cargados"}, {"modinfo {P}", LIBRE, 0, 5, "datos de un módulo"},
    {"modprobe -n -v {P}", LIBRE, 0, 5, "simular la carga de un módulo"}, {"modprobe -nv {P}", LIBRE, 0, 5, ""}, {"modprobe --show-depends {P}", LIBRE, 0, 5, ""},
    {"apk info", LIBRE, 0, 20, "paquetes instalados"}, {"apk info -v", LIBRE, 0, 20, ""}, {"apk info -e {P}", LIBRE, 0, 20, "¿está instalado?"},
    {"apk info -L {P}", LIBRE, 0, 20, "archivos de un paquete"}, {"apk info -R {P}", LIBRE, 0, 20, ""}, {"apk info -r {P}", LIBRE, 0, 20, ""}, {"apk info -d {P}", LIBRE, 0, 20, ""}, {"apk info -s {P}", LIBRE, 0, 20, ""},
    {"apk search {P}", LIBRE, 0, 20, "buscar paquetes (índice local; puede hacer falta apk update)"}, {"apk search -v {P}", LIBRE, 0, 20, ""}, {"apk search -x {P}", LIBRE, 0, 20, ""},
    {"apk policy {P}", LIBRE, 0, 20, "versiones disponibles"}, {"apk list -I", LIBRE, 0, 20, ""}, {"apk list --installed", LIBRE, 0, 20, ""}, {"apk list {P}", LIBRE, 0, 20, ""}, {"apk stats", LIBRE, 0, 20, ""},
    {"ip link", LIBRE, 0, 5, "interfaces de red"}, {"ip addr", LIBRE, 0, 5, "direcciones IP"}, {"ip a", LIBRE, 0, 5, ""}, {"ip route", LIBRE, 0, 5, "rutas"}, {"ip r", LIBRE, 0, 5, ""},
    {"ip -br link", LIBRE, 0, 5, ""}, {"ip -br addr", LIBRE, 0, 5, ""}, {"ip -br a", LIBRE, 0, 5, ""}, {"ip -s link", LIBRE, 0, 5, ""}, {"ip neigh", LIBRE, 0, 5, ""},
    {"iwctl device list", LIBRE, 0, 10, "placas Wi-Fi"}, {"iwctl adapter list", LIBRE, 0, 10, ""}, {"iwctl station list", LIBRE, 0, 10, ""}, {"iwctl device {IF} show", LIBRE, 0, 10, ""},
    {"iwctl station {IF} show", LIBRE, 0, 10, "estado del Wi-Fi"}, {"iwctl station {IF} get-networks", LIBRE, 0, 10, "redes visibles"}, {"iwctl station {IF} scan", LIBRE, 0, 10, "buscar redes"},
    {"iwctl known-networks list", LIBRE, 0, 10, "redes guardadas (solo nombres)"},
    {"rfkill", LIBRE, 0, 5, "bloqueos de radio (Wi-Fi, Bluetooth)"}, {"rfkill list", LIBRE, 0, 5, ""},
    {"aplay -l", LIBRE, 0, 5, "placas de sonido"}, {"aplay -L", LIBRE, 0, 5, ""}, {"amixer", LIBRE, 0, 5, "volumen"}, {"amixer scontrols", LIBRE, 0, 5, ""}, {"amixer sget {P}", LIBRE, 0, 5, ""},
    {"amixer -c {N}", LIBRE, 0, 5, "volumen de la placa N"}, {"amixer -c {N} scontrols", LIBRE, 0, 5, ""}, {"alsaucm listcards", LIBRE, 0, 10, "perfiles de audio (UCM) de cada placa"},
    {"ps", LIBRE, 0, 5, "procesos"}, {"free", LIBRE, 0, 5, "memoria"}, {"free -m", LIBRE, 0, 5, ""}, {"free -h", LIBRE, 0, 5, ""}, {"df", LIBRE, 0, 5, "espacio"}, {"df -h", LIBRE, 0, 5, ""},
    {"video", LIBRE, 0, 5, "qué placa de video hay"}, {"volumen", LIBRE, 0, 5, "a cuánto está el volumen"}, {"brillo", LIBRE, 0, 5, "a cuánto está el brillo"},
    {"uptime", LIBRE, 0, 5, ""}, {"date", LIBRE, 0, 5, ""}, {"mount", LIBRE, 0, 5, "qué está montado (solo mira)"}, {"hostname", LIBRE, 0, 5, ""}, {"lsblk", LIBRE, 0, 5, "discos (solo mira)"},
    {"ping -c {N} {H}", LIBRE, 0, 15, "probar conexión (1 a 5 paquetes)"}, {"nslookup {H}", LIBRE, 0, 10, "probar DNS"},
    {"rc-status", LIBRE, 0, 10, "servicios"}, {"rc-status -a", LIBRE, 0, 10, ""}, {"rc-service {P} status", LIBRE, 0, 10, ""}, {"rc-update show", LIBRE, 0, 10, ""},
    {"which {P}", LIBRE, 0, 5, "dónde está un programa"}, {"pidof {P}", LIBRE, 0, 5, "¿está corriendo?"},
    {"impresora buscar", LIBRE, 0, 40, "impresoras enchufadas por USB o en la red"}, {"impresora lista", LIBRE, 0, 15, "impresoras instaladas y cómo están"},
    {"bluetooth estado", LIBRE, 0, 15, "Bluetooth: prendido y qué hay emparejado"}, {"bluetooth buscar", LIBRE, 0, 30, "aparatos Bluetooth cerca (tiene que estar prendido)"},
    {"servicio impresion estado", LIBRE, 0, 10, ""}, {"servicio bluetooth estado", LIBRE, 0, 10, ""}, {"paquetes lista", LIBRE, 0, 10, "lo que se agregó con apk y se repone solo al arrancar"},
    /* ---- CONFIRMAR: cambian algo (punto de retorno antes, verificación después) ---- */
    {"apk update", CONFIRMAR, T_APK_OTRO, 120, "actualizar la lista de paquetes (internet)"},
    {"apk add {P+}", CONFIRMAR, T_APK_ADD, 240, "instalar paquetes (hasta 5; internet). Quedan guardados y se reponen al reiniciar"},
    {"apk del {P+}", CONFIRMAR, T_APK_DEL, 120, "quitar paquetes (no los del sistema base)"},
    {"apk upgrade {P+}", CONFIRMAR, T_APK_OTRO, 240, "actualizar paquetes puntuales"},
    {"modprobe {P}", CONFIRMAR, T_MOD_ADD, 30, "cargar un driver"}, {"modprobe -r {P}", CONFIRMAR, T_MOD_DEL, 30, "descargar un driver que no esté en uso"},
    {"rc-service {P} start", CONFIRMAR, T_SRV, 30, "iniciar un servicio"}, {"rc-service {P} stop", CONFIRMAR, T_SRV, 30, ""}, {"rc-service {P} restart", CONFIRMAR, T_SRV, 30, ""},
    {"rfkill unblock {RF}", CONFIRMAR, T_RF, 10, "desbloquear Wi-Fi/Bluetooth"}, {"rfkill block {RF}", CONFIRMAR, T_RF, 10, ""},
    {"ip link set {IF} up", CONFIRMAR, T_LINK, 10, "prender una interfaz"}, {"ip link set {IF} down", CONFIRMAR, T_LINK, 10, ""},
    {"udhcpc -i {IF} -n -q", CONFIRMAR, T_DHCP, 30, "pedir IP por DHCP"},
    {"iwctl station {IF} connect {SSID}", CONFIRMAR, T_IW_CON, 30, "conectar a una red guardada (la clave la escribe el dueño con: wifi conectar)"},
    {"iwctl station {IF} disconnect", CONFIRMAR, T_IW_DES, 10, ""},
    {"amixer sset {P} {VOL}", CONFIRMAR, T_VOL, 10, "volumen: 0-100%, mute, unmute"}, {"amixer set {P} {VOL}", CONFIRMAR, T_VOL, 10, ""},
    {"amixer -c {N} sset {P} {VOL}", CONFIRMAR, T_VOL, 10, "volumen de la placa N"},
    {"alsaucm -c {P} set _verb HiFi", CONFIRMAR, T_VOL, 20, "activar el perfil de audio de la placa (Intel Bay Trail/Cherry Trail y otras con UCM)"},
    {"alsactl init", CONFIRMAR, T_VOL, 20, "volumen y salidas por defecto en todas las placas"},
    {"speaker-test -c 2 -t sine -l 1", CONFIRMAR, T_VOL, 25, "probar los parlantes (suena unos segundos)"},
    {"reparar {P}", CONFIRMAR, T_VOL, 120, "revisar, arreglar y comprobar, sin internet: todo, hora, sonido, barra, wifi o guardado"},
    {"brillo {N}", CONFIRMAR, T_BRILLO, 5, "brillo de pantalla en % (5 a 100)"},
    {"escritorio {P} {P}", CONFIRMAR, T_ASP, 60, "aspecto del escritorio: " ASPECTO},
    {"impresora instalar {U}", CONFIRMAR, T_IMP, 900, "instalar la impresora completa: programas, controlador, cola y predeterminada. {U} = auto o la dirección que da impresora buscar"},
    {"impresora quitar {P}", CONFIRMAR, T_IMPQ, 30, ""}, {"impresora probar", CONFIRMAR, T_IMPP, 120, "imprimir una hoja de prueba (gasta una hoja)"},
    {"servicio impresion prender", CONFIRMAR, T_SRVO, 40, "servicio de impresión"}, {"servicio impresion apagar", CONFIRMAR, T_SRVO, 40, ""}, {"servicio bluetooth apagar", CONFIRMAR, T_SRVO, 40, ""},
    {"bluetooth prender", CONFIRMAR, T_BT, 300, "instalar lo que falte y prender Bluetooth"},
    {"bluetooth conectar {M}", CONFIRMAR, T_BTC, 80, "emparejar un aparato ({M} = dirección que da bluetooth buscar)"}, {"bluetooth olvidar {M}", CONFIRMAR, T_BTC, 20, ""},
    {"hora sincronizar", CONFIRMAR, T_HORA, 30, "poner en hora el reloj desde internet"},
    {"hora zona {Z}", CONFIRMAR, T_ZONA, 5, "zona horaria, ej: America/Argentina/Cordoba"},
};
#define NREG ((int)(sizeof REGLAS / sizeof *REGLAS))

/* lo que nunca, con el motivo en criollo */
static const struct { const char *cmd, *por; } NUNCA[] = {
    {"rm", "borrar archivos"}, {"rmdir", "borrar carpetas"}, {"shred", "destruir archivos"}, {"dd", "escribir discos crudos"},
    {"mkfs", "formatear"}, {"fdisk", "particionar"}, {"sfdisk", "particionar"}, {"cfdisk", "particionar"}, {"parted", "particionar"}, {"sgdisk", "particionar"},
    {"gdisk", "particionar"}, {"wipefs", "borrar discos"}, {"blkdiscard", "borrar discos"}, {"mount", "montar discos (solo se permite mirar con 'mount' solo)"}, {"umount", "desmontar"},
    {"grub-install", "tocar el arranque"}, {"efibootmgr", "tocar el arranque"}, {"octo-instalar", "instalar OCTOPUS (solo lo hace el dueño)"}, {"octo-instalar-gui", "instalar OCTOPUS (solo lo hace el dueño)"}, {"gparted", "tocar las particiones (solo lo hace el dueño)"}, {"octo-actualizar", "actualizar OCTOPUS (solo lo hace el dueño)"},
    {"sh", "abrir una consola"}, {"ash", "abrir una consola"}, {"bash", "abrir una consola"}, {"zsh", "abrir una consola"}, {"dash", "abrir una consola"}, {"busybox", "abrir una consola"},
    {"sudo", "tomar privilegios"}, {"su", "tomar privilegios"}, {"doas", "tomar privilegios"}, {"eval", "ejecutar texto libre"}, {"exec", "ejecutar texto libre"}, {"env", "ejecutar texto libre"},
    {"chmod", "cambiar permisos"}, {"chown", "cambiar dueños"}, {"passwd", "cambiar credenciales"}, {"chpasswd", "cambiar credenciales"}, {"adduser", "crear usuarios"}, {"deluser", "borrar usuarios"},
    {"kill", "matar procesos"}, {"killall", "matar procesos"}, {"pkill", "matar procesos"}, {"reboot", "reiniciar (solo el dueño)"}, {"poweroff", "apagar (solo el dueño)"}, {"halt", "apagar"}, {"shutdown", "apagar"},
    {"wget", "descargar y ejecutar"}, {"curl", "descargar"}, {"nc", "abrir conexiones"}, {"python3", "ejecutar programas (para eso está la jaula de Python)"}, {"python", "ejecutar programas (jaula de Python)"}, {"perl", "ejecutar programas"},
    {"insmod", "cargar módulos sin verificar (usá modprobe)"}, {"rmmod", "descargar módulos sin verificar (usá modprobe -r)"}, {"sysctl", "cambiar el kernel"},
    {"mv", "mover archivos"}, {"cp", "copiar archivos"}, {"ln", "enlazar archivos"}, {"tee", "escribir archivos"}, {"sed", "editar archivos"}, {"vi", "editar archivos"}, {"nano", "editar archivos"},
    {"crontab", "programar tareas"}, {"iptables", "cambiar el cortafuegos"}, {"nft", "cambiar el cortafuegos"}, {"ssh", "conectarse a otros equipos"}, {"scp", "copiar a otros equipos"},
    {"nmap", "escanear (usá escanear_red, solo tu red)"}, {"hwclock", "cambiar el reloj"}, {"setfont", "cambiar la consola"},
};

static const char *PATRONES_LEER[] = {
    "/proc/cpuinfo", "/proc/meminfo", "/proc/cmdline", "/proc/version", "/proc/modules", "/proc/loadavg", "/proc/uptime", "/proc/mounts", "/proc/swaps",
    "/proc/partitions", "/proc/interrupts", "/proc/asound/*", "/proc/bus/input/devices", "/proc/bus/pci/devices", "/proc/net/wireless", "/proc/net/dev", "/proc/net/route",
    "/etc/alpine-release", "/etc/os-release", "/etc/apk/world", "/etc/apk/repositories", "/etc/resolv.conf", "/etc/hostname", "/etc/octopus/version", "/etc/iwd/main.conf",
    "/run/octopus/hardware.txt", "/run/octopus/red.txt", "/run/octopus/drivers.txt", "/run/octopus/iwd.log", "/run/octopus/ia-local.txt", "/run/octopus/registro.log",
    "/run/octopus/persist.log", "/run/persona/*.log", "/var/log/*", "/sys/class/*", "/sys/bus/*", "/sys/module/*", "/sys/block/*", "/sys/devices/*", "/sys/firmware/acpi/*",
    "/lib/modules/*", NULL};
static const char *PATRONES_LISTAR[] = {"/lib/firmware", "/lib/firmware/*", "/lib/modules", "/lib/modules/*", "/sys", "/sys/*", "/dev", "/dev/*", "/etc/apk",
    "/proc/asound", "/proc/asound/*", "/var/log", "/run/octopus", "/usr/share/applications", NULL};
static const char *RAICES[] = {"/proc/", "/sys/", "/etc/", "/run/octopus/", "/run/persona/", "/var/log/", "/lib/modules/", "/lib/firmware", "/dev", "/usr/share/applications", NULL};
static const char *MOD_PROTEGIDOS[] = {"squashfs", "overlay", "loop", "isofs", "usb_storage", "uas", "sd_mod", "sr_mod", "cdrom", "xhci_hcd", "xhci_pci", "ehci_hcd",
    "ehci_pci", "ohci_hcd", "ohci_pci", "uhci_hcd", "vfat", "fat", "ahci", "libata", "libahci", "nvme", "nvme_core", "scsi_mod", "evdev", "usbhid", "hid_generic", "i8042", NULL};

static int en_lista(const char *s, const char *const *l) { for (int i = 0; l[i]; i++) if (!strcmp(s, l[i])) return 1; return 0; }
static int coincide(const char *p, const char *const *pat) { for (int i = 0; pat[i]; i++) if (!fnmatch(pat[i], p, 0)) return 1; return 0; }
static int ruta_ok(const char *p, const char *const *pat, char *real, size_t n) {
    if (p[0] != '/' || strstr(p, "..") || strstr(p, "//") || !coincide(p, pat)) return 0;
    char r[PATH_MAX]; if (!realpath(p, r)) { snprintf(real, n, "%s", p); return 1; }   /* no existe: se informa al abrir */
    int ok = 0; for (int i = 0; RAICES[i]; i++) if (!strncmp(r, RAICES[i], strlen(RAICES[i]))) ok = 1;
    if (strncmp(r, "/proc/", 6) && strncmp(r, "/sys/", 5) && strncmp(r, "/dev", 4) && !coincide(r, pat)) ok = 0;   /* sin escapes por enlaces */
    for (const char *m = r; *m; m++) if (!strncasecmp(m, "shadow", 6) || !strncasecmp(m, "token", 5) || !strncasecmp(m, ".psk", 4) || !strncasecmp(m, "clave", 5)) ok = 0;
    snprintf(real, n, "%s", r); return ok;
}
static int nombre_ok(const char *s) {
    size_t l = strlen(s); if (!l || l > 64 || !isalnum((unsigned char)s[0])) return 0;
    for (; *s; s++) if (!isalnum((unsigned char)*s) && !strchr("._+-", *s)) return 0;
    return 1;
}
static int iface_ok(const char *s) { size_t l = strlen(s); if (!l || l > 15 || !isalnum((unsigned char)s[0])) return 0; for (; *s; s++) if (!isalnum((unsigned char)*s) && !strchr("._-", *s)) return 0; return 1; }
static int num_ok(const char *s) { size_t l = strlen(s); if (!l || l > 3) return 0; for (; *s; s++) if (!isdigit((unsigned char)*s)) return 0; return 1; }
static int host_ok(const char *s) { size_t l = strlen(s); if (!l || l > 253 || s[0] == '-') return 0; for (; *s; s++) if (!isalnum((unsigned char)*s) && !strchr(".:-", *s)) return 0; return 1; }
static int rf_ok(const char *s) { return !strcmp(s, "wifi") || !strcmp(s, "wlan") || !strcmp(s, "bluetooth") || !strcmp(s, "all") || (num_ok(s) && strlen(s) <= 2); }
static int vol_ok(const char *s) { size_t l = strlen(s); if (!strcmp(s, "mute") || !strcmp(s, "unmute") || !strcmp(s, "toggle")) return 1; return l >= 2 && (s[l-1] == '%' || (l > 2 && s[l-2] == '%' && strchr("+-", s[l-1]) && l--)) && l <= 4 && strspn(s, "0123456789") == l - 1 && atoi(s) <= 100; }
static int zona_ok(const char *s) {
    for (const char *c = s; *c; c++) if (!isalnum((unsigned char)*c) && !strchr("/_+-", *c)) return 0;
    char p[200]; struct stat st; snprintf(p, sizeof p, "/usr/share/zoneinfo/%.100s", s);
    return isupper((unsigned char)s[0]) && strlen(s) < 60 && !strstr(s, "//") && !stat(p, &st) && S_ISREG(st.st_mode);
}
static int aspecto_ok(const char *k, const char *v) {
    static const struct { const char *k, *v; int min, max; } T[] = {{"barra", "abajo arriba", 0, 0}, {"reloj", "hora segundos fecha", 0, 0}, {"tema", "azul verde violeta rojo", 0, 0},
        {"fondo", "atardecer liso octopus laboratorio oscuro", 0, 0}, {"efectos", "auto altos livianos", 0, 0}, {"bateria", "mostrar ocultar", 0, 0}, {"red", "mostrar ocultar", 0, 0}, {"terminal", "mostrar ocultar", 0, 0},
        {"ventanas", "mostrar ocultar", 0, 0}, {"barra_alto", NULL, 30, 80}, {"letra", NULL, 80, 160}};
    for (size_t i = 0; i < sizeof T / sizeof *T; i++) if (!strcmp(k, T[i].k)) {
        if (!T[i].v) return strspn(v, "0123456789") == strlen(v) && strlen(v) < 4 && atoi(v) >= T[i].min && atoi(v) <= T[i].max;
        char l[80]; snprintf(l, sizeof l, "%s", T[i].v); char *sv; for (char *x = strtok_r(l, " ", &sv); x; x = strtok_r(NULL, " ", &sv)) if (!strcmp(x, v)) return 1;
        return 0;
    }
    return 0;
}
/* dirección de impresora: solo las que da "impresora buscar" (USB, o un equipo de una red privada) */
static int imp_ok(const char *s) {
    if (!strcmp(s, "auto")) return 1;
    for (const char *c = s; *c; c++) if (!isalnum((unsigned char)*c) && !strchr(":/._-", *c)) return 0;
    if (!strncmp(s, "usb:", 4)) return strlen(s) < 70 && !strchr(s, '/');
    const char *h = !strncmp(s, "ipp://", 6) ? s + 6 : !strncmp(s, "socket://", 9) ? s + 9 : NULL; unsigned a, b, c, d; int n = 0;
    return h && strlen(s) < 180 && sscanf(h, "%u.%u.%u.%u%n", &a, &b, &c, &d, &n) == 4 && h[n] == ':' && b < 256 && c < 256 && d < 256 && (a == 10 || (a == 172 && b >= 16 && b < 32) || (a == 192 && b == 168));
}
static int mac_ok(const char *s) { if (strlen(s) != 17) return 0; for (int i = 0; i < 17; i++) if (i % 3 == 2 ? s[i] != ':' : !isxdigit((unsigned char)s[i])) return 0; return 1; }
static int ssid_ok(const char *s) { size_t l = strlen(s); if (!l || l > 32 || s[0] == '-') return 0; for (; *s; s++) if (!isalnum((unsigned char)*s) && !strchr("._-", *s)) return 0; return 1; }

/* parte el comando en palabras; rechaza todo lo que huela a shell */
static int partir_cmd(const char *cmd, char tok[MAXTOK][256], int *nt, char *motivo, size_t nm) {
    size_t l = strlen(cmd); *nt = 0; int patron = motivo == NULL; char m0[8]; if (patron) { motivo = m0; nm = sizeof m0; }
    if (!l) { snprintf(motivo, nm, "comando vacío"); return -1; }
    if (l > 300) { snprintf(motivo, nm, "comando demasiado largo"); return -1; }
    for (const unsigned char *c = (const unsigned char *)cmd; *c && !patron; c++) {
        if (*c < 0x20 || *c == 0x7f) { snprintf(motivo, nm, "tiene caracteres de control o saltos de línea"); return -1; }
        if (strchr(";|&$`<>(){}[]\\'\"*?~!#^", *c)) { snprintf(motivo, nm, "tiene el símbolo '%c': no hay shell, solo comandos de la lista", *c); return -1; }
    }
    const char *p = cmd;
    while (*p) {
        while (*p == ' ') p++;
        if (!*p) break;
        if (*nt >= MAXTOK) { snprintf(motivo, nm, "demasiadas palabras"); return -1; }
        size_t k = strcspn(p, " "); if (k >= 256) { snprintf(motivo, nm, "palabra demasiado larga"); return -1; }
        memcpy(tok[*nt], p, k); tok[*nt][k] = 0; (*nt)++; p += k;
    }
    return *nt ? 0 : -1;
}

/* ¿las palabras encajan en el patrón? */
static int encaja(const regla_t *r, char tok[MAXTOK][256], int nt) {
    char pat[MAXTOK][256]; int np;
    if (partir_cmd(r->patron, pat, &np, NULL, 0)) return 0;
    int i = 0;
    for (int j = 0; j < np; j++) {
        const char *x = pat[j];
        if (!strcmp(x, "{P+}")) {
            int c = 0; for (; i < nt && c < 5; i++, c++) if (!nombre_ok(tok[i])) return 0;
            if (!c || i != nt) return 0;
            continue;
        }
        if (i >= nt) return 0;
        const char *t = tok[i++]; char real[PATH_MAX];
        if (x[0] != '{') { if (strcmp(x, t)) return 0; continue; }
        int ok = !strcmp(x, "{P}") ? nombre_ok(t) : !strcmp(x, "{IF}") ? iface_ok(t) : !strcmp(x, "{N}") ? num_ok(t) : !strcmp(x, "{H}") ? host_ok(t)
               : !strcmp(x, "{RF}") ? rf_ok(t) : !strcmp(x, "{VOL}") ? vol_ok(t) : !strcmp(x, "{SSID}") ? ssid_ok(t) : !strcmp(x, "{Z}") ? zona_ok(t) : !strcmp(x, "{U}") ? imp_ok(t) : !strcmp(x, "{M}") ? mac_ok(t)
               : !strcmp(x, "{R}") ? ruta_ok(t, PATRONES_LEER, real, sizeof real) : !strcmp(x, "{D}") ? ruta_ok(t, PATRONES_LISTAR, real, sizeof real) : 0;
        if (!ok) return 0;
    }
    return i == nt;
}
static int dmesg_ok(char tok[MAXTOK][256], int nt) {
    for (int i = 1; i < nt; i++) {
        const char *t = tok[i];
        if (!strcmp(t, "-T") || !strcmp(t, "-H") || !strcmp(t, "-x") || !strcmp(t, "--ctime") || !strcmp(t, "-k")) continue;
        if (!strncmp(t, "--level=", 8)) continue;
        if (!strcmp(t, "-l") && i + 1 < nt) { i++; continue; }
        return 0;
    }
    return 1;
}
static void leer_linea(const char *p, char *o, size_t n) { o[0] = 0; FILE *f = fopen(p, "r"); if (!f) return; if (fgets(o, (int)n, f)) o[strcspn(o, "\n")] = 0; fclose(f); }
static int proceso(const char *comm) {
    DIR *d = opendir("/proc"); struct dirent *e; int hay = 0;
    while (d && (e = readdir(d)) && !hay) { if (!isdigit((unsigned char)e->d_name[0])) continue; char p[64], c[64]; snprintf(p, sizeof p, "/proc/%s/comm", e->d_name); leer_linea(p, c, sizeof c); if (!strcmp(c, comm)) hay = 1; }
    if (d) closedir(d);
    return hay;
}
static int en_base(const char *paq) {        /* paquetes del sistema base (los de la ISO) */
    char *b = leer_archivo("/etc/octopus/apk-base", 65536); if (!b) return 0;
    int hay = 0; char *s = b, *sv; for (char *l = strtok_r(s, "\n", &sv); l && !hay; l = strtok_r(NULL, "\n", &sv)) { l[strcspn(l, "<>=~ ")] = 0; if (!strcmp(l, paq)) hay = 1; }
    free(b); return hay;
}

/* clasifica: devuelve LIBRE/CONFIRMAR/PROHIBIDO; *r apunta a la regla (o NULL para dmesg) */
static int clasificar(const char *cmd, char tok[MAXTOK][256], int *nt, const regla_t **r, char *motivo, size_t nm) {
    *r = NULL; motivo[0] = 0;
    if (partir_cmd(cmd, tok, nt, motivo, nm)) return PROHIBIDO;
    const char *b = strrchr(tok[0], '/') ? strrchr(tok[0], '/') + 1 : tok[0];
    if (tok[0][0] == '/') { snprintf(motivo, nm, "escribí el comando sin ruta (ej. 'lspci', no '/usr/bin/lspci')"); return PROHIBIDO; }
    if (!strcmp(b, "dmesg")) { if (dmesg_ok(tok, *nt)) { snprintf(motivo, nm, "solo mira los mensajes del kernel"); return LIBRE; } snprintf(motivo, nm, "dmesg solo admite -T, --level=... o -l ... (no puede borrar ni cambiar nada)"); return PROHIBIDO; }
    for (int i = 0; i < NREG; i++) if (encaja(&REGLAS[i], tok, *nt)) {
        *r = &REGLAS[i];
        if (REGLAS[i].tipo == T_APK_ADD) for (int k = 2; k < *nt; k++) if (!strcmp(tok[k], "linux-firmware") || !strcmp(tok[k], "linux-firmware-any") || !strcmp(tok[k], "linux-firmware-other")) {
            snprintf(motivo, nm, "'%s' son TODOS los firmwares juntos (cientos de MB, no entran en la RAM): pedí solo el que hace falta, por ejemplo linux-firmware-intel o linux-firmware-realtek, según el diagnóstico", tok[k]); return PROHIBIDO; }
        if (REGLAS[i].tipo == T_APK_DEL) for (int k = 2; k < *nt; k++) if (en_base(tok[k])) { snprintf(motivo, nm, "'%s' es parte del sistema base de OCTOPUS: no se puede quitar", tok[k]); return PROHIBIDO; }
        if (REGLAS[i].tipo == T_MOD_DEL) { char m[80]; snprintf(m, sizeof m, "%s", tok[2]); for (char *c = m; *c; c++) if (*c == '-') *c = '_';
            if (en_lista(m, MOD_PROTEGIDOS)) { snprintf(motivo, nm, "el módulo %s sostiene el pendrive, los discos o el teclado: no se descarga", m); return PROHIBIDO; } }
        if (REGLAS[i].tipo == T_LINK && !strcmp(tok[4], "down") && proceso("dropbearmulti")) { snprintf(motivo, nm, "hay una puerta SSH abierta que puede depender de la red: no se apaga una interfaz"); return PROHIBIDO; }
        if (REGLAS[i].tipo == T_BRILLO && (atoi(tok[1]) < 5 || atoi(tok[1]) > 100)) { snprintf(motivo, nm, "el brillo va de 5 a 100"); return PROHIBIDO; }
        if (REGLAS[i].tipo == T_ASP && !aspecto_ok(tok[1], tok[2])) { snprintf(motivo, nm, "no puedo poner '%s %s'. Se puede: " ASPECTO, tok[1], tok[2]); return PROHIBIDO; }
        if (!strcmp(tok[0], "ping") && (atoi(tok[2]) < 1 || atoi(tok[2]) > 5)) { snprintf(motivo, nm, "ping: de 1 a 5 paquetes"); return PROHIBIDO; }
        if (!strcmp(tok[0], "tail") && *nt == 4 && atoi(tok[2]) > 200) { snprintf(motivo, nm, "tail: hasta 200 líneas"); return PROHIBIDO; }
        snprintf(motivo, nm, "%s", REGLAS[i].riesgo == LIBRE ? "solo mira, no cambia nada" : "cambia el sistema: necesita tu permiso; antes guardo un punto de retorno");
        return REGLAS[i].riesgo;
    }
    for (size_t i = 0; i < sizeof NUNCA / sizeof *NUNCA; i++)
        if (!strcmp(b, NUNCA[i].cmd) || (!strncmp(NUNCA[i].cmd, "mkfs", 4) && !strncmp(b, "mkfs", 4)) || (!strncmp(b, "octo-", 5)) || !strncmp(b, "grub", 4)) {
            snprintf(motivo, nm, "prohibido para cualquier IA: %s", !strncmp(b, "octo-", 5) ? "tocar los programas de OCTOPUS" : !strncmp(b, "grub", 4) ? "tocar el arranque" : NUNCA[i].por);
            return PROHIBIDO;
        }
    snprintf(motivo, nm, "'%s' así no está en la lista de comandos permitidos (ver: octo-linux comandos)", cmd);
    return PROHIBIDO;
}

/* ---------- ocultar secretos en cualquier salida ---------- */
static void ocultar(char *s) {
    const char *cfgs[] = {"/run/octopus/config.txt", "/data/octopus/config.txt", NULL};
    for (int i = 0; cfgs[i]; i++) {
        char *b = leer_archivo(cfgs[i], 20000); if (!b) continue;
        char *sv; for (char *l = strtok_r(b, "\n", &sv); l; l = strtok_r(NULL, "\n", &sv)) {
            char *e = strchr(l, '='); if (!e || (strncmp(l, "ia_clave", 8) && strncmp(l, "ntfy_tema", 9))) continue;
            const char *v = e + 1; size_t lv = strlen(v); if (lv < 6) continue;
            for (char *p; (p = strstr(s, v)); ) { memset(p, '*', lv); }
        }
        free(b);
    }
    for (char *l = s; l && *l; ) {               /* renglones con claves de Wi-Fi */
        char *fin = strchr(l, '\n'); size_t n = fin ? (size_t)(fin - l) : strlen(l);
        char tmp[512]; snprintf(tmp, sizeof tmp, "%.*s", (int)(n < 511 ? n : 511), l);
        if (strcasestr(tmp, "passphrase") || strcasestr(tmp, "presharedkey") || strcasestr(tmp, "psk=")) { memset(l, ' ', n); if (n >= 8) memcpy(l, "[oculto]", 8); }
        l = fin ? fin + 1 : NULL;
    }
}

/* ---------- ejecutar sin shell, con tiempo y salida acotados ---------- */
static const char *DIRS[] = {"/usr/sbin", "/usr/bin", "/sbin", "/bin", NULL};
static int buscar_bin(const char *n, char *p, size_t np) {
    /* las piezas propias que usan las reglas; como comando suelto, todo "octo-*" sigue PROHIBIDO */
    if (!strcmp(n, "octo-aspecto") || !strcmp(n, "octo-cloud") || !strcmp(n, "octo-equipo") || !strcmp(n, "octo-volumen")) { snprintf(p, np, "/octopus/bin/%s", n); return access(p, X_OK); }
    for (int i = 0; DIRS[i]; i++) { snprintf(p, np, "%s/%s", DIRS[i], n); if (!access(p, X_OK)) return 0; }
    return -1;
}
static int correr_argv(char tok[MAXTOK][256], int nt, int espera, buf_t *o) {
    char bin[300]; if (buscar_bin(tok[0], bin, sizeof bin)) { bput(o, "herramienta no instalada en esta imagen: %s\n", tok[0]); return 127; }
    char *argv[MAXTOK + 1]; argv[0] = bin; for (int i = 1; i < nt; i++) argv[i] = tok[i]; argv[nt] = NULL;
    int p[2]; if (pipe(p)) return -1;
    pid_t pid = fork(); if (pid < 0) return -1;
    if (pid == 0) {
        setsid(); int nul = open("/dev/null", O_RDWR); dup2(nul, 0); dup2(p[1], 1); dup2(p[1], 2); close(p[0]); if (p[1] > 2) close(p[1]);
        if (nul > 2) close(nul);
        char *env[] = {"PATH=/usr/sbin:/usr/bin:/sbin:/bin", "LANG=C.UTF-8", "HOME=/root", "TERM=dumb", NULL};
        execve(bin, argv, env); _exit(127);
    }
    close(p[1]); fcntl(p[0], F_SETFL, O_NONBLOCK);
    struct timespec t0, t; clock_gettime(CLOCK_MONOTONIC, &t0); int vence = 0, st = 0, salio = 0; char tira[4096];
    for (;;) {
        struct pollfd pf = {p[0], POLLIN, 0}; int r = poll(&pf, 1, 200);
        if (r > 0) {
            ssize_t k = read(p[0], tira, sizeof tira);
            if (k > 0) { if (o->l + (size_t)k + 1 < o->n) { memcpy(o->b + o->l, tira, (size_t)k); o->l += (size_t)k; o->b[o->l] = 0; } else o->recortado = 1; }
            else if (k == 0 || (k < 0 && errno != EAGAIN)) break;
        }
        if (r == 0) { if (salio) break; salio = waitpid(pid, &st, WNOHANG) == pid; }      /* terminó, pero dejó un servicio andando que heredó la salida: no se lo espera */
        clock_gettime(CLOCK_MONOTONIC, &t);      /* no el reloj de pared: "hora sincronizar" lo mueve */
        if (t.tv_sec - t0.tv_sec > espera) { vence = 1; kill(-pid, SIGKILL); break; }
    }
    close(p[0]); if (!salio) waitpid(pid, &st, 0);
    if (vence) { bput(o, "\n[cortado: tardó más de %d s]\n", espera); return 124; }
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

/* ---------- comandos que hace el propio tentáculo (sin programas externos) ---------- */
static int b_cat(const char *p, buf_t *o, int ultimas) {
    int fd = open(p, O_RDONLY | O_NONBLOCK | O_NOFOLLOW); if (fd < 0) { bput(o, "no se puede leer %s: %s\n", p, strerror(errno)); return 1; }
    struct stat st; if (fstat(fd, &st) || S_ISDIR(st.st_mode)) { close(fd); bput(o, "%s es una carpeta: usá ls\n", p); return 1; }
    static char b[MAXOUT]; size_t l = 0; ssize_t k;
    if (ultimas > 0 && S_ISREG(st.st_mode) && st.st_size > (off_t)sizeof b - 1) lseek(fd, st.st_size - (off_t)(sizeof b - 1), SEEK_SET);
    while (l + 1 < sizeof b && (k = read(fd, b + l, sizeof b - 1 - l)) > 0) l += (size_t)k;
    close(fd); b[l] = 0;
    char *ini = b;
    if (ultimas > 0) { int c = 0; char *s = b + l; while (s > b) { s--; if (*s == '\n' && s + 1 < b + l && ++c > ultimas) { s++; break; } } ini = s; }
    bput(o, "%s", ini); if (l && b[l - 1] != '\n') bput(o, "\n");
    return 0;
}
static int b_ls(const char *p, buf_t *o, int largo) {
    struct dirent **l; int n = scandir(p, &l, NULL, alphasort);
    if (n < 0) { bput(o, "no se puede listar %s: %s\n", p, strerror(errno)); return 1; }
    for (int i = 0; i < n; i++) {
        if (l[i]->d_name[0] == '.' && largo < 2) { free(l[i]); continue; }
        if (largo) { char q[PATH_MAX]; struct stat st; snprintf(q, sizeof q, "%s/%s", p, l[i]->d_name);
            if (!lstat(q, &st)) bput(o, "%c %10lld %s\n", S_ISDIR(st.st_mode) ? 'd' : S_ISLNK(st.st_mode) ? 'l' : '-', (long long)st.st_size, l[i]->d_name); }
        else bput(o, "%s\n", l[i]->d_name);
        free(l[i]);
    }
    free(l); return 0;
}
static const char *NIVELES[] = {"emerg", "alert", "crit", "err", "warn", "notice", "info", "debug"};
static int b_dmesg(char tok[MAXTOK][256], int nt, buf_t *o, int max_lineas) {
    int quiero[8] = {1, 1, 1, 1, 1, 1, 1, 1}; char lista[256] = "";
    for (int i = 1; i < nt; i++) { if (!strncmp(tok[i], "--level=", 8)) snprintf(lista, sizeof lista, "%s", tok[i] + 8); else if (!strcmp(tok[i], "-l") && i + 1 < nt) snprintf(lista, sizeof lista, "%s", tok[++i]); }
    if (lista[0]) { for (int k = 0; k < 8; k++) quiero[k] = 0; char *sv; for (char *x = strtok_r(lista, ",", &sv); x; x = strtok_r(NULL, ",", &sv)) for (int k = 0; k < 8; k++) if (!strcmp(x, NIVELES[k]) || (!strcmp(x, "warning") && k == 4) || (!strcmp(x, "error") && k == 3)) quiero[k] = 1; }
    int tam = klogctl(10, NULL, 0); if (tam <= 0) tam = 1 << 20;
    char *b = malloc((size_t)tam + 1); int n = klogctl(3, b, tam);
    if (n < 0) { bput(o, "no puedo leer los mensajes del kernel: %s\n", strerror(errno)); free(b); return 1; }
    b[n] = 0;
    char *lin[4096]; int c = 0; char *sv;
    for (char *l = strtok_r(b, "\n", &sv); l; l = strtok_r(NULL, "\n", &sv)) {
        int nv = 6; if (l[0] == '<' && isdigit((unsigned char)l[1])) { nv = atoi(l + 1) & 7; l = strchr(l, '>') ? strchr(l, '>') + 1 : l; }
        if (quiero[nv]) { lin[c % 4096] = l; c++; }
    }
    int desde = c > max_lineas ? c - max_lineas : 0;
    for (int i = desde; i < c; i++) bput(o, "%s\n", lin[i % 4096]);
    if (!c) bput(o, "(sin mensajes de ese nivel)\n");
    free(b); return 0;
}
static int ruta_brillo(char *p, size_t n) {
    DIR *d = opendir("/sys/class/backlight"); struct dirent *e; int ok = -1;
    while (d && (e = readdir(d))) if (e->d_name[0] != '.') { snprintf(p, n, "/sys/class/backlight/%s", e->d_name); ok = 0; break; }
    if (d) closedir(d);
    return ok;
}
static long leer_num(const char *p) { char l[64]; leer_linea(p, l, sizeof l); return l[0] ? atol(l) : -1; }
static int brillo_pct(void) { char d[200], p[260]; if (ruta_brillo(d, sizeof d)) return -1; snprintf(p, sizeof p, "%s/max_brightness", d); long mx = leer_num(p); snprintf(p, sizeof p, "%s/brightness", d); long v = leer_num(p); return mx > 0 && v >= 0 ? (int)((v * 100 + mx / 2) / mx) : -1; }
static int b_brillo(int pct, buf_t *o) {
    char d[200], p[260]; if (ruta_brillo(d, sizeof d)) { bput(o, "esta pantalla no tiene control de brillo en /sys/class/backlight\n"); return 1; }
    snprintf(p, sizeof p, "%s/max_brightness", d); long mx = leer_num(p); if (mx <= 0) { bput(o, "no pude leer el brillo máximo\n"); return 1; }
    snprintf(p, sizeof p, "%s/brightness", d); char v[32]; snprintf(v, sizeof v, "%ld\n", mx * pct / 100);
    int fd = open(p, O_WRONLY); if (fd < 0 || write(fd, v, strlen(v)) < 0) { bput(o, "no pude cambiar el brillo: %s\n", strerror(errno)); if (fd >= 0) close(fd); return 1; }
    close(fd); bput(o, "brillo en %d%%\n", pct); return 0;
}

static int aspecto(const char *sub, const char *k, const char *v, buf_t *o) {
    char t[MAXTOK][256]; snprintf(t[0], 256, "octo-aspecto"); snprintf(t[1], 256, "%s", sub); snprintf(t[2], 256, "%s", k); if (v) snprintf(t[3], 256, "%s", v);
    return correr_argv(t, v ? 4 : 3, 60, o);
}
static void aspecto_ver(const char *k, char *b, size_t n) { buf_t o = {b, n, 0, 0}; b[0] = 0; if (aspecto("ver", k, NULL, &o)) b[0] = 0; b[strcspn(b, "\n")] = 0; }
static void zona_actual(char *z, size_t n) {
    char p[300]; ruta_datos(p, sizeof p, "zona.txt"); leer_linea(p, z, n); if (!z[0]) snprintf(z, n, "America/Argentina/Cordoba");
}
/* octo-equipo hace lo que tiene que quedar: paquetes, servicios, impresoras y Bluetooth */
static int equipo(char tok[MAXTOK][256], int nt, int espera, buf_t *o) {
    char t[MAXTOK][256]; snprintf(t[0], 256, "octo-equipo"); for (int i = 0; i < nt && i + 1 < MAXTOK; i++) snprintf(t[i + 1], 256, "%s", tok[i]);
    return correr_argv(t, nt + 1, espera, o);
}
static int equipo_txt(const char *cmd, char *b, size_t n) {
    char t[MAXTOK][256]; int nt; char m[80]; buf_t o = {b, n, 0, 0}; b[0] = 0; if (partir_cmd(cmd, t, &nt, m, sizeof m)) return -1;
    int rc = equipo(t, nt, 60, &o); size_t l = strlen(b); while (l && b[l - 1] == '\n') b[--l] = 0; return rc;
}
/* ejecuta un comando ya clasificado */
static int correr(char tok[MAXTOK][256], int nt, const regla_t *r, buf_t *o) {
    const char *b = tok[0];
    if (!strcmp(b, "dmesg")) return b_dmesg(tok, nt, o, 200);
    if (!strcmp(b, "cat")) { char real[PATH_MAX]; ruta_ok(tok[1], PATRONES_LEER, real, sizeof real); return b_cat(real, o, 0); }
    if (!strcmp(b, "tail")) { char real[PATH_MAX]; const char *f = tok[nt - 1]; ruta_ok(f, PATRONES_LEER, real, sizeof real); return b_cat(real, o, nt == 4 ? atoi(tok[2]) : 10); }
    if (!strcmp(b, "ls")) { char real[PATH_MAX]; ruta_ok(tok[nt - 1], PATRONES_LISTAR, real, sizeof real); return b_ls(real, o, nt == 3 ? (strcmp(tok[1], "-la") ? 1 : 2) : 0); }
    if (!strcmp(b, "impresora") || !strcmp(b, "bluetooth") || !strcmp(b, "servicio") || !strcmp(b, "paquetes")) return equipo(tok, nt, r ? r->espera : 30, o);
    if (!strcmp(b, "video")) {
        char t[MAXTOK][256]; static char x[60000]; buf_t d = {x, sizeof x, 0, 0}; char *g; int n = 0; x[0] = 0; snprintf(t[0], 256, "lspci"); correr_argv(t, 1, 5, &d);
        for (char *l = strtok_r(x, "\n", &g); l; l = strtok_r(NULL, "\n", &g)) { char *c = strstr(l, "VGA compatible controller: "); if (!c) c = strstr(l, "3D controller: "); if (!c) c = strstr(l, "Display controller: "); if (!c) continue; c = strstr(c, ": ") + 2; char *r = strstr(c, " (rev"); if (r) *r = 0; bput(o, "%s%s", n++ ? "\nTambién tiene: " : "Placa de video: ", c); }
        bput(o, n ? ".\n" : "No encontré ninguna placa de video.\n"); return 0; }
    if (!strcmp(b, "brillo") && nt == 1) { int p = brillo_pct(); if (p < 0) bput(o, "Esta pantalla no informa el brillo (pasa con los monitores de escritorio).\n"); else bput(o, "El brillo está en %d%%.\n", p); return 0; }
    if (!strcmp(b, "volumen")) {                                       /* el mismo número que muestra la barra */
        char t[MAXTOK][256], x[200] = "", y[200] = ""; buf_t d = {x, sizeof x, 0, 0}, e = {y, sizeof y, 0, 0}; snprintf(t[0], 256, "octo-volumen"); snprintf(t[1], 256, "numero"); correr_argv(t, 2, 5, &d); snprintf(t[1], 256, "callado"); correr_argv(t, 2, 5, &e);
        if (!isdigit((unsigned char)x[0])) bput(o, "No encuentro ninguna placa de sonido con control de volumen. Escribí: diagnostico\n"); else bput(o, "El volumen está en %d%%%s.\n", atoi(x), strstr(y, "si") ? ", pero en silencio" : ""); return 0; }
    if (!strcmp(b, "brillo")) return b_brillo(atoi(tok[1]), o);
    if (!strcmp(b, "reparar")) return equipo(tok, nt, r ? r->espera : 90, o);
    if (!strcmp(b, "amixer") && nt == 4 && r && r->tipo == T_VOL) {     /* la misma escala (-M) y la misma placa que muestran la barra y el panel: si no, «30» quedaba en otro número */
        for (int p = 0; p < 4; p++) { char t[MAXTOK][256], x[2000]; buf_t d = {x, sizeof x, 0, 0}; x[0] = 0; const char *a[] = {"amixer", "-M", "-c", NULL, "sget", NULL}; for (int i = 0; i < 6; i++) if (a[i]) snprintf(t[i], 256, "%s", a[i]);
            snprintf(t[3], 256, "%d", p); snprintf(t[5], 256, "%s", tok[2]); if (correr_argv(t, 6, 5, &d) || !strchr(x, '%')) continue;
            snprintf(t[4], 256, "sset"); snprintf(t[6], 256, "%s", tok[3]); int k = 7; if (strchr(tok[3], '%')) snprintf(t[k++], 256, "unmute");
            x[0] = 0; d.l = 0; int rc = correr_argv(t, k, 10, &d); char *q = strchr(x, '['); int v = -1; while (q && sscanf(q, "[%d%%]", &v) != 1) q = strchr(q + 1, '[');
            if (rc) bput(o, "%s", x); else if (strstr(x, "[off]")) bput(o, "El sonido quedó en silencio.\n"); else bput(o, "El volumen quedó en %d%%.\n", v);
            return rc; }
    }
    if (r && r->tipo == T_ASP) return aspecto("poner", tok[1], tok[2], o);
    if (r && r->tipo == T_HORA) { char t[MAXTOK][256]; snprintf(t[0], 256, "octo-cloud"); snprintf(t[1], 256, "hora"); snprintf(t[2], 256, "ya"); int rc = correr_argv(t, 3, 30, o);
        if (!rc && !access("/run/octopus/instalado", F_OK)) { snprintf(t[0], 256, "hwclock"); snprintf(t[1], 256, "-w"); snprintf(t[2], 256, "-u"); char x[500]; buf_t d = {x, sizeof x, 0, 0}; correr_argv(t, 3, 10, &d); }   /* que quede al reiniciar. Desde el pendrive no: el reloj de la placa es del Windows de esa PC */
        return rc; }
    if (r && r->tipo == T_ZONA) {
        char p[300]; snprintf(p, sizeof p, "/usr/share/zoneinfo/%s", tok[2]); unlink("/etc/localtime.n");
        if (symlink(p, "/etc/localtime.n") || rename("/etc/localtime.n", "/etc/localtime")) { bput(o, "no pude cambiar la zona: %s\n", strerror(errno)); return 1; }
        tzset(); ruta_datos(p, sizeof p, "zona.txt"); escribir_archivo(p, tok[2]); bput(o, "zona horaria: %s\n", tok[2]); char t[MAXTOK][256], x[500]; buf_t d = {x, sizeof x, 0, 0}; snprintf(t[0], 256, "octo-aspecto"); snprintf(t[1], 256, "zona"); correr_argv(t, 2, 60, &d); return 0; }
    return correr_argv(tok, nt, r ? r->espera : 10, o);
}

/* ---------- puntos de retorno ---------- */
static void dir_cambios(char *p, size_t n) {
    const char *e = getenv("OCTO_LINUX_DIR");
    if (e && e[0]) snprintf(p, n, "%s", e); else ruta_datos(p, n, "cambios");
}
static void norm_mod(const char *in, char *out, size_t n) { snprintf(out, n, "%s", in); for (char *c = out; *c; c++) if (*c == '-') *c = '_'; }
static int modulo_cargado(const char *m) { char n[80], p[160]; norm_mod(m, n, sizeof n); snprintf(p, sizeof p, "/sys/module/%s", n); struct stat st; return !stat(p, &st); }
static int apk_en_world(const char *paq) {
    char *b = leer_archivo("/etc/apk/world", 200000); if (!b) return 0;
    int hay = 0; char *sv; for (char *l = strtok_r(b, "\n", &sv); l && !hay; l = strtok_r(NULL, "\n", &sv)) { l[strcspn(l, "<>=~ ")] = 0; if (!strcmp(l, paq)) hay = 1; }
    free(b); return hay;
}
static int apk_instalado(const char *paq) {
    char tok[MAXTOK][256]; int nt = 4; snprintf(tok[0], 256, "apk"); snprintf(tok[1], 256, "info"); snprintf(tok[2], 256, "-e"); snprintf(tok[3], 256, "%s", paq);
    char b[4096]; buf_t o = {b, sizeof b, 0, 0}; b[0] = 0; return correr_argv(tok, nt, 20, &o) == 0;
}
static int servicio_corre(const char *s) {
    char tok[MAXTOK][256]; snprintf(tok[0], 256, "rc-service"); snprintf(tok[1], 256, "%s", s); snprintf(tok[2], 256, "status");
    char b[4096]; buf_t o = {b, sizeof b, 0, 0}; b[0] = 0; correr_argv(tok, 3, 10, &o); return strstr(b, "started") != NULL;
}
static int rf_bloqueado(const char *t) {         /* 1 si algún radio de ese tipo está bloqueado por software */
    DIR *d = opendir("/sys/class/rfkill"); struct dirent *e; int blo = 0;
    while (d && (e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        char p[300], ty[32]; snprintf(p, sizeof p, "/sys/class/rfkill/%s/type", e->d_name); leer_linea(p, ty, sizeof ty);
        int vale = !strcmp(t, "all") || (num_ok(t) && !strcmp(e->d_name + 6, t)) || ((!strcmp(t, "wifi") || !strcmp(t, "wlan")) && !strcmp(ty, "wlan")) || (!strcmp(t, "bluetooth") && !strcmp(ty, "bluetooth"));
        snprintf(p, sizeof p, "/sys/class/rfkill/%s/soft", e->d_name);
        if (vale && leer_num(p) == 1) blo = 1;
    }
    if (d) closedir(d);
    return blo;
}
static int link_arriba(const char *ifn) { char p[160]; snprintf(p, sizeof p, "/sys/class/net/%s/flags", ifn); char l[32]; leer_linea(p, l, sizeof l); return l[0] && (strtol(l, NULL, 16) & IFF_UP); }
static int iw_conectado(const char *ifn) {
    char tok[MAXTOK][256]; snprintf(tok[0], 256, "iwctl"); snprintf(tok[1], 256, "station"); snprintf(tok[2], 256, "%s", ifn); snprintf(tok[3], 256, "show");
    char b[8192]; buf_t o = {b, sizeof b, 0, 0}; b[0] = 0; correr_argv(tok, 4, 10, &o); return strstr(b, "connected") && !strstr(b, "disconnected");
}

/* qué comando vuelve atrás (según cómo estaba antes) y la comprobación posterior */
static void plan_deshacer(char tok[MAXTOK][256], int nt, const regla_t *r, char *des, size_t n) {
    des[0] = 0;
    switch (r->tipo) {
    case T_APK_ADD: { size_t l = snprintf(des, n, "apk del"); int c = 0; for (int i = 2; i < nt; i++) if (!apk_en_world(tok[i])) { l += snprintf(des + l, n - l, " %s", tok[i]); c++; } if (!c) des[0] = 0; break; }
    case T_APK_DEL: { size_t l = snprintf(des, n, "apk add"); int c = 0; for (int i = 2; i < nt; i++) if (apk_en_world(tok[i])) { l += snprintf(des + l, n - l, " %s", tok[i]); c++; } if (!c) des[0] = 0; break; }
    case T_MOD_ADD: if (!modulo_cargado(tok[1])) snprintf(des, n, "modprobe -r %s", tok[1]); break;
    case T_MOD_DEL: if (modulo_cargado(tok[2])) snprintf(des, n, "modprobe %s", tok[2]); break;
    case T_SRV: if (strcmp(tok[2], "restart")) { int c = servicio_corre(tok[1]); if (!strcmp(tok[2], "start") && !c) snprintf(des, n, "rc-service %s stop", tok[1]); if (!strcmp(tok[2], "stop") && c) snprintf(des, n, "rc-service %s start", tok[1]); } break;
    case T_RF: { int b = rf_bloqueado(tok[2]); if (!strcmp(tok[1], "unblock") && b) snprintf(des, n, "rfkill block %s", tok[2]); if (!strcmp(tok[1], "block") && !b) snprintf(des, n, "rfkill unblock %s", tok[2]); break; }
    case T_LINK: { int up = link_arriba(tok[3]); if (!strcmp(tok[4], "up") && !up) snprintf(des, n, "ip link set %s down", tok[3]); if (!strcmp(tok[4], "down") && up) snprintf(des, n, "ip link set %s up", tok[3]); break; }
    case T_BRILLO: { int p = brillo_pct(); if (p >= 5) snprintf(des, n, "brillo %d", p); break; }
    case T_ASP: { char v[200]; aspecto_ver(tok[1], v, sizeof v); if (v[0] && strcmp(v, tok[2])) snprintf(des, n, "escritorio %s %s", tok[1], v); break; }
    case T_ZONA: { char z[100]; zona_actual(z, sizeof z); if (strcmp(z, tok[2])) snprintf(des, n, "hora zona %s", z); break; }
    case T_IMP: { char x[80], c[160], y[80]; snprintf(c, sizeof c, "impresora nombre %.120s", tok[2]); if (!equipo_txt(c, x, sizeof x) && nombre_ok(x)) { snprintf(c, sizeof c, "impresora existe %s", x); if (equipo_txt(c, y, sizeof y)) snprintf(des, n, "impresora quitar %s", x); } break; }
    case T_SRVO: { char x[80], c[80]; snprintf(c, sizeof c, "servicio %s estado", tok[1]); int esta = !equipo_txt(c, x, sizeof x), pr = !strcmp(tok[2], "prender");
        if (pr != esta) { if (pr || strcmp(tok[1], "bluetooth")) snprintf(des, n, "servicio %s %s", tok[1], pr ? "apagar" : "prender"); else snprintf(des, n, "bluetooth prender"); } break; }
    case T_BT: { char x[80]; if (equipo_txt("servicio bluetooth estado", x, sizeof x)) snprintf(des, n, "servicio bluetooth apagar"); break; }
    case T_BTC: { char x[80], c[80]; snprintf(c, sizeof c, "bluetooth conectado %s", tok[2]); if (!strcmp(tok[1], "conectar") && equipo_txt(c, x, sizeof x)) snprintf(des, n, "bluetooth olvidar %s", tok[2]); break; }
    case T_IW_CON: if (!iw_conectado(tok[2])) snprintf(des, n, "iwctl station %s disconnect", tok[2]); break;
    default: break;
    }
}
static int verificar(char tok[MAXTOK][256], int nt, const regla_t *r, int rc, char *como, size_t n) {
    switch (r->tipo) {
    case T_APK_ADD: for (int i = 2; i < nt; i++) if (!apk_instalado(tok[i])) { snprintf(como, n, "apk info -e %s: no aparece instalado", tok[i]); return 0; } snprintf(como, n, "apk info -e: instalado"); return 1;
    case T_APK_DEL: for (int i = 2; i < nt; i++) if (apk_instalado(tok[i])) { snprintf(como, n, "apk info -e %s: sigue instalado", tok[i]); return 0; } snprintf(como, n, "apk info -e: ya no está"); return 1;
    case T_MOD_ADD: { int ok = modulo_cargado(tok[1]); snprintf(como, n, "/sys/module/%s %s", tok[1], ok ? "existe: el driver está cargado" : "no existe: no se cargó"); return ok; }
    case T_MOD_DEL: { int ok = !modulo_cargado(tok[2]); snprintf(como, n, "/sys/module/%s %s", tok[2], ok ? "ya no existe" : "sigue: no se descargó"); return ok; }
    case T_SRV: { int c = servicio_corre(tok[1]); int ok = !strcmp(tok[2], "stop") ? !c : c; snprintf(como, n, "rc-service %s status: %s", tok[1], c ? "corriendo" : "detenido"); return ok; }
    case T_RF: { int b = rf_bloqueado(tok[2]); int ok = !strcmp(tok[1], "block") ? b : !b; snprintf(como, n, "rfkill: %s %s", tok[2], b ? "bloqueado" : "desbloqueado"); return ok; }
    case T_LINK: { int up = link_arriba(tok[3]); int ok = !strcmp(tok[4], "up") ? up : !up; snprintf(como, n, "%s está %s", tok[3], up ? "prendida" : "apagada"); return ok; }
    case T_BRILLO: { int p = brillo_pct(); int ok = p >= 0 && abs(p - atoi(tok[1])) <= 2; snprintf(como, n, "brillo leído: %d%%", p); return ok; }
    case T_ASP: { char v[200]; aspecto_ver(tok[1], v, sizeof v); int ok = !rc && !strcmp(v, tok[2]); snprintf(como, n, "escritorio %s: quedó en %s", tok[1], v); return ok; }
    case T_HORA: case T_ZONA: { time_t t = time(0); struct tm tm; localtime_r(&t, &tm); strftime(como, n, "el reloj marca %d/%m/%Y %H:%M", &tm); return rc == 0; }
    case T_IMP: { char x[400]; int ok = !equipo_txt("impresora lista", x, sizeof x) && !rc; snprintf(como, n, "impresora lista: %.200s", x); return ok; }
    case T_IMPQ: { char x[80], c[160]; snprintf(c, sizeof c, "impresora existe %.100s", tok[2]); int ok = equipo_txt(c, x, sizeof x) != 0; snprintf(como, n, "%s %s", tok[2], ok ? "ya no está instalada" : "sigue instalada"); return ok; }
    case T_SRVO: { char x[80], c[80]; snprintf(c, sizeof c, "servicio %s estado", tok[1]); int esta = !equipo_txt(c, x, sizeof x); snprintf(como, n, "%s", x); return esta == !strcmp(tok[2], "prender"); }
    case T_BT: { char x[300]; int ok = !rc && !equipo_txt("bluetooth estado", x, sizeof x) && strstr(x, "Powered: yes"); snprintf(como, n, "%s", ok ? "la placa Bluetooth está prendida" : "Bluetooth sigue apagado"); return ok; }
    case T_BTC: { char x[80], c[80]; snprintf(c, sizeof c, "bluetooth conectado %s", tok[2]); int em = !equipo_txt(c, x, sizeof x); snprintf(como, n, "%s %s", tok[2], em ? "está emparejado" : "no está emparejado"); return em == !strcmp(tok[1], "conectar"); }
    case T_IW_CON: { int ok = iw_conectado(tok[2]); snprintf(como, n, "iwctl station %s show: %s", tok[2], ok ? "conectado" : "no conectado"); return ok; }
    case T_IW_DES: { int ok = !iw_conectado(tok[2]); snprintf(como, n, "iwctl station %s show: %s", tok[2], ok ? "desconectado" : "sigue conectado"); return ok; }
    case T_VOL: if (!strcmp(tok[0], "amixer") && nt == 4 && !rc && strchr(tok[3], '%') && !strpbrk(tok[3], "+-")) {      /* no alcanza con que el comando termine bien: se lee cómo quedó (aporte 28) */
            char t[MAXTOK][256], x[2000]; buf_t d = {x, sizeof x, 0, 0}; int v = -1, q = atoi(tok[3]); for (int p = 0; p < 4 && v < 0; p++) { const char *a[] = {"amixer", "-M", "-c", "0", "sget", tok[2]}; for (int i = 0; i < 6; i++) snprintf(t[i], 256, "%s", a[i]);
                t[3][0] = (char)('0' + p); x[0] = 0; d.l = 0; if (correr_argv(t, 6, 5, &d)) continue; for (char *c = strchr(x, '['); c && v < 0; c = strchr(c + 1, '[')) if (sscanf(c, "[%d%%]", &v) != 1) v = -1; }
            snprintf(como, n, "leí el volumen y está en %d %%", v); return v >= 0 && abs(v - q) <= 5; }      /* cada placa tiene sus escalones */
        /* fallthrough */
    default: if (rc == 99 && !strcmp(tok[0], "alsactl")) rc = 0;       /* 99 = preparó la placa con la configuración general: no es una falla */
        snprintf(como, n, rc ? "terminó con error %d" : "terminó bien", rc); return rc == 0;
    }
}

static int copiar(const char *de, const char *a) { char *b = leer_archivo(de, 1 << 20); if (!b) return escribir_archivo(a, "(no existía)\n"); int r = escribir_archivo(a, b); free(b); return r; }
static int sha_archivo(const char *p, char out[65]) { char *b = leer_archivo(p, 1 << 20); if (!b) return -1; sha256_hex(b, strlen(b), out); free(b); return 0; }

/* guarda el punto de retorno y lo relee; si algo falla no se hace el cambio */
static int snapshot(const char *cmd, const char *des, char *id, size_t nid, char *dir, size_t nd, char *err, size_t ne) {
    char base[200]; dir_cambios(base, sizeof base); mkdir("/run/octopus", 0755); mkdir(base, 0700);
    struct statvfs sv; if (statvfs(base, &sv) || (unsigned long long)sv.f_bavail * sv.f_frsize < 2ULL << 20) { snprintf(err, ne, "no hay espacio para el punto de retorno en %s", base); return -1; }
    char ts[32]; ahora(ts, sizeof ts, "%Y%m%d-%H%M%S"); unsigned r = 0; int fd = open("/dev/urandom", O_RDONLY); if (fd >= 0) { if (read(fd, &r, sizeof r) < 0) r = 0; close(fd); }
    snprintf(id, nid, "%s-%04x", ts, r & 0xffff); snprintf(dir, nd, "%s/%s", base, id);
    if (mkdir(dir, 0700)) { snprintf(err, ne, "no pude crear %s: %s", dir, strerror(errno)); return -1; }
    const char *arch[][2] = {{"/etc/apk/world", "world.txt"}, {"/proc/modules", "modulos.txt"}, {"/etc/apk/repositories", "repositorios.txt"}};
    char man[4000]; size_t l = 0; char fecha[32]; ahora(fecha, sizeof fecha, "%Y-%m-%d %H:%M:%S");
    l += snprintf(man + l, sizeof man - l, "id=%s\nfecha=%s\ncomando=%s\ndeshacer=%s\nestado=preparado\n", id, fecha, cmd, des[0] ? des : "no");
    for (size_t i = 0; i < sizeof arch / sizeof *arch; i++) {
        char p[400], h[65]; snprintf(p, sizeof p, "%s/%s", dir, arch[i][1]);
        if (copiar(arch[i][0], p) || sha_archivo(p, h)) { snprintf(err, ne, "no pude guardar %s en el punto de retorno", arch[i][1]); return -1; }
        l += snprintf(man + l, sizeof man - l, "sha256_%s=%s\n", arch[i][1], h);
    }
    char p[400]; snprintf(p, sizeof p, "%s/manifest.txt", dir);
    if (escribir_archivo(p, man)) { snprintf(err, ne, "no pude escribir el manifiesto"); return -1; }
    char *rel = leer_archivo(p, 8000); int igual = rel && !strcmp(rel, man); free(rel);       /* releer y validar */
    for (size_t i = 0; igual && i < sizeof arch / sizeof *arch; i++) {
        char q[400], h[65], k[80]; snprintf(q, sizeof q, "%s/%s", dir, arch[i][1]); snprintf(k, sizeof k, "sha256_%s=", arch[i][1]);
        const char *s = strstr(man, k); if (sha_archivo(q, h) || !s || strncmp(s + strlen(k), h, 64)) igual = 0;
    }
    if (!igual) { snprintf(err, ne, "el punto de retorno no se pudo releer bien"); return -1; }
    return 0;
}
static void manifest_estado(const char *dir, const char *estado, const char *extra) {
    char p[400]; snprintf(p, sizeof p, "%s/manifest.txt", dir);
    char *b = leer_archivo(p, 8000); if (!b) return;
    char *e = strstr(b, "estado="); char nuevo[9000];
    if (e) { size_t k = strcspn(e, "\n"); snprintf(nuevo, sizeof nuevo, "%.*sestado=%s%s%s", (int)(e - b), b, estado, e + k, extra ? extra : ""); }
    else snprintf(nuevo, sizeof nuevo, "%sestado=%s\n%s", b, estado, extra ? extra : "");
    escribir_archivo(p, nuevo); free(b);
}
static int cerrojo(void) {
    mkdir("/run/octopus", 0755); int fd = open("/run/octopus/linux.lock", O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (fd < 0 || flock(fd, LOCK_EX | LOCK_NB)) { if (fd >= 0) close(fd); return -1; }
    return fd;
}

/* ---------- aplicar un cambio aprobado ---------- */
static int aplicar(const char *cmd, buf_t *o, int es_deshacer, const char *dir_previo) {
    char tok[MAXTOK][256]; int nt; const regla_t *r; char motivo[300];
    int rg = clasificar(cmd, tok, &nt, &r, motivo, sizeof motivo);
    if (rg == PROHIBIDO) { bput(o, "No lo hago: %s.\n", motivo); registrar("linux", "rechazado", cmd); return 3; }
    if (rg == LIBRE) { int rc = correr(tok, nt, r, o); registrar("linux", "ver", cmd); return rc ? 1 : 0; }
    if (geteuid() != 0) { bput(o, "Solo el broker de OCTOPUS (root) puede aplicar cambios.\n"); return 2; }
    if (r->tipo == T_APK_ADD || r->tipo == T_APK_DEL || r->tipo == T_APK_OTRO || r->tipo == T_IMP || r->tipo == T_BT || r->tipo == T_SRVO)      /* recién arrancado se están reponiendo los paquetes: apk es de a uno */
        for (int i = 0; i < 300 && !access("/run/octopus/reponiendo", F_OK); i++) sleep(1);
    int lk = cerrojo(); if (lk < 0) { bput(o, "Hay otro cambio en curso: esperá a que termine.\n"); return 1; }
    char des[300], id[64] = "", dir[400] = "", err[300];
    if (!es_deshacer && r->tipo == T_APK_ADD) {        /* antes de bajar nada: ¿cuánto es? (todo va a la RAM) */
        struct statvfs sv; unsigned long long libre = statvfs("/", &sv) ? 0 : (unsigned long long)sv.f_bavail * sv.f_frsize >> 20;
        char tu[MAXTOK][256]; snprintf(tu[0], 256, "apk"); snprintf(tu[1], 256, "update");   /* --simulate no baja el índice: sin esto, recién arrancado no encuentra nada */
        static char ub[MAXOUT]; buf_t uo = {ub, sizeof ub, 0, 0}; ub[0] = 0; correr_argv(tu, 2, 90, &uo);
        char t2[MAXTOK][256]; int n2 = 0; snprintf(t2[n2++], 256, "apk"); snprintf(t2[n2++], 256, "add"); snprintf(t2[n2++], 256, "--simulate");
        for (int k = 2; k < nt && n2 < MAXTOK; k++) snprintf(t2[n2++], 256, "%s", tok[k]);
        static char sb[MAXOUT]; buf_t so = {sb, sizeof sb, 0, 0}; sb[0] = 0; int rs = correr_argv(t2, n2, 90, &so);
        if (rs) { if (strstr(ub, "ERROR") || strstr(ub, "unavailable") || strstr(ub, "No such file") || !strstr(ub, "available")) bput(o, "No lo instalé: no pude bajar la lista de programas. Fijate que haya internet y pedímelo de nuevo.\n"); else bput(o, "No lo instalé: no encontré ese programa (%s). Fijate cómo se escribe, o decime para qué lo querés.\n", cmd + 8); registrar("linux", "apk", sb); registrar("linux", "rechazado", cmd); close(lk); return 1; }
        int paq = 0; for (char *x = sb; (x = strstr(x, "Installing")); x++) paq++;
        static char hb[MAXOUT]; buf_t ho = {hb, sizeof hb, 0, 0}; hb[0] = 0; correr_argv(t2, 3, 30, &ho);          /* "apk add --simulate" solo: lo que ocupa hoy */
        double tot = 0, hoy = 0; char *k1 = strstr(sb, "OK: "), *k2 = strstr(hb, "OK: "); if (k1) tot = atof(k1 + 4); if (k2) hoy = atof(k2 + 4);
        int mb = tot > hoy && hoy > 0 ? (int)(tot - hoy + .5) : 0, disco = !access("/run/octopus/instalado", F_OK), cache = !access("/etc/apk/cache/.", W_OK);
        unsigned long long dl = cache && !disco && !statvfs("/data", &sv) ? (unsigned long long)sv.f_bavail * sv.f_frsize >> 20 : 1 << 20;
        if ((unsigned long long)mb + (disco ? 500 : 250) > libre) {
            bput(o, "No lo instalo: son %d paquetes, ocupan %d MB y quedan %llu MB libres en %s.%s\n", paq, mb, libre, disco ? "el disco" : "la RAM", disco ? "" : " Con OCTOPUS instalado en el disco entra bien.");
            registrar("linux", "rechazado", cmd); close(lk); return 1; }
        if (dl < (unsigned long long)mb / 2 + 20) { bput(o, "No lo instalo: para que quede después de reiniciar hacen falta unos %d MB en OCTODATA y quedan %llu.\n", mb / 2 + 20, dl); registrar("linux", "rechazado", cmd); close(lk); return 1; }
        bput(o, "Voy a instalar %d paquete(s), %d MB (quedan %llu MB libres en %s).\n", paq, mb, libre, disco ? "el disco" : "la RAM");
    }
    if (!es_deshacer && (r->tipo == T_IMP || r->tipo == T_BT)) {
        struct statvfs sv; unsigned long long libre = statvfs("/", &sv) ? 0 : (unsigned long long)sv.f_bavail * sv.f_frsize >> 20;
        if (libre < 300) { bput(o, "No lo hago: quedan %llu MB libres y hacen falta unos 300.\n", libre); registrar("linux", "rechazado", cmd); close(lk); return 1; }
    }
    if (!es_deshacer) {
        plan_deshacer(tok, nt, r, des, sizeof des);
        if (snapshot(cmd, des, id, sizeof id, dir, sizeof dir, err, sizeof err)) {
            bput(o, "No hice el cambio: %s.\n", err); registrar("linux", "snapshot.fallo", err); close(lk); return 1;
        }
        char d[400]; snprintf(d, sizeof d, "%s %s", id, cmd); registrar("linux", "snapshot.ok", d);
    } else des[0] = 0;
    registrar("linux", es_deshacer ? "rollback.inicio" : "accion.inicio", cmd);
    size_t antes = o->l;
    int rc = correr(tok, nt, r, o);
    ocultar(o->b + antes);
    char como[300]; int ok = verificar(tok, nt, r, rc, como, sizeof como);
    bput(o, "%sComprobación: %s → %s.\n", o->l > antes && o->b[o->l - 1] != '\n' ? "\n" : "", como, ok ? "OK" : "NO se cumplió");
    char det[500]; snprintf(det, sizeof det, "%s %s | %s", id[0] ? id : "-", cmd, como);
    registrar("linux", ok ? (es_deshacer ? "rollback.ok" : "verificacion.ok") : (es_deshacer ? "rollback.fallo" : "verificacion.fallo"), det);
    if (ok && (r->tipo == T_APK_ADD || r->tipo == T_APK_DEL)) {      /* que quede: lista + paquetes en OCTODATA, se reponen al arrancar */
        char x[200]; equipo_txt("paquetes guardar", x, sizeof x);
        if (r->tipo == T_APK_ADD) bput(o, "%s\n", !access("/run/octopus/instalado", F_OK) ? "Queda instalado en el disco." : persistente() ? "Queda guardado en el pendrive: al reiniciar se repone solo, sin internet." : "Ojo: sin OCTODATA (pendrive de datos) esto se pierde al apagar.");
    }
    if (es_deshacer) { if (dir_previo) manifest_estado(dir_previo, ok ? "deshecho" : "deshacer_fallo", NULL); close(lk); return ok ? 0 : 1; }
    if (ok) {
        manifest_estado(dir, "aplicado", NULL);
        bput(o, "Punto de retorno: %s%s\n", id, des[0] ? " (se puede deshacer)" : " (este cambio no tiene vuelta atrás automática)");
        close(lk); return 0;
    }
    if (des[0]) {                                 /* falló: vuelvo a como estaba */
        bput(o, "Vuelvo a como estaba: %s\n", des);
        registrar("linux", "rollback.inicio", des);
        char t2[MAXTOK][256]; int n2; const regla_t *r2; char m2[300]; size_t a2 = o->l;
        int rg2 = clasificar(des, t2, &n2, &r2, m2, sizeof m2), rc2 = rg2 == PROHIBIDO ? 1 : correr(t2, n2, r2, o); ocultar(o->b + a2);
        char c2[300]; int ok2 = rg2 != PROHIBIDO && verificar(t2, n2, r2, rc2, c2, sizeof c2);
        bput(o, "Vuelta atrás: %s.\n", ok2 ? "OK, quedó como antes" : "NO se pudo: revisalo vos o pedime ayuda");
        registrar("linux", ok2 ? "rollback.ok" : "rollback.fallo", des);
        manifest_estado(dir, ok2 ? "fallo_deshecho" : "fallo_sin_volver", NULL);
    } else { manifest_estado(dir, "fallo", NULL); bput(o, "No había nada que deshacer (el estado anterior ya era ese o el cambio no tiene vuelta atrás).\n"); }
    close(lk); return 1;
}

struct cambio { char id[64], fecha[32], cmd[320], des[320], estado[32]; };
static int leer_cambio(const char *dir, struct cambio *c) {
    char p[400]; snprintf(p, sizeof p, "%s/manifest.txt", dir); char *b = leer_archivo(p, 8000); if (!b) return -1;
    memset(c, 0, sizeof *c); char *sv;
    for (char *l = strtok_r(b, "\n", &sv); l; l = strtok_r(NULL, "\n", &sv)) {
        if (!strncmp(l, "id=", 3)) snprintf(c->id, sizeof c->id, "%s", l + 3);
        else if (!strncmp(l, "fecha=", 6)) snprintf(c->fecha, sizeof c->fecha, "%s", l + 6);
        else if (!strncmp(l, "comando=", 8)) snprintf(c->cmd, sizeof c->cmd, "%s", l + 8);
        else if (!strncmp(l, "deshacer=", 9)) snprintf(c->des, sizeof c->des, "%s", l + 9);
        else if (!strncmp(l, "estado=", 7)) snprintf(c->estado, sizeof c->estado, "%s", l + 7);
    }
    free(b); return c->id[0] ? 0 : -1;
}
static int id_valido(const char *s) { size_t l = strlen(s); if (l < 10 || l > 40) return 0; for (; *s; s++) if (!isalnum((unsigned char)*s) && *s != '-') return 0; return 1; }
static int listar_cambios(char ids[][64], int max) {
    char base[200]; dir_cambios(base, sizeof base);
    struct dirent **l; int n = scandir(base, &l, NULL, alphasort), c = 0;
    for (int i = n - 1; i >= 0; i--) { if (c < max && id_valido(l[i]->d_name)) snprintf(ids[c++], 64, "%s", l[i]->d_name); free(l[i]); }
    if (n > 0) free(l);
    return c;
}
static int cmd_cambios(buf_t *o) {
    char ids[15][64]; int n = listar_cambios(ids, 15); char base[200]; dir_cambios(base, sizeof base);
    if (!n) { bput(o, "Todavía no hice ningún cambio en el sistema.\n"); return 0; }
    bput(o, "Cambios en el sistema (el más nuevo primero):\n");
    for (int i = 0; i < n; i++) {
        char d[400]; struct cambio c; snprintf(d, sizeof d, "%s/%s", base, ids[i]);
        if (leer_cambio(d, &c)) continue;
        bput(o, "  %s  %s  [%s]%s\n", c.id, c.cmd, c.estado, strcmp(c.des, "no") && !strcmp(c.estado, "aplicado") ? "  → se puede deshacer" : "");
    }
    bput(o, "Para volver atrás: deshacer (el último) o deshacer ID.\n");
    return 0;
}
static int cmd_deshacer(const char *quiero, buf_t *o, int solo_ver) {
    char ids[200][64]; int n = listar_cambios(ids, 200); char base[200]; dir_cambios(base, sizeof base);
    for (int i = 0; i < n; i++) {
        char d[400]; struct cambio c; snprintf(d, sizeof d, "%s/%s", base, ids[i]);
        if (leer_cambio(d, &c)) continue;
        int es = quiero && quiero[0] && strcmp(quiero, "ultimo") ? !strcmp(c.id, quiero) : !strcmp(c.estado, "aplicado") && strcmp(c.des, "no");
        if (!es) continue;
        if (strcmp(c.estado, "aplicado")) { bput(o, "El cambio %s está en estado '%s': no hay nada que deshacer.\n", c.id, c.estado); return 1; }
        if (!strcmp(c.des, "no")) { bput(o, "El cambio %s (%s) no tiene vuelta atrás automática.\n", c.id, c.cmd); return 1; }
        if (solo_ver) { bput(o, "%s\t%s\t%s\n", c.id, c.cmd, c.des); return 0; }
        bput(o, "Deshago %s (%s) con: %s\n", c.id, c.cmd, c.des);
        return aplicar(c.des, o, 1, d);
    }
    bput(o, quiero && quiero[0] && strcmp(quiero, "ultimo") ? "No encontré el cambio %s.\n" : "No hay ningún cambio aplicado que se pueda deshacer.\n", quiero ? quiero : "");
    return 1;
}

/* ---------- diagnóstico (solo lectura, sin programas externos) ---------- */
static const char *clase_pci(unsigned c) {
    switch (c >> 16) { case 0x01: return "almacenamiento"; case 0x02: return "red"; case 0x03: return "video"; case 0x04: return (c >> 8) == 0x0403 ? "sonido" : "multimedia"; case 0x0d: return "inalámbrico"; }
    if ((c >> 8) == 0x0c03) return "USB";
    return NULL;
}
static void candidatos(const char *alias, char *out, size_t n) {
    out[0] = 0; struct utsname_s { char r[128]; } u; FILE *f = fopen("/proc/sys/kernel/osrelease", "r"); if (!f) return;
    if (!fgets(u.r, sizeof u.r, f)) { fclose(f); return; } fclose(f); u.r[strcspn(u.r, "\n")] = 0;
    char p[300]; snprintf(p, sizeof p, "/lib/modules/%s/modules.alias", u.r);
    FILE *a = fopen(p, "r"); char l[600]; size_t k = 0;
    while (a && fgets(l, sizeof l, a)) {
        char pat[500], mod[80]; if (sscanf(l, "alias %499s %79s", pat, mod) != 2) continue;
        if (!fnmatch(pat, alias, 0) && !strstr(out, mod)) k += snprintf(out + k, n > k ? n - k : 0, "%s%s", k ? ", " : "", mod);
        if (k >= n) break;
    }
    if (a) fclose(a);
}
static void diag_pci(buf_t *o, int *prob) {
    DIR *d = opendir("/sys/bus/pci/devices"); struct dirent *e; int c = 0;
    while (d && (e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        char p[300], v[32], dv[32], cl[32], al[300], drv[300] = "";
        snprintf(p, sizeof p, "/sys/bus/pci/devices/%s/class", e->d_name); leer_linea(p, cl, sizeof cl);
        const char *nom = clase_pci((unsigned)strtoul(cl, NULL, 16)); if (!nom) continue;
        snprintf(p, sizeof p, "/sys/bus/pci/devices/%s/vendor", e->d_name); leer_linea(p, v, sizeof v);
        snprintf(p, sizeof p, "/sys/bus/pci/devices/%s/device", e->d_name); leer_linea(p, dv, sizeof dv);
        snprintf(p, sizeof p, "/sys/bus/pci/devices/%s/modalias", e->d_name); leer_linea(p, al, sizeof al);
        snprintf(p, sizeof p, "/sys/bus/pci/devices/%s/driver", e->d_name); char lk[300]; ssize_t k = readlink(p, lk, sizeof lk - 1);
        if (k > 0) { lk[k] = 0; snprintf(drv, sizeof drv, "%s", strrchr(lk, '/') ? strrchr(lk, '/') + 1 : lk); }
        bput(o, "  %s %s [%s:%s] driver: %s\n", e->d_name, nom, v + 2, dv + 2, drv[0] ? drv : "NINGUNO");
        if (!drv[0]) { char cand[300]; candidatos(al, cand, sizeof cand); bput(o, "      módulos que lo manejan: %s\n", cand[0] ? cand : "ninguno en este kernel"); (*prob)++; }
        c++;
    }
    if (d) closedir(d);
    if (!c) bput(o, "  (no veo placas PCI de red, video, sonido o USB)\n");
}
static void diag_usb(buf_t *o, int *prob) {
    DIR *d = opendir("/sys/bus/usb/devices"); struct dirent *e;
    while (d && (e = readdir(d))) {
        if (!strchr(e->d_name, ':')) continue;
        char p[300], cl[16], al[300], lk[300];
        snprintf(p, sizeof p, "/sys/bus/usb/devices/%s/bInterfaceClass", e->d_name); leer_linea(p, cl, sizeof cl);
        if (!strcmp(cl, "09")) continue;              /* hubs */
        snprintf(p, sizeof p, "/sys/bus/usb/devices/%s/driver", e->d_name); if (readlink(p, lk, sizeof lk - 1) > 0) continue;
        snprintf(p, sizeof p, "/sys/bus/usb/devices/%s/modalias", e->d_name); leer_linea(p, al, sizeof al);
        char cand[300]; candidatos(al, cand, sizeof cand);
        bput(o, "  USB %s (clase %s) sin driver; módulos: %s\n", e->d_name, cl, cand[0] ? cand : "ninguno en este kernel"); (*prob)++;
    }
    if (d) closedir(d);
}
static void diag_red(buf_t *o, int *prob) {
    DIR *d = opendir("/sys/class/net"); struct dirent *e; int hay = 0, wifi = 0, conIP = 0;
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    while (d && (e = readdir(d))) {
        if (e->d_name[0] == '.' || !strcmp(e->d_name, "lo")) continue;
        char p[300], est[32], ip[64] = "sin IP"; struct stat st;
        snprintf(p, sizeof p, "/sys/class/net/%s/operstate", e->d_name); leer_linea(p, est, sizeof est);
        snprintf(p, sizeof p, "/sys/class/net/%s/wireless", e->d_name); int w = !stat(p, &st); wifi |= w;
        struct ifreq ifr; memset(&ifr, 0, sizeof ifr); snprintf(ifr.ifr_name, IFNAMSIZ, "%s", e->d_name);
        if (s >= 0 && !ioctl(s, SIOCGIFADDR, &ifr)) { inet_ntop(AF_INET, &((struct sockaddr_in *)&ifr.ifr_addr)->sin_addr, ip, sizeof ip); conIP = 1; }
        bput(o, "  %s (%s): %s, %s\n", e->d_name, w ? "Wi-Fi" : "cable/otra", est, ip); hay = 1;
    }
    if (d) closedir(d);
    if (s >= 0) close(s);
    if (!hay) { bput(o, "  no hay ninguna placa de red funcionando\n"); (*prob)++; }
    if (!wifi) bput(o, "  (no hay placa Wi-Fi reconocida)\n");
    char *rt = leer_archivo("/proc/net/route", 8000); int def = 0;
    if (rt) { char *sv; for (char *l = strtok_r(rt, "\n", &sv); l; l = strtok_r(NULL, "\n", &sv)) { char ifn[32]; unsigned dst; if (sscanf(l, "%31s %x", ifn, &dst) == 2 && dst == 0) { bput(o, "  salida a internet por: %s\n", ifn); def = 1; } } free(rt); }
    if (!def) { bput(o, "  sin ruta a internet%s\n", conIP ? " (hay IP pero no puerta de salida)" : ""); (*prob)++; }
    char *rs = leer_archivo("/etc/resolv.conf", 4000);
    if (rs) { int dns = 0; char *sv; for (char *l = strtok_r(rs, "\n", &sv); l; l = strtok_r(NULL, "\n", &sv)) if (!strncmp(l, "nameserver", 10)) { bput(o, "  DNS: %s\n", l + 11); dns = 1; } if (!dns && def) { bput(o, "  sin DNS configurado\n"); (*prob)++; } free(rs); }
    d = opendir("/sys/class/rfkill");
    while (d && (e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        char p[300], ty[32]; snprintf(p, sizeof p, "/sys/class/rfkill/%s/type", e->d_name); leer_linea(p, ty, sizeof ty);
        snprintf(p, sizeof p, "/sys/class/rfkill/%s/soft", e->d_name); long so = leer_num(p);
        snprintf(p, sizeof p, "/sys/class/rfkill/%s/hard", e->d_name); long ha = leer_num(p);
        if (so == 1 || ha == 1) { bput(o, "  radio %s BLOQUEADO %s\n", ty, ha == 1 ? "por tecla o interruptor (hardware)" : "por software (rfkill unblock lo arregla)"); (*prob)++; }
    }
    if (d) closedir(d);
}
static void diag_klog(buf_t *o, int *prob) {
    int tam = klogctl(10, NULL, 0); if (tam <= 0) tam = 1 << 20;
    int sof = 0; char *b = malloc((size_t)tam + 1); int n = klogctl(3, b, tam); if (n < 0) { bput(o, "  no puedo leer el kernel\n"); free(b); return; }
    b[n] = 0; char *fw[8]; int nfw = 0; char *er[400]; int ner = 0; char *sv;
    for (char *l = strtok_r(b, "\n", &sv); l; l = strtok_r(NULL, "\n", &sv)) {
        int nv = 6; if (l[0] == '<') { nv = atoi(l + 1) & 7; l = strchr(l, '>') ? strchr(l, '>') + 1 : l; }
        if (strcasestr(l, "firmware") && (strcasestr(l, "fail") || strcasestr(l, "error") || strcasestr(l, "not found") || strcasestr(l, "-2"))) { if (strcasestr(l, "sof")) sof = 1; if (nfw < 8) fw[nfw++] = l; }
        if (nv <= 3) er[ner++ % 400] = l;
    }
    if (nfw) { bput(o, "Firmware que no se pudo cargar:\n"); for (int i = 0; i < nfw; i++) bput(o, "  %.200s\n", fw[i]); *prob += nfw; }
    if (sof) bput(o, "  → SONIDO: a los parlantes de esta notebook (Intel) les falta el firmware SOF. Si más arriba aparece una sola placa de sonido, es la del HDMI. Se arregla con: apk add sof-firmware, y reiniciar.\n");
    bput(o, "Errores del kernel: %d%s\n", ner, ner ? " (últimos):" : "");
    for (int i = ner > 8 ? ner - 8 : 0; i < ner; i++) bput(o, "  %.200s\n", er[i % 400]);
    free(b);
}
static int cmd_diagnostico(buf_t *o) {
    int prob = 0; char v[128], k[128], al[64];
    leer_linea("/etc/octopus/version", v, sizeof v); leer_linea("/proc/sys/kernel/osrelease", k, sizeof k); leer_linea("/etc/alpine-release", al, sizeof al);
    char ts[32]; ahora(ts, sizeof ts, "%Y-%m-%d %H:%M");
    bput(o, "DIAGNÓSTICO DE OCTOPUS (%s)\nVersión: %s · kernel %s%s%s\n", ts, v[0] ? v : "?", k, al[0] ? " · Alpine " : "", al);
    char *ci = leer_archivo("/proc/cpuinfo", 200000); if (ci) { char *m = strstr(ci, "model name"); if (m) { m = strchr(m, ':'); if (m) { m += 2; bput(o, "Procesador: %.*s\n", (int)strcspn(m, "\n"), m); } } free(ci); }
    long tot = 0, disp = 0; FILE *f = fopen("/proc/meminfo", "r"); char l[160];
    while (f && fgets(l, sizeof l, f)) { sscanf(l, "MemTotal: %ld", &tot); sscanf(l, "MemAvailable: %ld", &disp); }
    if (f) fclose(f);
    if (tot) { bput(o, "Memoria: %ld MB, libre %ld MB (%ld%% en uso)\n", tot / 1024, disp / 1024, (tot - disp) * 100 / tot); if (disp < 200 * 1024) { bput(o, "  ¡queda poca RAM!\n"); prob++; } }
    struct statvfs sv;
    if (!statvfs("/data", &sv) && persistente()) bput(o, "OCTODATA (pendrive): %llu MB libres\n", (unsigned long long)sv.f_bavail * sv.f_frsize >> 20);
    else bput(o, "OCTODATA: no hay (lo que se cambie se pierde al apagar)\n");
    if (!statvfs("/", &sv)) bput(o, "Sistema (cambios en RAM): %llu MB libres\n", (unsigned long long)sv.f_bavail * sv.f_frsize >> 20);
    bput(o, "Placas (PCI):\n"); diag_pci(o, &prob); diag_usb(o, &prob);
    bput(o, "Red:\n"); diag_red(o, &prob);
    char *sn = leer_archivo("/proc/asound/cards", 4000);
    bput(o, "Sonido: %s", sn && !strstr(sn, "no soundcards") && sn[0] ? "" : "no hay placas de sonido reconocidas\n"); if (sn && !strstr(sn, "no soundcards")) bput(o, "\n%s", sn); free(sn);
    DIR *d = opendir("/sys/class/power_supply"); struct dirent *e; int bat = 0;
    while (d && (e = readdir(d))) { char p[300], ty[32]; if (e->d_name[0] == '.') continue; snprintf(p, sizeof p, "/sys/class/power_supply/%s/type", e->d_name); leer_linea(p, ty, sizeof ty);
        if (!strcmp(ty, "Battery")) { char st[32]; snprintf(p, sizeof p, "/sys/class/power_supply/%s/status", e->d_name); leer_linea(p, st, sizeof st); snprintf(p, sizeof p, "/sys/class/power_supply/%s/capacity", e->d_name); bput(o, "Batería: %ld%% (%s)\n", leer_num(p), st); bat = 1; } }
    if (d) closedir(d);
    if (!bat) bput(o, "Batería: no disponible\n");
    d = opendir("/sys/class/drm"); int pant = 0;
    while (d && (e = readdir(d))) { if (!strchr(e->d_name, '-')) continue; char p[300], st[32]; snprintf(p, sizeof p, "/sys/class/drm/%s/status", e->d_name); leer_linea(p, st, sizeof st); if (!strcmp(st, "connected")) { bput(o, "Pantalla: %s conectada\n", e->d_name); pant = 1; } }
    if (d) closedir(d);
    if (!pant) bput(o, "Pantalla: sin driver de video propio (se dibuja con el modo básico)\n");
    int br = brillo_pct(); bput(o, "Brillo: %s", br >= 0 ? "" : "sin control\n"); if (br >= 0) bput(o, "%d%%\n", br);
    const char *servs[][2] = {{"udevd", "dispositivos"}, {"dbus-daemon", "mensajes del sistema"}, {"iwd", "Wi-Fi"}, {"seatd", "pantalla y teclado"}, {"labwc", "ventanas"}, {"waybar", "barra"}, {"octo-panel", "pantalla de inicio"}, {"octo-mcp", "puerta MCP"}};
    bput(o, "Servicios:");
    for (size_t i = 0; i < sizeof servs / sizeof *servs; i++) { int c = proceso(servs[i][0]); bput(o, " %s %s;", servs[i][1], c ? "ok" : "NO CORRE"); if (!c && i < 4) prob++; }
    bput(o, "\n");
    diag_klog(o, &prob);
    char reg[2000]; if (!ultimas_lineas("/run/octopus/registro.log", 6, reg, sizeof reg) && reg[0]) bput(o, "Últimas acciones:\n%s", reg);
    bput(o, "Resumen: %s\n", prob ? "hay cosas para revisar (arriba). Podés decirme: «arreglá lo que encuentres»." : "no encontré problemas.");
    registrar("linux", "diagnostico", prob ? "con problemas" : "sin problemas");
    return 0;
}

/* ---------- manifiesto del nodo (contrato octopus.nodo v1, aporte 17) ----------
 * Parámetros abiertos para crecer: otras formas de OCTOPUS (Android L3, Windows L3/L4, embebido L1, UEFI L0, nodos L5)
 * publican el mismo manifiesto; una IA descubre qué hay sin tenerlo codificado. Se guarda el perfil del hardware en
 * OCTODATA/octopus/perfiles para no empezar de cero en el próximo arranque. */
static void jstr(buf_t *o, const char *s) {
    bput(o, "\""); for (; s && *s; s++) { unsigned char c = (unsigned char)*s; if (c == '"' || c == '\\') bput(o, "\\%c", c); else if (c < 0x20) bput(o, "\\u%04x", c); else bput(o, "%c", c); } bput(o, "\"");
}
static void id_nodo(char *id, size_t n) {
    char p[160]; ruta_datos(p, sizeof p, "nodo.id"); leer_linea(p, id, n);
    if (strlen(id) == 16) return;
    unsigned char r[8] = {0}; int fd = open("/dev/urandom", O_RDONLY); if (fd >= 0) { if (read(fd, r, sizeof r) < 0) {} close(fd); }
    for (int i = 0; i < 8; i++) snprintf(id + 2 * i, n - 2 * i, "%02x", r[i]);
    mkdir("/run/octopus", 0755); char t[40]; snprintf(t, sizeof t, "%s\n", id); escribir_archivo(p, t);
}
static int hay_ruta(const char *p) { struct stat st; return !stat(p, &st); }
static int contar_dir(const char *d, const char *tipo_arch, const char *tipo) {   /* entradas cuyo archivo 'tipo_arch' vale 'tipo' */
    DIR *dd = opendir(d); struct dirent *e; int c = 0;
    while (dd && (e = readdir(dd))) { if (e->d_name[0] == '.') continue; if (!tipo_arch) { c++; continue; }
        char p[300], v[64]; snprintf(p, sizeof p, "%s/%s/%s", d, e->d_name, tipo_arch); leer_linea(p, v, sizeof v); if (!strcmp(v, tipo)) c++; }
    if (dd) closedir(dd);
    return c;
}
static void cap(buf_t *o, int *primero, const char *nom, const char *tent, const char *nivel, int disp, const char *motivo) {
    bput(o, "%s\n    {\"nombre\":", *primero ? "" : ","); jstr(o, nom); bput(o, ",\"tentaculo\":"); jstr(o, tent);
    bput(o, ",\"profundidad\":"); jstr(o, nivel); bput(o, ",\"disponible\":%s,\"motivo\":", disp ? "true" : "false"); jstr(o, motivo); bput(o, "}");
    *primero = 0;
}
static int cmd_capacidades(buf_t *o) {
    char id[40], v[128], k[128], al[64], cpu[200] = "", ia[64] = "apagada", clave[8] = "";
    id_nodo(id, sizeof id); leer_linea("/etc/octopus/version", v, sizeof v); leer_linea("/proc/sys/kernel/osrelease", k, sizeof k); leer_linea("/etc/alpine-release", al, sizeof al);
    char *ci = leer_archivo("/proc/cpuinfo", 200000); if (ci) { char *m = strstr(ci, "model name"); if (m && (m = strchr(m, ':'))) snprintf(cpu, sizeof cpu, "%.*s", (int)strcspn(m + 2, "\n"), m + 2); free(ci); }
    long tot = 0; FILE *f = fopen("/proc/meminfo", "r"); char l[160]; while (f && fgets(l, sizeof l, f)) sscanf(l, "MemTotal: %ld", &tot); if (f) fclose(f);
    char *il = leer_archivo("/run/octopus/ia-local.txt", 4000); if (il) { char *e = strstr(il, "estado="); if (e) snprintf(ia, sizeof ia, "%.*s", (int)strcspn(e + 7, "\n"), e + 7); free(il); }
    char *cf = leer_archivo("/run/octopus/config.txt", 20000); int ext = 0; if (cf) { char *c = strstr(cf, "ia_clave="); ext = c && c[9] && c[9] != '\n' && !strstr(cf, "ia_activa=no"); free(cf); } (void)clave;
    int pci_sin = 0; { DIR *d = opendir("/sys/bus/pci/devices"); struct dirent *e; while (d && (e = readdir(d))) { if (e->d_name[0] == '.') continue; char p[300], cl[32], lk[300];
        snprintf(p, sizeof p, "/sys/bus/pci/devices/%s/class", e->d_name); leer_linea(p, cl, sizeof cl); if (!clase_pci((unsigned)strtoul(cl, NULL, 16))) continue;
        snprintf(p, sizeof p, "/sys/bus/pci/devices/%s/driver", e->d_name); if (readlink(p, lk, sizeof lk) <= 0) pci_sin++; } if (d) closedir(d); }
    int wifi = 0; { DIR *d = opendir("/sys/class/net"); struct dirent *e; while (d && (e = readdir(d))) { char p[300]; snprintf(p, sizeof p, "/sys/class/net/%s/wireless", e->d_name); if (e->d_name[0] != '.' && hay_ruta(p)) wifi++; } if (d) closedir(d); }
    int bat = contar_dir("/sys/class/power_supply", "type", "Battery"), radios = contar_dir("/sys/class/rfkill", NULL, NULL), br = brillo_pct() >= 0;
    char *snd = leer_archivo("/proc/asound/cards", 4000); int sonido = snd && snd[0] && !strstr(snd, "no soundcards"); free(snd);
    int dat = persistente(), apk = !access("/sbin/apk", X_OK) || !access("/usr/bin/apk", X_OK), py = !access("/octopus/bin/octo-py", X_OK), mcp = proceso("octo-mcp"), ssh = proceso("dropbearmulti");
    char ts[32]; ahora(ts, sizeof ts, "%Y-%m-%dT%H:%M:%S");
    bput(o, "{\n  \"contrato\": \"octopus.nodo/1\",\n  \"generado\": "); jstr(o, ts);
    bput(o, ",\n  \"nodo\": {\"id\": "); jstr(o, id); bput(o, ", \"nombre\": \"octopus\", \"forma\": \"OCTOPUS OS\", \"nivel_acceso\": \"L2\", "
            "\"nivel_descripcion\": \"sistema propio arrancado desde el pendrive; administra lo que el kernel y sus drivers soportan, sujeto al broker\"},");
    bput(o, "\n  \"plataforma\": {\"arquitectura\": \"%s\", \"runtime\": \"alpine-linux\", \"alpine\": ", sizeof(void *) == 8 ? "x86_64" : "i686"); jstr(o, al);
    bput(o, ", \"kernel\": "); jstr(o, k); bput(o, ", \"version_octopus\": "); jstr(o, v); bput(o, ", \"cpu\": "); jstr(o, cpu);
    bput(o, ", \"ram_mb\": %ld, \"medio\": \"pendrive (raíz de solo lectura + cambios en RAM)\", \"persistencia\": %s},", tot / 1024, dat ? "\"OCTODATA\"" : "null");
    bput(o, "\n  \"cerebro\": {\"local\": "); jstr(o, ia); bput(o, ", \"externo\": %s, \"modo\": \"%s\", \"autoridad\": \"broker (el cerebro nunca da permisos)\"},",
            ext ? "\"configurado\"" : "null", !strcmp(ia, "lista") ? "local" : ext ? "externo" : "determinista (sin IA)");
    bput(o, "\n  \"politica\": {\"riesgos\": [\"LIBRE\", \"CONFIRMAR\", \"PROHIBIDO\"], \"punto_de_retorno\": true, \"verificacion_independiente\": true, "
            "\"permisos\": \"por operación concreta, los da el dueño\", \"prohibido_siempre\": [\"discos\", \"arranque/firmware\", \"shell libre\", \"tocar el broker\", \"equipos ajenos\"]},");
    bput(o, "\n  \"capacidades\": ["); int p1 = 1;
    cap(o, &p1, "diagnostico_equipo", "octo-linux", "observacion", 1, "placas, drivers, red, radios, sonido, batería, pantalla, errores");
    cap(o, &p1, "terminal_mirar", "octo-linux", "observacion", 1, "comandos de una lista cerrada, sin shell");
    cap(o, &p1, "drivers_modulos", "octo-linux", "administracion", hay_ruta("/lib/modules"), pci_sin ? "hay placas sin driver: ver diagnóstico" : "con permiso y punto de retorno");
    cap(o, &p1, "paquetes_apk", "octo-linux", "administracion", apk, dat ? "con permiso; se guardan en OCTODATA y se reponen solos al arrancar" : "con permiso; sin OCTODATA se pierden al reiniciar");
    cap(o, &p1, "red", "octo-net/octo-linux", "administracion", 1, "interfaces, DHCP");
    cap(o, &p1, "wifi", "octo-wifi/iwd", "administracion", wifi > 0, wifi ? "placa Wi-Fi presente" : "no hay placa Wi-Fi reconocida");
    cap(o, &p1, "radios", "octo-linux", "administracion", radios > 0, radios ? "rfkill" : "sin radios");
    cap(o, &p1, "sonido", "octo-linux", "administracion", sonido, sonido ? "ALSA" : "no hay placa de sonido reconocida");
    cap(o, &p1, "brillo", "octo-linux", "administracion", br, br ? "backlight" : "sin control de brillo");
    cap(o, &p1, "bateria", "octo-linux", "observacion", bat > 0, bat ? "power_supply" : "no hay batería");
    cap(o, &p1, "deshacer_cambios", "octo-linux", "recuperacion", 1, dat ? "puntos de retorno en OCTODATA" : "puntos de retorno en RAM (se pierden al apagar)");
    cap(o, &p1, "python_jaula", "octo-py", "interaccion", py, "programas en jaula sin red; tentáculos nuevos con permiso");
    cap(o, &p1, "puerta_mcp", "octo-mcp", "interaccion", mcp, "cualquier IA usa este catálogo con el mismo broker");
    cap(o, &p1, "puerta_ssh", "octo-ssh", "interaccion", ssh, ssh ? "abierta (solo MCP, con llave)" : "cerrada (ssh prender)");
    cap(o, &p1, "web", "octo-web/firefox", "interaccion", 1, "navegador y búsqueda");
    cap(o, &p1, "instalar_en_disco", "octo-instalar", "administracion", 0, "desde el menú de arranque; solo el dueño, nunca una IA");
    cap(o, &p1, "nodos", "octo-node", "interaccion", 0, "pendiente (aportes 13 y 17: Android, Windows, otros OCTOPUS)");
    cap(o, &p1, "uefi_prearranque", "-", "observacion", 0, "pendiente (aporte 17, nivel L0; sin escribir firmware)");
    cap(o, &p1, "taller_dispositivos", "octo-usb/octo-android/octo-router", "observacion", 0, "pendiente (aportes 13 y 14)");
    bput(o, "\n  ],\n  \"dispositivos\": {\"placas_sin_driver\": %d, \"wifi\": %d, \"radios\": %d, \"baterias\": %d, \"sonido\": %s, \"brillo\": %s}\n}\n",
            pci_sin, wifi, radios, bat, sonido ? "true" : "false", br ? "true" : "false");
    if (dat) {                                        /* perfil del hardware para el próximo arranque */
        char d[200], h[65], p[300]; ruta_datos(d, sizeof d, "perfiles"); mkdir(d, 0700);
        char huella[400]; snprintf(huella, sizeof huella, "%s|%ld|%d|%d|%d", cpu, tot / 65536, wifi, bat, sonido); sha256_hex(huella, strlen(huella), h);
        snprintf(p, sizeof p, "%s/%.16s.json", d, h); escribir_archivo(p, o->b);
    }
    return 0;
}

static int cmd_comandos(buf_t *o) {
    bput(o, "Comandos de terminal que puede usar la IA (sin shell; palabras validadas):\nLIBRE (solo miran):\n");
    for (int i = 0; i < NREG; i++) if (REGLAS[i].riesgo == LIBRE && REGLAS[i].para[0]) bput(o, "  %s — %s\n", REGLAS[i].patron, REGLAS[i].para);
    bput(o, "  dmesg [--level=err,warn] — mensajes del kernel\nCON PERMISO DEL DUEÑO (punto de retorno, verificación, se puede deshacer):\n");
    for (int i = 0; i < NREG; i++) if (REGLAS[i].riesgo == CONFIRMAR && REGLAS[i].para[0]) bput(o, "  %s — %s\n", REGLAS[i].patron, REGLAS[i].para);
    bput(o, "PROHIBIDO para cualquier IA: borrar/formatear/particionar discos, instalar o tocar el arranque, shell, sudo, descargas, editar archivos, tocar OCTOPUS.\n"
            "{P}=nombre de paquete/módulo/servicio, {IF}=interfaz, {R}=archivo de /proc,/sys,/etc/apk o registros, {D}=carpeta, {N}=número, {U}=auto o dirección de impresora, {M}=dirección Bluetooth, {H}=equipo, {RF}=wifi|bluetooth|all\n");
    return 0;
}

int main(int argc, char **argv) {
    static char sal[MAXOUT]; buf_t o = {sal, sizeof sal, 0, 0}; sal[0] = 0;
    for (int fd = 3; fd < 256; fd++) close(fd);       /* nada de quien nos llamó pasa a los servicios que queden andando (cups, bluetoothd) */
    if (argc < 2) { fprintf(stderr, "uso: octo-linux riesgo|ver|aplicar \"CMD\" | deshacer [ID] | cambios | diagnostico | comandos\n"); return 1; }
    const char *c = argv[1], *cmd = argc > 2 ? argv[2] : ""; int rc = 0;
    if (!strcmp(c, "riesgo")) {
        char tok[MAXTOK][256]; int nt; const regla_t *r; char m[300];
        int rg = clasificar(cmd, tok, &nt, &r, m, sizeof m);
        if (rg == CONFIRMAR && r->tipo == T_APK_ADD && !geteuid()) {       /* no se pide permiso para algo que no existe. Sin la lista bajada no se puede saber: lo dice aplicar */
            char x[4000]; buf_t d = {x, sizeof x, 0, 0}; x[0] = 0; char t[MAXTOK][256]; snprintf(t[0], 256, "apk"); snprintf(t[1], 256, "update"); correr_argv(t, 2, 60, &d);
            if (strstr(x, "distinct packages available") && !strstr(x, "unavailable")) for (int i = 2; i < nt; i++) { x[0] = 0; d.l = 0; snprintf(t[1], 256, "search"); snprintf(t[2], 256, "-x"); snprintf(t[3], 256, "%s", tok[i]); correr_argv(t, 4, 30, &d);
                if (!strstr(x, tok[i])) { printf("PROHIBIDO\tno encontré ningún programa que se llame «%s»\n", tok[i]); return 3; } } }
        printf("%s\t%s\n", rg == LIBRE ? "LIBRE" : rg == CONFIRMAR ? "CONFIRMAR" : "PROHIBIDO", m);
        if (rg == CONFIRMAR) { char des[300]; plan_deshacer(tok, nt, r, des, sizeof des); printf("deshacer\t%s\n", des[0] ? des : r && r->tipo == T_IMPP ? "no se puede: la hoja ya sale impresa" : "no hace falta o no tiene vuelta atrás automática"); }
        return rg == LIBRE ? 0 : rg == CONFIRMAR ? 2 : 3;
    }
    if (!strcmp(c, "ver")) {
        char tok[MAXTOK][256]; int nt; const regla_t *r; char m[300];
        int rg = clasificar(cmd, tok, &nt, &r, m, sizeof m);
        if (rg == PROHIBIDO) { printf("No lo hago: %s.\n", m); registrar("linux", "rechazado", cmd); return 3; }
        if (rg == CONFIRMAR) { printf("Ese comando cambia el sistema: hay que pedirlo como cambio (linux_cambiar), con permiso del dueño.\n"); return 2; }
        rc = correr(tok, nt, r, &o) ? 1 : 0; registrar("linux", "ver", cmd);
    }
    else if (!strcmp(c, "aplicar")) rc = aplicar(cmd, &o, 0, NULL);
    else if (!strcmp(c, "deshacer")) rc = cmd_deshacer(cmd, &o, argc > 3 && !strcmp(argv[3], "--ver"));
    else if (!strcmp(c, "cambios")) rc = cmd_cambios(&o);
    else if (!strcmp(c, "diagnostico")) rc = cmd_diagnostico(&o);
    else if (!strcmp(c, "comandos")) rc = cmd_comandos(&o);
    else if (!strcmp(c, "capacidades")) { rc = cmd_capacidades(&o); fputs(sal, stdout); return rc; }
    else { fprintf(stderr, "comando desconocido: %s\n", c); return 1; }
    ocultar(sal);
    if (o.recortado) { size_t l = strlen(sal); snprintf(sal + (l > sizeof sal - 40 ? sizeof sal - 40 : l), 40, "\n[salida recortada a 64 KB]\n"); }
    fputs(sal, stdout);
    if (!sal[0]) puts("(sin salida)");
    return rc;
}
