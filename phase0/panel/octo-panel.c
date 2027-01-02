/* octo-panel: servidor chico de la pantalla de inicio de OCTOPUS (interfaz opción A).
 * Escucha SOLO en 127.0.0.1 (puerto 7070). Sirve la página (HTML/CSS/JS de /usr/share/octopus/panel) y una API JSON:
 *   GET  /api/system               CPU, RAM, almacenamiento, temperatura, batería, red y Wi-Fi (datos reales o null)
 *   GET  /api/mcp/status           puerta MCP, herramientas publicadas, pedidos pendientes, IA local/externa, SSH
 *   GET  /api/activity?limit=N     últimas acciones del registro (sin claves)
 *   GET  /api/chat?since=N         charla con el asistente (la escribe octo-shell en /run/octopus/panel)
 *   POST /api/chat                 {"message":"..."}  se le pasa al asistente como si se tipeara
 *   GET  /api/permissions/pending  qué confirmación espera el asistente (permiso de una IA por MCP, apagar, etc.)
 *   POST /api/permissions/decision {"id":"...","decision":"allow|deny|show_code"}
 *   GET  /api/programas            programas creados por la IA y su ventana (datos, nunca código a ejecutar en la página)
 *   POST /api/programas            {"accion":"correr|codigo|anterior|borrar","nombre":"...","datos":{...}}  lo hace octo-agent, en la jaula
 *   POST /api/apps/launch          {"app":"firefox|terminal|files|wifi|menu|assistant"}  lista cerrada
 *   Pantalla de la IA (ia.html, la misma ui.html del banco de pruebas): octo-agent trabaja aparte y deja sus pasos en
 *   /run/octopus/ia/eventos.jsonl; acá solo se lanzan los pedidos y se leen los eventos.
 *   POST /api/ia/orden {"texto"}   octo-agent decir TEXTO (comando, crear programa u orden)
 *   POST /api/ia/respuesta {"texto"} octo-agent responder TEXTO (sí, no, ver código o qué cambiar)
 *   POST /api/ia/frenar {}         frena el trabajo en curso apenas termine el paso (se retoma con «seguí»)
 *   GET  /api/ia/eventos?desde=N   eventos desde N (espera hasta 20 s si no hay nuevos)
 *   GET  /api/ia/estado            cerebro, versión y Mis programas
 *   GET  /api/ia/archivos          archivos de la carpeta del dueño (para programas con permiso de leer un archivo)
 *   GET  /api/ia/app/NOMBRE        la ventana HTML propia de un programa: sin token (la abre un iframe), aislada con CSP sandbox y sin red
 *   POST /api/ia/app/usar {"nombre","datos":[…]}  lo único que puede pedir esa ventana, por medio de la pantalla: correr SU programa
 * Reglas: no decide permisos (los contesta el asistente con el broker de siempre), no ejecuta comandos libres,
 * no devuelve claves, MAC ni contenido de archivos. Toda la API pide el token X-Octopus-Token (OCTO_PANEL_TOKEN,
 * lo genera octo-escritorio y solo lo pueden leer root y "persona"), Host 127.0.0.1 y mismo origen.
 * Variables para pruebas: OCTO_PANEL_PUERTO, OCTO_PANEL_WWW.
 * Autor: Nicolás Bergese. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <errno.h>
#include <signal.h>
#include <poll.h>
#include <ifaddrs.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include "../agent/cJSON.h"
#include "../common/acciones.h"

#define PANEL "/run/octopus/panel"
#define DIR_PEND "/run/octopus/mcp/pendientes"
#define MAX_CAB 8192
#define MAX_CUERPO 4000000                       /* los datos de una planilla grande */
#define MAX_MENSAJE 700

static int puerto = 7070;
static const char *www = "/usr/share/octopus/panel";
static char token[129];

/* ---------- texto dinámico para armar JSON ---------- */
typedef struct { char *s; size_t n, cap; } buf_t;
static void bput(buf_t *b, const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); char *t = NULL; int k = vasprintf(&t, fmt, ap); va_end(ap);
    if (k < 0) return;
    if (b->n + (size_t)k + 1 > b->cap) { b->cap = (b->n + k + 1) * 2; b->s = realloc(b->s, b->cap); }
    memcpy(b->s + b->n, t, (size_t)k + 1); b->n += k; free(t);
}
static void bstr(buf_t *b, const char *s) {           /* cadena JSON con comillas; NULL -> null */
    if (!s) { bput(b, "null"); return; }
    bput(b, "\"");
    for (const unsigned char *c = (const unsigned char *)s; *c; c++) {
        if (*c == '"' || *c == '\\') bput(b, "\\%c", *c);
        else if (*c == '\n') bput(b, "\\n");
        else if (*c < 0x20 || *c == 0x7f) bput(b, "\\u%04x", *c);
        else if (*c == '<') bput(b, "\\u003c");       /* nunca HTML activo, ni por error */
        else bput(b, "%c", *c);
    }
    bput(b, "\"");
}

/* ---------- utilidades ---------- */
static long leer_num(const char *p, long def) { char *s = leer_archivo(p, 64); long v = s ? strtol(s, NULL, 10) : def; if (!s) v = def; free(s); return v; }
static void leer_linea(const char *p, char *o, size_t n) { char *s = leer_archivo(p, 256); o[0] = 0; if (s) { snprintf(o, n, "%s", s); o[strcspn(o, "\n")] = 0; } free(s); }
static int proceso_vivo(const char *nombre, const char *arg) {   /* busca en /proc por nombre de programa (y argumento) */
    DIR *d = opendir("/proc"); struct dirent *e; int hay = 0;
    while (d && !hay && (e = readdir(d))) {
        if (!isdigit((unsigned char)e->d_name[0])) continue;
        char p[64], c[512]; snprintf(p, sizeof p, "/proc/%s/cmdline", e->d_name);
        int fd = open(p, O_RDONLY); if (fd < 0) continue;
        ssize_t n = read(fd, c, sizeof c - 1); close(fd); if (n <= 0) continue; c[n] = 0;
        const char *b = strrchr(c, '/'); b = b ? b + 1 : c;
        if (strcmp(b, nombre)) continue;
        if (!arg) { hay = 1; break; }
        size_t l = strlen(c); if ((ssize_t)l + 1 < n && !strcmp(c + l + 1, arg)) hay = 1;
    }
    if (d) closedir(d);
    return hay;
}
static int utf8_valido(const char *s) {
    const unsigned char *p = (const unsigned char *)s;
    while (*p) {
        int n = *p < 0x80 ? 0 : (*p & 0xE0) == 0xC0 ? 1 : (*p & 0xF0) == 0xE0 ? 2 : (*p & 0xF8) == 0xF0 ? 3 : -1;
        if (n < 0 || (n == 1 && *p < 0xC2)) return 0;
        p++;
        for (int i = 0; i < n; i++, p++) if ((*p & 0xC0) != 0x80) return 0;
    }
    return 1;
}
static void gb(char *o, size_t n, double kb) { snprintf(o, n, "%.1f", kb / 1048576.0); for (char *c = o; *c; c++) if (*c == '.') *c = ','; }

/* ---------- datos del equipo ---------- */
static void cpu_muestra(unsigned long long *tot, unsigned long long *idle) {
    char *s = leer_archivo("/proc/stat", 4096); unsigned long long v[10] = {0};
    *tot = *idle = 0; if (!s) return;
    sscanf(s, "cpu %llu %llu %llu %llu %llu %llu %llu %llu", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7]);
    for (int i = 0; i < 8; i++) *tot += v[i];
    *idle = v[3] + v[4]; free(s);
}
static long meminfo(const char *s, const char *k) { const char *p = strstr(s, k); return p ? strtol(p + strlen(k), NULL, 10) : -1; }

/* Wi-Fi: nombre de la red con iwctl (cada 10 s como mucho), señal de /proc/net/wireless */
static char wifi_dev[32], wifi_ssid[80]; static time_t wifi_t;
static void wifi_estado(void) {
    wifi_dev[0] = 0;
    DIR *d = opendir("/sys/class/net"); struct dirent *e;
    while (d && (e = readdir(d))) { char p[300]; struct stat st; snprintf(p, sizeof p, "/sys/class/net/%s/wireless", e->d_name); if (e->d_name[0] != '.' && !stat(p, &st)) { snprintf(wifi_dev, sizeof wifi_dev, "%s", e->d_name); break; } }
    if (d) closedir(d);
    if (!wifi_dev[0] || time(0) - wifi_t < 10) return;
    wifi_t = time(0); wifi_ssid[0] = 0;
    if (access("/usr/bin/iwctl", X_OK)) return;
    int pf[2]; if (pipe(pf)) return;
    pid_t p = fork();
    if (p == 0) { int nul = open("/dev/null", O_RDWR); dup2(nul, 0); dup2(pf[1], 1); dup2(nul, 2); close(pf[0]); execl("/usr/bin/iwctl", "iwctl", "station", wifi_dev, "show", (char *)0); _exit(127); }
    close(pf[1]);
    char out[4096]; size_t n = 0; struct pollfd q = {pf[0], POLLIN, 0};
    while (n < sizeof out - 1 && poll(&q, 1, 2000) > 0) { ssize_t k = read(pf[0], out + n, sizeof out - 1 - n); if (k <= 0) break; n += k; }
    out[n] = 0; close(pf[0]); kill(p, SIGKILL); waitpid(p, NULL, 0);
    for (char *a = out, *b = out; ; ) {               /* sin colores de la terminal */
        if (*a == 0x1b) { while (*a && !isalpha((unsigned char)*a)) a++; if (*a) a++; continue; }
        if (!(*b++ = *a++)) break;
    }
    char *l = strstr(out, "Connected network");
    if (l) { l += 17; while (*l == ' ') l++; size_t k = strcspn(l, "\n"); while (k && l[k - 1] == ' ') k--; snprintf(wifi_ssid, sizeof wifi_ssid, "%.*s", (int)k, l); }
}
static int wifi_senal(void) {
    char *s = leer_archivo("/proc/net/wireless", 4096); int q = -1;
    if (s && wifi_dev[0]) { char k[40]; snprintf(k, sizeof k, "%s:", wifi_dev); char *p = strstr(s, k); float f; if (p && sscanf(p + strlen(k), " %*s %f", &f) == 1) q = (int)(f * 100 / 70); }
    free(s); return q < 0 ? -1 : q > 100 ? 100 : q;
}

static void aspecto(const char *k, char *o, size_t n, const char *def) {          /* preferencias de octo-aspecto */
    char l[100]; size_t lk = strlen(k); snprintf(o, n, "%s", def); FILE *f = fopen(persistente() ? "/data/octopus/aspecto.txt" : "/run/octopus/aspecto.txt", "r");
    while (f && fgets(l, sizeof l, f)) { l[strcspn(l, "\n")] = 0; if (!strncmp(l, k, lk) && l[lk] == '=') snprintf(o, n, "%s", l + lk + 1); }
    if (f) fclose(f);
}
static void api_system(buf_t *b) {
    static unsigned long long pt, pi;
    unsigned long long t, i; cpu_muestra(&t, &i);
    if (!pt) { pt = t; pi = i; usleep(250000); cpu_muestra(&t, &i); }
    int cpu = t > pt ? (int)(100 - (i - pi) * 100 / (t - pt)) : -1; pt = t; pi = i;
    long nucleos = sysconf(_SC_NPROCESSORS_ONLN);
    char *mi = leer_archivo("/proc/meminfo", 8192); long mt = mi ? meminfo(mi, "MemTotal:") : -1, ma = mi ? meminfo(mi, "MemAvailable:") : -1; free(mi);
    bput(b, "{\"cpu\":{\"percent\":");
    if (cpu >= 0) bput(b, "%d", cpu); else bput(b, "null");
    bput(b, ",\"detail\":\"%ld núcleo%s\"},\"ram\":", nucleos, nucleos == 1 ? "" : "s");
    if (mt > 0 && ma >= 0) { char u[16], tt[16]; gb(u, sizeof u, mt - ma); gb(tt, sizeof tt, mt); bput(b, "{\"percent\":%ld,\"detail\":\"%s / %s GB\"}", (mt - ma) * 100 / mt, u, tt); }
    else bput(b, "null");
    struct statvfs v; bput(b, ",\"disk\":");      /* lo único que se guarda: la partición OCTODATA del pendrive */
    if (!access("/data/octopus", F_OK) && !statvfs("/data", &v) && v.f_blocks) {
        double tot = (double)v.f_blocks * v.f_frsize / 1024, lib = (double)v.f_bavail * v.f_frsize / 1024; char u[16], tt[16]; gb(u, sizeof u, tot - lib); gb(tt, sizeof tt, tot);
        bput(b, "{\"percent\":%d,\"detail\":\"Pendrive: %s / %s GB\"}", (int)((tot - lib) * 100 / tot), u, tt);
    } else bput(b, "{\"percent\":null,\"detail\":\"Sin OCTODATA: no se guarda\"}");
    long temp = -1; DIR *d = opendir("/sys/class/thermal"); struct dirent *e;
    while (d && (e = readdir(d))) { if (strncmp(e->d_name, "thermal_zone", 12)) continue; char p[300]; snprintf(p, sizeof p, "/sys/class/thermal/%s/temp", e->d_name); long x = leer_num(p, -1); if (x > 1000 && x < 120000 && x > temp) temp = x; }
    if (d) closedir(d);
    bput(b, ",\"temperature\":"); if (temp > 0) bput(b, "{\"celsius\":%ld}", temp / 1000); else bput(b, "null");
    int bat = -1, ac = -1; char est[32] = "";
    d = opendir("/sys/class/power_supply");
    while (d && (e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        char p[300], ty[32]; snprintf(p, sizeof p, "/sys/class/power_supply/%s/type", e->d_name); leer_linea(p, ty, sizeof ty);
        if (!strcmp(ty, "Battery") && bat < 0) { snprintf(p, sizeof p, "/sys/class/power_supply/%s/capacity", e->d_name); bat = (int)leer_num(p, -1); snprintf(p, sizeof p, "/sys/class/power_supply/%s/status", e->d_name); leer_linea(p, est, sizeof est); }
        if (!strcmp(ty, "Mains")) { snprintf(p, sizeof p, "/sys/class/power_supply/%s/online", e->d_name); ac = (int)leer_num(p, -1); }
    }
    if (d) closedir(d);
    bput(b, ",\"battery\":");
    if (bat >= 0) {
        const char *s = !strcmp(est, "Charging") ? "Cargando" : !strcmp(est, "Full") ? "Completa" : !strcmp(est, "Discharging") ? "Con batería" : ac == 1 ? "Enchufada" : "Sin dato de carga";
        bput(b, "{\"percent\":%d,\"state\":\"%s\"}", bat > 100 ? 100 : bat, s);
    } else bput(b, ac == 1 ? "{\"percent\":null,\"state\":\"Sin batería (enchufada)\"}" : "null");
    wifi_estado();
    char ip[INET_ADDRSTRLEN] = "", ipw[INET_ADDRSTRLEN] = "", cable[32] = ""; struct ifaddrs *ifs, *f;
    if (!getifaddrs(&ifs)) {
        for (f = ifs; f; f = f->ifa_next) {
            if (!f->ifa_addr || f->ifa_addr->sa_family != AF_INET || !strcmp(f->ifa_name, "lo")) continue;
            char a[INET_ADDRSTRLEN]; inet_ntop(AF_INET, &((struct sockaddr_in *)f->ifa_addr)->sin_addr, a, sizeof a);
            if (wifi_dev[0] && !strcmp(f->ifa_name, wifi_dev)) snprintf(ipw, sizeof ipw, "%s", a);
            else { if (!ip[0]) snprintf(ip, sizeof ip, "%s", a); snprintf(cable, sizeof cable, "%s", f->ifa_name); }
        }
        freeifaddrs(ifs);
    }
    int sen = wifi_senal();
    bput(b, ",\"wifi\":");
    if (wifi_dev[0]) { bput(b, "{\"present\":true,\"connected\":%s,\"ssid\":", wifi_ssid[0] ? "true" : "false"); bstr(b, wifi_ssid[0] ? wifi_ssid : NULL); bput(b, ",\"ip\":"); bstr(b, ipw[0] ? ipw : NULL); bput(b, ",\"signal_percent\":"); if (sen >= 0 && wifi_ssid[0]) bput(b, "%d}", sen); else bput(b, "null}"); }
    else bput(b, "{\"present\":false,\"connected\":false,\"ssid\":null,\"ip\":null,\"signal_percent\":null}");
    bput(b, ",\"network\":{\"online\":%s,\"ethernet_state\":", ip[0] || ipw[0] ? "true" : "false");
    char et[80]; snprintf(et, sizeof et, "Conectada (%s)", ip); bstr(b, ip[0] ? et : "Sin conexión por cable");
    char te[40], le[40], fo[40]; aspecto("tema", te, sizeof te, "azul"); aspecto("letra", le, sizeof le, "100"); aspecto("fondo", fo, sizeof fo, "octopus");
    char ve[40]; leer_linea("/etc/octopus/version", ve, sizeof ve);
    bput(b, "},\"version\":"); bstr(b, ve); bput(b, ",\"look\":{\"tema\":"); bstr(b, te); bput(b, ",\"letra\":%d,\"fondo\":", atoi(le)); bstr(b, fo);
    bput(b, "},\"ts\":%ld}", (long)time(0));
}

static int contar_pedidos(void) {
    DIR *d = opendir(DIR_PEND); struct dirent *e; int n = 0;
    while (d && (e = readdir(d))) { size_t l = strlen(e->d_name); if (l > 7 && !strcmp(e->d_name + l - 7, ".pedido")) n++; }
    if (d) closedir(d);
    return n;
}
static void cuenta_biblio(const char *n, const char *de, int v, void *u) { (void)n; (void)de; (void)v; (*(int *)u)++; }
static void cfg_valor(const char *clave, char *o, size_t n) {      /* config del asistente: solo se mira, nunca se devuelve la clave */
    const char *arch[] = {"/data/octopus/config.txt", "/run/octopus/config.txt", "/run/octopus/importado.txt"}; o[0] = 0;
    for (int a = 0; a < 3; a++) {
        FILE *f = fopen(arch[a], "r"); char l[600]; size_t k = strlen(clave);
        while (f && fgets(l, sizeof l, f)) if (!strncmp(l, clave, k) && l[k] == '=') { l[strcspn(l, "\r\n")] = 0; snprintf(o, n, "%s", l + k + 1); }
        if (f) fclose(f);
    }
}
static void api_mcp(buf_t *b) {
    int activo = !access("/run/octopus/mcp.sock", F_OK) && proceso_vivo("octo-mcp", "servir");
    int herr = 0; for (int i = 0; i < NCAT; i++) if (CATALOGO[i].riesgo != PROHIBIDO) herr++;
    int bib = 0; biblioteca_listar(cuenta_biblio, &bib);
    char loc[32] = "apagada"; FILE *f = fopen("/run/octopus/ia-local.txt", "r"); char l[300];
    while (f && fgets(l, sizeof l, f)) if (!strncmp(l, "estado=", 7)) { l[strcspn(l, "\n")] = 0; snprintf(loc, sizeof loc, "%s", l + 7); }
    if (f) fclose(f);
    char clave[8], act[8], prov[32]; cfg_valor("ia_clave", clave, sizeof clave); cfg_valor("ia_activa", act, sizeof act); cfg_valor("ia_proveedor", prov, sizeof prov);
    const char *ext = !clave[0] ? "sin clave" : !strcmp(act, "no") ? "apagada" : "activa";
    bput(b, "{\"active\":%s,\"tools\":%d,\"library\":%d,\"pending\":%d,\"ssh\":%s,\"ai_local\":", activo ? "true" : "false", herr + bib, bib, contar_pedidos(), proceso_vivo("dropbearmulti", NULL) || proceso_vivo("dropbear", NULL) ? "true" : "false");
    bstr(b, loc); bput(b, ",\"ai_external\":"); bstr(b, ext); bput(b, ",\"ai_provider\":"); bstr(b, prov[0] ? prov : "groq");
    bput(b, ",\"status\":"); bstr(b, activo ? "Activo" : "Apagado");
    bput(b, ",\"ts\":%ld}", (long)time(0));
}

static int secreto(const char *s) {
    const char *m[] = {"clave", "password", "passphrase", "token", "contraseña", "secret", "ia_clave", NULL};
    for (int i = 0; m[i]; i++) if (strcasestr(s, m[i])) return 1;
    return 0;
}
static void api_activity(buf_t *b, int limite) {
    char *s = leer_archivo("/run/octopus/registro.log", 1 << 20);
    bput(b, "{\"lines\":[");
    if (s) {
        char *lin[100]; int n = 0;
        for (char *p = strtok(s, "\n"); p; p = strtok(NULL, "\n")) { if (n == limite) { memmove(lin, lin + 1, sizeof(char *) * (limite - 1)); n--; } lin[n++] = p; }
        for (int i = n - 1, k = 0; i >= 0; i--, k++) {
            char *c1 = strchr(lin[i], '\t'); if (!c1) continue; *c1++ = 0;
            char *c2 = strchr(c1, '\t'); if (c2) *c2++ = 0; else c2 = "";
            char hora[6] = ""; if (strlen(lin[i]) >= 16) snprintf(hora, sizeof hora, "%.5s", lin[i] + 11);
            char det[124]; snprintf(det, sizeof det, "%s", c2); if (strlen(c2) > 120) strcpy(det + 117, "...");
            while (strlen(det) && (det[strlen(det) - 1] & 0xC0) == 0x80) det[strlen(det) - 1] = 0;   /* no cortar una letra a la mitad */
            if (!utf8_valido(det)) snprintf(det, sizeof det, "(texto ilegible)");
            if (secreto(c1) || secreto(det)) snprintf(det, sizeof det, "[oculto]");
            bput(b, "%s{\"time\":", k ? "," : ""); bstr(b, hora); bput(b, ",\"event\":"); bstr(b, c1); bput(b, ",\"detail\":"); bstr(b, det); bput(b, "}");
        }
        free(s);
    }
    bput(b, "]}");
}

/* ---------- charla: la escribe octo-shell; acá solo se lee y se le dejan mensajes ---------- */
static void api_chat_get(buf_t *b, long desde) {
    char *s = leer_archivo(PANEL "/charla.jsonl", 1 << 18);
    char *lin[80]; int n = 0; long ult = desde;
    for (char *p = s ? strtok(s, "\n") : NULL; p; p = strtok(NULL, "\n")) {
        long k; if (sscanf(p, "{\"n\":%ld,", &k) != 1 || k <= desde) continue;
        if (n == 80) { memmove(lin, lin + 1, sizeof(char *) * 79); n--; }
        lin[n++] = p; if (k > ult) ult = k;
    }
    bput(b, "{\"messages\":[");
    for (int i = 0; i < n; i++) bput(b, "%s%s", i ? "," : "", lin[i]);
    struct stat si; long ini = lstat("/run/persona/inicio", &si) ? 0 : (long)si.st_mtim.tv_sec * 1000 + si.st_mtim.tv_nsec / 1000000;   /* última vez que tocaron Inicio en la barra */
    bput(b, "],\"inicio\":%ld,\"last\":%ld,\"busy\":%s,\"assistant\":%s}", ini, ult, access(PANEL "/ocupado", F_OK) ? "false" : "true", proceso_vivo("octo-shell-gui", NULL) ? "true" : "false");
    free(s);
}
static int dejar_mensaje(const char *texto) {        /* 0 ok, -1 error, -2 cola llena */
    mkdir(PANEL, 0700); mkdir(PANEL "/entrada", 0700);
    DIR *d = opendir(PANEL "/entrada"); struct dirent *e; int n = 0;
    while (d && (e = readdir(d))) if (strstr(e->d_name, ".msg")) n++;
    if (d) closedir(d);
    if (n >= 3) return -2;
    static int sec; struct timeval tv; gettimeofday(&tv, 0);
    char p[128], t[140]; snprintf(p, sizeof p, PANEL "/entrada/%011ld%06ld-%04d.msg", (long)tv.tv_sec, (long)tv.tv_usec, ++sec % 10000);
    snprintf(t, sizeof t, "%s.tmp", p);
    int fd = open(t, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600); if (fd < 0) return -1;
    size_t l = strlen(texto); int ok = write(fd, texto, l) == (ssize_t)l; close(fd);
    if (!ok || rename(t, p)) { unlink(t); return -1; }
    return 0;
}
static void leer_espera(char *o, size_t n) { leer_linea(PANEL "/espera", o, n); }
static int id_mcp_valido(const char *id) { size_t l = strlen(id); if (!l || l > 20) return 0; for (size_t i = 0; i < l; i++) if (!isxdigit((unsigned char)id[i])) return 0; return 1; }
static void api_pending(buf_t *b) {
    char esp[40]; leer_espera(esp, sizeof esp);
    if (!esp[0] || !proceso_vivo("octo-shell-gui", NULL)) { bput(b, "{\"pending\":null}"); return; }
    const char *tit = "El asistente espera tu respuesta", *mot = "Mirá el último mensaje del asistente.", *ries = "No se hace nada hasta que contestes.", *quien = "OCTOPUS";
    char cli[64] = "", tt[80] = "", dato[320] = "", acc[48] = ""; int codigo = 0;
    if (!strncmp(esp, "mcp:", 4) && id_mcp_valido(esp + 4)) {
        char p[96]; snprintf(p, sizeof p, DIR_PEND "/%s.pedido", esp + 4);
        FILE *f = fopen(p, "r"); char l[700];
        if (!f) { bput(b, "{\"pending\":null}"); return; }
        while (fgets(l, sizeof l, f)) {
            l[strcspn(l, "\n")] = 0;
            if (!strncmp(l, "cliente=", 8)) snprintf(cli, sizeof cli, "%s", l + 8);
            else if (!strncmp(l, "titulo=", 7)) snprintf(tt, sizeof tt, "%s", l + 7);
            else if (!strncmp(l, "accion=", 7)) snprintf(acc, sizeof acc, "%s", l + 7);
            else if (!strncmp(l, "dato=", 5)) snprintf(dato, sizeof dato, "%s", l + 5);
            else if (!strncmp(l, "sha256=", 7)) codigo = 1;
        }
        fclose(f);
        if (secreto(dato) || !utf8_valido(dato)) snprintf(dato, sizeof dato, "[oculto]");
        if (!utf8_valido(cli)) snprintf(cli, sizeof cli, "IA");
        if (!utf8_valido(tt)) snprintf(tt, sizeof tt, "%s", acc);
        tit = tt; quien = cli; mot = dato[0] ? dato : "Sin detalle.";
        ries = codigo ? "Quiere guardar un programa en tu biblioteca. Miralo antes de decidir. Si no contestás en 2 minutos, no se hace."
                      : "Lo pide una IA conectada por MCP. Si no contestás en 2 minutos, no se hace.";
    }
    else if (!strcmp(esp, "apagar")) { tit = "Apagar la computadora"; mot = "Lo pediste vos."; ries = "Se cierra todo lo que esté abierto."; }
    else if (!strcmp(esp, "reiniciar")) { tit = "Reiniciar la computadora"; mot = "Lo pediste vos."; ries = "Se cierra todo lo que esté abierto."; }
    else if (!strcmp(esp, "crear_datos")) { tit = "Crear la partición OCTODATA en el pendrive"; mot = "Para recordar tu configuración entre arranques."; ries = "Solo escribe en el pendrive de OCTOPUS. Si había datos viejos en ese espacio libre, se pierden."; }
    else if (!strcmp(esp, "agente") || !strcmp(esp, "linux") || !strcmp(esp, "deshacer")) {
        tit = !strcmp(esp, "agente") ? "La IA pide confirmar un paso" : !strcmp(esp, "linux") ? "Cambiar el sistema" : "Deshacer un cambio";
        ries = "Antes de cambiar se guarda un punto de retorno; se verifica y, si no funciona, vuelve atrás solo. Después: «deshacer».";
        FILE *f = fopen(PANEL "/pedido.txt", "r"); char l[700], det[400] = "";
        while (f && fgets(l, sizeof l, f)) {
            l[strcspn(l, "\n")] = 0;
            if (!strncmp(l, "titulo=", 7)) snprintf(tt, sizeof tt, "%s", l + 7);
            else if (!strncmp(l, "dato=", 5)) snprintf(dato, sizeof dato, "%s", l + 5);
            else if (!strncmp(l, "detalle=", 8)) snprintf(det, sizeof det, "%s", l + 8);
            else if (!strncmp(l, "cerebro=", 8)) snprintf(cli, sizeof cli, "OCTOPUS (%s)", l + 8);
            else if (!strncmp(l, "codigo=", 7)) { codigo = 1; ries = "Lo escribió la IA y ya se probó en la jaula: sin internet y sin ver tus archivos. Podés leerlo antes de decidir."; }
        }
        if (f) fclose(f);
        if (secreto(dato) || !utf8_valido(dato)) snprintf(dato, sizeof dato, "[oculto]");
        if (!utf8_valido(det) || secreto(det)) det[0] = 0;
        if (tt[0] && utf8_valido(tt)) tit = tt;
        if (cli[0] && utf8_valido(cli)) quien = cli;
        static char mot2[800]; snprintf(mot2, sizeof mot2, "%s%s%s", dato[0] ? dato : "Mirá el último mensaje del asistente.", det[0] ? " — " : "", det);
        mot = mot2;
    }
    bput(b, "{\"pending\":{\"id\":"); bstr(b, esp); bput(b, ",\"who\":"); bstr(b, quien); bput(b, ",\"action\":"); bstr(b, tit);
    bput(b, ",\"reason\":"); bstr(b, mot); bput(b, ",\"risk\":"); bstr(b, ries); bput(b, ",\"code\":%s}}", codigo ? "true" : "false");
}

/* ---------- Conectar con Claude: el dueño prende o apaga la puerta SSH con un clic (arranca siempre apagada) ---------- */
static char *puerta(const char *accion, int *rc) {
    int p[2]; if (pipe(p)) return NULL;
    pid_t h = fork(); if (h < 0) { close(p[0]); close(p[1]); return NULL; }
    if (h == 0) {
        int nul = open("/dev/null", O_RDONLY); dup2(nul, 0); dup2(p[1], 1); dup2(p[1], 2); for (int fd = 3; fd < 256; fd++) close(fd);
        const char *e = getenv("OCTO_SSH_BIN"); e = e && e[0] ? e : "/octopus/bin/octo-ssh"; execl(e, "octo-ssh", accion, (char *)0); _exit(127);
    }
    close(p[1]); char *r = malloc(4096); size_t n = 0; ssize_t k;
    while (n < 4095) { struct pollfd q = {p[0], POLLIN, 0}; if (poll(&q, 1, 15000) <= 0) break; if ((k = read(p[0], r + n, 4095 - n)) <= 0) break; n += (size_t)k; }
    r[n] = 0; close(p[0]); int st = 0; waitpid(h, &st, 0); *rc = WIFEXITED(st) ? WEXITSTATUS(st) : 1; return r;
}
static void api_puerta(buf_t *b, const char *aviso, int ok) {
    int rc = 0; char *r = puerta("estado", &rc), *s = NULL; char est[16] = "", hu[120] = "", cod[16] = ""; int ve = 0, ll = 0, se = 0, n = 0; bput(b, "{\"ips\":[");
    for (char *l = r ? strtok_r(r, "\n", &s) : NULL; l; l = strtok_r(NULL, "\n", &s)) {
        if (!strncmp(l, "ip=", 3)) { if (n++) bput(b, ","); bstr(b, l + 3); }
        else if (!strncmp(l, "estado=", 7)) snprintf(est, sizeof est, "%s", l + 7);
        else if (!strncmp(l, "huella=SHA256:", 14)) snprintf(hu, sizeof hu, "%s", l + 7);
        else if (!strncmp(l, "codigo=", 7) && strspn(l + 7, "ABCDEFGHJKLMNPQRSTUVWXYZ23456789") == 8) snprintf(cod, sizeof cod, "%.4s-%.4s", l + 7, l + 11);
        else if (!strncmp(l, "vence=", 6)) ve = atoi(l + 6);
        else if (!strncmp(l, "llaves=", 7)) ll = atoi(l + 7);
        else if (!strncmp(l, "sesiones=", 9)) se = atoi(l + 9);
    }
    free(r); bput(b, "],\"prendida\":%s,\"llaves\":%d,\"sesiones\":%d,\"codigo\":\"%s\",\"vence\":%d,\"ok\":%s,\"huella\":", !strcmp(est, "prendido") ? "true" : "false", ll, se, cod, ve, ok ? "true" : "false");
    bstr(b, hu); bput(b, ",\"aviso\":"); bstr(b, aviso && utf8_valido(aviso) ? aviso : ""); bput(b, "}");
}

/* ---------- abrir aplicaciones: lista cerrada, como "persona", sin datos del pedido ---------- */
static int abrir(const char *app) {
    static const struct { const char *nombre, *cmd; } APPS[] = {
        {"terminal", "foot"}, {"files", "pcmanfm"}, {"wifi", "/octopus/bin/octo-wifi-ventana"}, {"menu", "/octopus/bin/octo-menu"},
        {"ia", "/octopus/bin/octo-abriendo /octopus/bin/octo-ventana ia"}, {"panel", "/octopus/bin/octo-abriendo /octopus/bin/octo-ventana panel"}, {"brazos", "/octopus/bin/octo-abriendo /octopus/bin/octo-ventana brazos"},
        {"clave-groq", "/octopus/bin/octo-abriendo /octopus/bin/octo-web https://console.groq.com/keys"}, {"clave-openrouter", "/octopus/bin/octo-abriendo /octopus/bin/octo-web https://openrouter.ai/settings/keys"}, {NULL, NULL}};
    if (!strcmp(app, "assistant")) {                 /* la ventana del asistente vuelve a aparecer */
        long pid = leer_num("/run/octopus/asistente.pid", -1); char p[64], c[64];
        if (pid <= 1) return -1;
        snprintf(p, sizeof p, "/proc/%ld/comm", pid); leer_linea(p, c, sizeof c);
        if (strcmp(c, "octo-shell-gui")) return -1;
        return kill((pid_t)pid, SIGUSR1);
    }
    const char *cmd = NULL;
    if (!strcmp(app, "firefox")) cmd = "";
    for (int i = 0; APPS[i].nombre; i++) if (!strcmp(app, APPS[i].nombre)) cmd = APPS[i].cmd;
    if (!cmd || access("/run/persona/wayland-0", F_OK)) return -1;
    pid_t p = fork();
    if (p < 0) return -1;
    if (p == 0) {
        if (fork()) _exit(0);
        setsid(); int nul = open("/dev/null", O_RDWR); dup2(nul, 0); dup2(nul, 1); dup2(nul, 2);
        for (int fd = 3; fd < 256; fd++) close(fd);
        char *env[] = {"PATH=/octopus/bin:/usr/sbin:/usr/bin:/sbin:/bin", "WAYLAND_DISPLAY=wayland-0", "LANG=es_AR.UTF-8", NULL};
        if (!cmd[0]) execle("/octopus/bin/octo-navegador", "octo-navegador", (char *)0, env);   /* ya baja a "persona" sola */
        char c[300]; snprintf(c, sizeof c, "cd; export XDG_RUNTIME_DIR=/run/persona WAYLAND_DISPLAY=wayland-0 LANG=es_AR.UTF-8; exec %s", cmd);
        execle("/bin/su", "su", "-s", "/bin/sh", "persona", "-c", c, (char *)0, env);
        _exit(127);
    }
    waitpid(p, NULL, 0);
    return 0;
}

/* ---------- programas: octo-agent hace el trabajo; acá solo se valida y se pasa, sin shell ---------- */
static char *agente(const char *a1, const char *a2, const char *a3, int *rc) {
    int p[2]; if (pipe2(p, O_CLOEXEC)) return NULL;
    pid_t h = fork();
    if (h == 0) {
        int nul = open("/dev/null", O_RDWR); dup2(nul, 0); dup2(p[1], 1); dup2(nul, 2); alarm(100);
        const char *e = getenv("OCTO_AGENT_BIN"), *b = e && e[0] ? e : "/octopus/bin/octo-agent"; execl(b, "octo-agent", a1, a2, a3, (char *)0); _exit(127);
    }
    close(p[1]); size_t cap = 65536, n = 0; char *r = malloc(cap); ssize_t k;
    while ((k = read(p[0], r + n, cap - n - 1)) > 0) { n += (size_t)k; if (n + 1 >= cap) { if (cap > (4u << 20)) break; cap *= 2; r = realloc(r, cap); } }
    r[n] = 0; close(p[0]); int st = 0; if (h > 0) waitpid(h, &st, 0); *rc = h > 0 && WIFEXITED(st) ? WEXITSTATUS(st) : -1; return r;
}
static int programa_valido(const char *s) { size_t l = s ? strlen(s) : 0; return l >= 2 && l <= 32 && strspn(s, "abcdefghijklmnopqrstuvwxyz0123456789_") == l; }

/* ---------- pantalla de la IA ---------- */
#define IA_DIR "/run/octopus/ia"
#define IA_EV IA_DIR "/eventos.jsonl"
static void ia_evento(const char *tipo, const char *texto) {
    cJSON *d = cJSON_CreateObject(); if (texto) cJSON_AddStringToObject(d, "texto", texto); cJSON_AddStringToObject(d, "tipo", tipo);
    char *t = cJSON_PrintUnformatted(d); cJSON_Delete(d); if (!t) return;
    size_t l = strlen(t); char *b = malloc(l + 2); memcpy(b, t, l); b[l] = '\n'; free(t);
    int fd = open(IA_EV, O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0600); if (fd >= 0) { if (write(fd, b, l + 1) < 0) {} close(fd); }
    free(b);
}
static int ia_ocupado(void) { long p = leer_num(IA_DIR "/trabajando", 0); return p > 0 && !kill((pid_t)p, 0); }
/* octo-agent MODO TEXTO en segundo plano (nieto, para no dejar hijos colgados del panel) */
static int ia_lanzar(const char *modo, const char *texto) {
    pid_t h = fork(); if (h < 0) return -1;
    if (h == 0) {
        if (fork()) _exit(0);
        for (int fd = 3; fd < 1024; fd++) close(fd);                /* ni el puerto del panel ni la conexión quedan en la IA */
        setsid(); char pid[24]; snprintf(pid, sizeof pid, "%d", (int)getpid()); escribir_archivo(IA_DIR "/trabajando", pid);
        pid_t a = fork();
        if (a == 0) {
            int nul = open("/dev/null", O_RDWR); dup2(nul, 0); dup2(nul, 1); dup2(nul, 2); alarm(21600);      /* un trabajo largo puede llevar horas; se frena con /api/ia/frenar */
            setenv("OCTO_EVENTOS", IA_EV, 1);
            const char *e = getenv("OCTO_AGENT_BIN"), *b = e && e[0] ? e : "/octopus/bin/octo-agent"; execl(b, "octo-agent", modo, texto, (char *)0); _exit(127);
        }
        int st = 0; if (a > 0) waitpid(a, &st, 0);
        int rc = a > 0 && WIFEXITED(st) ? WEXITSTATUS(st) : -1;
        if (rc == 2) { FILE *f = fopen(IA_DIR "/espera", "w"); if (f) fclose(f); }
        else { unlink(IA_DIR "/espera"); unlink("/run/octopus/octo.txt"); if (rc < 0 || rc == 127) ia_evento("texto", "No pude correr la IA (octo-agent)."); ia_evento("fin", NULL); }
        unlink(IA_DIR "/trabajando"); _exit(0);
    }
    waitpid(h, NULL, 0); return 0;
}
/* el permiso que espera, sin repetir los vencidos: "" si no hay ninguno a la vista */
static void permiso_id(char *o, size_t n) {
    leer_espera(o, n); if (!o[0]) return;
    if (!strncmp(o, "mcp:", 4)) { char p[96]; if (id_mcp_valido(o + 4)) snprintf(p, sizeof p, DIR_PEND "/%s.pedido", o + 4); else p[0] = 0; if (!p[0] || access(p, F_OK)) { o[0] = 0; return; } }
    if (!proceso_vivo("octo-shell-gui", NULL)) o[0] = 0;
}
/* eventos desde N; si no hay, espera hasta 20 s (esto corre en un proceso aparte). También avisa si aparece o se va un permiso: la charla es la única ventana donde se contesta (pedido de Nicolás, 30/12).
   El archivo se lee solo si cambió: mirarlo entero 4 veces por segundo gastaba procesador en las charlas largas. */
static void ia_eventos(buf_t *b, long desde, const char *visto) {
    long n = 0; off_t tam = -1; char *t = NULL, id[40];
    for (int vuelta = 0; ; vuelta++) {
        struct stat st; off_t ya = stat(IA_EV, &st) ? 0 : st.st_size;
        if (ya != tam) { free(t); t = leer_archivo(IA_EV, 8u << 20); tam = ya; n = 0; for (char *c = t; c && *c; c++) n += *c == '\n'; }
        if (desde > n) desde = 0;                                   /* el archivo empezó de nuevo (se reinició el panel) */
        permiso_id(id, sizeof id);
        if (n > desde || vuelta >= 80 || (visto && strcmp(visto, id))) {
            bput(b, "{\"eventos\":["); long i = 0, puestos = 0; char *l = t;
            while (l && *l) {
                char *f = strchr(l, '\n'); if (!f) break; *f = 0;
                if (i >= desde && puestos < 500 && l[0] == '{' && l[1]) { bput(b, "%s{\"n\":%ld,%s", puestos ? "," : "", i, l + 1); puestos++; }
                i++; l = f + 1;
            }
            bput(b, "],\"total\":%ld,\"ocupado\":%s", n, ia_ocupado() ? "true" : "false");
            if (visto) { buf_t q = {0}; if (id[0]) { api_pending(&q); bput(b, ",\"permiso\":%.*s", (int)(q.n - 12), q.s + 11); free(q.s); } else bput(b, ",\"permiso\":null"); }
            bput(b, "}"); free(t); return;
        }
        usleep(250000);
    }
}
static void cuenta_prog(const char *n, const char *d, int v, void *u) { (void)n; (void)d; (void)v; ++*(int *)u; }
/* con qué se adapta el pulpo: el cerebro de este equipo, el color elegido, el tamaño de la máquina y cuántas cosas aprendió (recetas y programas) */
static void ia_pulpo(buf_t *b) {
    static const char *K[] = {"estado", "modelo", "motivo", "donde", "nivel", "escribe"}; char l[700], v[6][300] = {{0}}, a[16]; FILE *f = fopen("/run/octopus/ia-local.txt", "r");
    while (f && fgets(l, sizeof l, f)) { char *i = strchr(l, '='); if (!i) continue; *i++ = 0; i[strcspn(i, "\r\n")] = 0; for (int k = 0; k < 6; k++) if (!strcmp(l, K[k])) snprintf(v[k], sizeof v[k], "%s", i); }
    if (f) fclose(f);
    bput(b, ",\"local\":{"); for (int k = 0; k < 4; k++) { bput(b, "%s\"%s\":", k ? "," : "", K[k]); bstr(b, v[k]); } bput(b, ",\"nivel\":%d,\"escribe\":%.1f}", atoi(v[4]), atof(v[5]));
    leer_linea("/run/octopus/acento", a, sizeof a); int hex = strlen(a) == 7 && a[0] == '#'; for (int i = 1; i < 7 && hex; i++) hex = isxdigit((unsigned char)a[i]) != 0; if (hex) bput(b, ",\"acento\":\"%s\"", a);
    int n = 0; biblioteca_listar(cuenta_prog, &n); char p[200]; ruta_datos(p, sizeof p, "recetas"); DIR *d = opendir(p); struct dirent *e; while (d && (e = readdir(d))) n += e->d_name[0] != '.'; if (d) closedir(d);
    long ram = sysconf(_SC_PHYS_PAGES) / 256 * (sysconf(_SC_PAGESIZE) / 4096); bput(b, ",\"aprendido\":%d,\"ram\":%ld", n, ram);
}
static void ia_estado(buf_t *b) {
    int rc = 0; char *c = agente("estado", NULL, NULL, &rc), *pr = agente("programas-json", NULL, NULL, &rc), v[80];
    leer_linea("/etc/octopus/version", v, sizeof v);
    if (c) c[strcspn(c, "\n")] = 0;
    bput(b, "{\"cerebro\":"); bstr(b, !c ? "sin IA" : !strncmp(c, "IA de la HP", 11) ? "IA de la HP" : !strncmp(c, "IA local", 8) ? "IA local" : !strncmp(c, "IA externa", 10) ? "IA externa" : "sin IA");
    bput(b, ",\"version\":"); bstr(b, v[0] ? v : "?"); { char po[16]; leer_linea("/run/octopus/potencia", po, sizeof po); if (!strcmp(po, "alta") || !strcmp(po, "liviana")) bput(b, ",\"potencia\":\"%s\"", po); }
    { char tr[200], p[200]; ruta_datos(p, sizeof p, "trabajo.txt"); leer_linea(p, tr, sizeof tr);      /* quedó un trabajo a medias: la pantalla ofrece seguirlo */
      if (tr[0] && !ia_ocupado() && access(IA_DIR "/espera", F_OK)) { bput(b, ",\"trabajo\":"); bstr(b, tr); } }
    if (en_privado()) bput(b, ",\"privado\":true");
    ia_pulpo(b); bput(b, ",\"programas\":%s}", pr && pr[0] == '[' ? pr : "[]");
    free(c); free(pr);
}

/* lo que lleva una clave no queda en los eventos ni en el registro */
static const char *sin_clave(const char *t) {
    static const char *C[] = {"hp clave ", "clave ", "ia clave ", NULL}; static char o[40];
    for (int i = 0; C[i]; i++) if (!strncasecmp(t, C[i], strlen(C[i]))) { snprintf(o, sizeof o, "%s••••", C[i]); return o; }
    return t;
}

/* ---------- HTTP ---------- */
#define CSP_PANEL "default-src 'none'; script-src 'self'; style-src 'self'; img-src 'self' data:; connect-src 'self'; frame-src 'self'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'"
/* ventana de un programa: página que escribió la IA. sandbox = origen propio opaco: no ve la pantalla, el token ni internet */
#define CSP_VENTANA "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; img-src data:; font-src data:; media-src data:; form-action 'none'; base-uri 'none'; frame-ancestors 'self'; sandbox allow-scripts"
typedef struct { char metodo[8], ruta[600], host[128], origen[160], tok[160], tipo[96], sitio[32]; long largo; char *cuerpo; } ped_t;
static void enviar_csp(int c, int cod, const char *tipo, const char *cuerpo, size_t n, const char *csp, const char *marco) {
    const char *txt = cod == 200 ? "OK" : cod == 202 ? "Accepted" : cod == 400 ? "Bad Request" : cod == 401 ? "Unauthorized" : cod == 403 ? "Forbidden" :
                      cod == 404 ? "Not Found" : cod == 405 ? "Method Not Allowed" : cod == 413 ? "Payload Too Large" : cod == 415 ? "Unsupported Media Type" :
                      cod == 409 ? "Conflict" : cod == 429 ? "Too Many Requests" : cod == 503 ? "Service Unavailable" : "Error";
    char cab[1200]; int k = snprintf(cab, sizeof cab,
        "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nConnection: close\r\nCache-Control: no-store\r\n"
        "X-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer\r\nX-Frame-Options: %s\r\nCross-Origin-Resource-Policy: same-origin\r\n"
        "Content-Security-Policy: %s\r\n\r\n",
        cod, txt, tipo, n, marco, csp);
    if (write(c, cab, k) < 0) return;
    for (size_t e = 0; e < n; ) { ssize_t w = write(c, cuerpo + e, n - e); if (w <= 0) break; e += w; }
}
static void enviar(int c, int cod, const char *tipo, const char *cuerpo, size_t n) { enviar_csp(c, cod, tipo, cuerpo, n, CSP_PANEL, "DENY"); }
static void error_json(int c, int cod, const char *codigo, const char *msg) {
    buf_t b = {0}; bput(&b, "{\"error\":{\"code\":"); bstr(&b, codigo); bput(&b, ",\"message\":"); bstr(&b, msg); bput(&b, "}}");
    enviar(c, cod, "application/json; charset=utf-8", b.s, b.n); free(b.s);
}
static void ok_json(int c, int cod, buf_t *b) { enviar(c, cod, "application/json; charset=utf-8", b->s, b->n); free(b->s); }

static void archivo(int c, const char *ruta) {
    const char *r = !strcmp(ruta, "/") ? "index.html" : ruta + 1;
    const char *n = !strncmp(r, "iconos/", 7) ? r + 7 : r;
    int ok = n[0] && isalnum((unsigned char)n[0]) && strlen(r) < 80;
    for (const char *p = n; *p && ok; p++) ok = isalnum((unsigned char)*p) || *p == '-' || *p == '_' || *p == '.';
    if (!ok || strstr(r, "..")) { error_json(c, 404, "NOT_FOUND", "No existe"); return; }
    const char *x = strrchr(n, '.'), *tipo = NULL;
    if (x && !strcmp(x, ".html")) tipo = "text/html; charset=utf-8"; else if (x && !strcmp(x, ".css")) tipo = "text/css; charset=utf-8";
    else if (x && !strcmp(x, ".js")) tipo = "text/javascript; charset=utf-8"; else if (x && !strcmp(x, ".svg")) tipo = "image/svg+xml";
    else if (x && !strcmp(x, ".png")) tipo = "image/png"; else if (x && !strcmp(x, ".webp")) tipo = "image/webp";
    if (!tipo) { error_json(c, 404, "NOT_FOUND", "No existe"); return; }
    char p[700]; snprintf(p, sizeof p, "%s/%s", www, r);
    int fd = open(p, O_RDONLY | O_NOFOLLOW); struct stat st;
    if (fd < 0 || fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_size > (1 << 20)) { if (fd >= 0) close(fd); error_json(c, 404, "NOT_FOUND", "No existe"); return; }
    char *d = malloc((size_t)st.st_size + 1); ssize_t k = read(fd, d, (size_t)st.st_size); close(fd);
    if (k == st.st_size) enviar(c, 200, tipo, d, (size_t)k); else error_json(c, 500, "ERROR", "No pude leer");
    free(d);
}
/* la ventana propia de un programa, con el puente octopus.usar() (postMessage a la pantalla que la contiene) */
static void ventana_programa(int c, const char *nom) {
    static const char PUENTE[] = "<script>window.octopus={usar:function(d){return new Promise(function(ok){var id=Math.random().toString(36).slice(2);"
        "function f(e){if(e.source===parent&&e.data&&e.data.id===id){removeEventListener(\"message\",f);ok({ok:!!e.data.ok,salida:String(e.data.salida||\"\")})}}"
        "addEventListener(\"message\",f);parent.postMessage({octopus:\"usar\",id:id,datos:(d||[]).map(String)},\"*\")})}};</script>";
    char p[300]; if (!programa_valido(nom) || !biblioteca_existe(nom)) { error_json(c, 404, "NOT_FOUND", "No existe"); return; }
    snprintf(p, sizeof p, "%s/biblioteca/%s/interfaz.html", persistente() ? "/data/octopus" : "/run/octopus", nom);
    char *h = leer_archivo(p, 200000); if (!h || !h[0] || !utf8_valido(h)) { free(h); error_json(c, 404, "NOT_FOUND", "No tiene ventana propia"); return; }
    static const char VIDRIO[] = "<style>:root{--f:transparent!important;--a:#b79bff!important;color-scheme:dark}html{min-height:100%;background:radial-gradient(700px 520px at 85% 80%,rgba(255,178,128,.45),transparent 65%),radial-gradient(900px 600px at 20% 35%,rgba(201,122,148,.32),transparent 65%),linear-gradient(#2b2350,#5a3f78 52%,#231d44) fixed}"
        "body{color:#fff;font-family:'Inter Variable','DejaVu Sans',system-ui,sans-serif}.c{background:rgba(27,20,48,.5);border:1px solid rgba(255,255,255,.24);box-shadow:none}.sub,label,.r,.d{color:rgba(255,255,255,.85)}.r{border-top-color:rgba(255,255,255,.18)}.r b{color:#fff}input,select{color:#fff;background:rgba(255,255,255,.12);border-color:rgba(255,255,255,.34)}select option{background:#2b2350;color:#fff}"
        "button{background:rgba(255,255,255,.18);color:#fff}button.p{color:#14101f}.mal{color:#ffb4ab}.t{color:rgba(255,255,255,.6)}</style>";
    char *cab = strstr(h, "--f:") && strstr(h, "--a:") ? strstr(h, "</head>") : NULL;      /* los que arma OCTOPUS con sus plantillas (bases.js); a los demás no se les toca el diseño */
    if (cab) { size_t a = (size_t)(cab - h), lv = sizeof VIDRIO - 1, lh = strlen(h); char *n = malloc(lh + lv + 1); if (n) { memcpy(n, h, a); memcpy(n + a, VIDRIO, lv); memcpy(n + a + lv, h + a, lh - a + 1); free(h); h = n; } }
    char *k = strcasestr(h, "<head"), *f = k ? strchr(k, '>') : NULL; size_t corte = f ? (size_t)(f + 1 - h) : 0, l = strlen(h), lp = sizeof PUENTE - 1;
    char *o = malloc(l + lp + 1); memcpy(o, h, corte); memcpy(o + corte, PUENTE, lp); memcpy(o + corte + lp, h + corte, l - corte);
    enviar_csp(c, 200, "text/html; charset=utf-8", o, l + lp, CSP_VENTANA, "SAMEORIGIN"); free(o); free(h);
}
static int token_ok(const char *t) {                 /* comparación en tiempo constante */
    size_t a = strlen(t), b = strlen(token); unsigned char r = a != b;
    for (size_t i = 0; i < b; i++) r |= (unsigned char)(i < a ? t[i] : 0) ^ (unsigned char)token[i];
    return !r && b >= 32;
}
static int host_ok(const char *h) { char a[64], b[64]; snprintf(a, sizeof a, "127.0.0.1:%d", puerto); snprintf(b, sizeof b, "localhost:%d", puerto); return !strcmp(h, a) || !strcmp(h, b); }
static int origen_ok(const char *o) { char a[80], b[80]; snprintf(a, sizeof a, "http://127.0.0.1:%d", puerto); snprintf(b, sizeof b, "http://localhost:%d", puerto); return !o[0] || !strcmp(o, a) || !strcmp(o, b); }

static void atender(int c, ped_t *q) {
    if (!host_ok(q->host)) { error_json(c, 403, "FORBIDDEN", "Host no permitido"); return; }
    if (!origen_ok(q->origen) || (q->sitio[0] && strcmp(q->sitio, "same-origin") && strcmp(q->sitio, "none"))) { error_json(c, 403, "FORBIDDEN", "Origen no permitido"); return; }
    char ruta[600]; snprintf(ruta, sizeof ruta, "%s", q->ruta); char *qs = strchr(ruta, '?'); if (qs) *qs++ = 0;
    if (strncmp(ruta, "/api/", 5)) {
        if (strcmp(q->metodo, "GET")) { error_json(c, 405, "METHOD", "Método no permitido"); return; }
        archivo(c, ruta); return;
    }
    if (!strncmp(ruta, "/api/ia/app/", 12) && !strcmp(q->metodo, "GET")) { ventana_programa(c, ruta + 12); return; }
    if (!q->tok[0]) { error_json(c, 401, "UNAUTHORIZED", "Falta el token"); return; }
    if (!token_ok(q->tok)) { error_json(c, 403, "FORBIDDEN", "Token inválido"); return; }
    int get = !strcmp(q->metodo, "GET"), post = !strcmp(q->metodo, "POST");
    cJSON *j = NULL;
    if (post) {
        if (strncasecmp(q->tipo, "application/json", 16)) { error_json(c, 415, "MEDIA_TYPE", "Se espera JSON"); return; }
        j = q->cuerpo ? cJSON_ParseWithLength(q->cuerpo, (size_t)q->largo) : NULL;
        if (!cJSON_IsObject(j)) { cJSON_Delete(j); error_json(c, 400, "BAD_JSON", "JSON inválido"); return; }
    }
    buf_t b = {0};
    if (get && !strcmp(ruta, "/api/system")) { api_system(&b); ok_json(c, 200, &b); }
    else if (get && !strcmp(ruta, "/api/mcp/status")) { api_mcp(&b); ok_json(c, 200, &b); }
    else if (get && !strcmp(ruta, "/api/activity")) {
        int lim = 20; if (qs && !strncmp(qs, "limit=", 6)) lim = atoi(qs + 6);
        if (lim < 1 || lim > 100) lim = 20;
        api_activity(&b, lim); ok_json(c, 200, &b);
    }
    else if (get && !strcmp(ruta, "/api/chat")) { long d = 0; if (qs && !strncmp(qs, "since=", 6)) d = strtol(qs + 6, NULL, 10); if (d < 0) d = 0; api_chat_get(&b, d); ok_json(c, 200, &b); }
    else if (get && !strcmp(ruta, "/api/permissions/pending")) { api_pending(&b); ok_json(c, 200, &b); }
    else if (get && !strcmp(ruta, "/api/permissions/code")) {                    /* el programa que se quiere guardar, entero, para leerlo antes de decidir */
        char id[40], p[120]; permiso_id(id, sizeof id);
        if (!strncmp(id, "mcp:", 4)) snprintf(p, sizeof p, DIR_PEND "/%s.codigo", id + 4); else snprintf(p, sizeof p, "/run/octopus/agente/%s", access("/run/octopus/agente/todo.txt", F_OK) ? "programa.py" : "todo.txt");
        char *t = id[0] ? leer_archivo(p, 1 << 18) : NULL;
        if (t && t[0] && utf8_valido(t)) { bput(&b, "{\"codigo\":"); bstr(&b, t); bput(&b, "}"); ok_json(c, 200, &b); } else error_json(c, 404, "NOT_FOUND", "Ese pedido no trae programa o ya venció");
        free(t);
    }
    else if (post && !strcmp(ruta, "/api/chat")) {
        const char *m = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "message"));
        if (!m || !m[0]) error_json(c, 400, "BAD_REQUEST", "Mensaje vacío");
        else if (strlen(m) > MAX_MENSAJE) error_json(c, 413, "TOO_LARGE", "Mensaje demasiado largo");
        else if (!utf8_valido(m)) error_json(c, 400, "BAD_REQUEST", "Texto inválido");
        else if (!proceso_vivo("octo-shell-gui", NULL)) error_json(c, 503, "UNAVAILABLE", "El asistente no está corriendo");
        else { int r = dejar_mensaje(m); if (r == -2) error_json(c, 429, "BUSY", "Esperá a que termine lo anterior"); else if (r) error_json(c, 503, "UNAVAILABLE", "No pude pasarle el mensaje al asistente"); else { bput(&b, "{\"ok\":true}"); ok_json(c, 202, &b); } }
    }
    else if (post && !strcmp(ruta, "/api/permissions/decision")) {
        const char *id = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "id"));
        const char *dec = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "decision"));
        char esp[40]; leer_espera(esp, sizeof esp);
        const char *txt = dec && !strcmp(dec, "allow") ? "si" : dec && !strcmp(dec, "deny") ? "no" : dec && !strcmp(dec, "show_code") ? "ver codigo" : NULL;
        if (!id || !txt) error_json(c, 400, "BAD_REQUEST", "Decisión inválida");
        else if (!esp[0] || strcmp(id, esp)) error_json(c, 409, "EXPIRED", "Ese pedido ya no está pendiente");   /* nunca contestar otro pedido */
        else if (dejar_mensaje(txt)) error_json(c, 503, "UNAVAILABLE", "No pude pasar la decisión");
        else {
            if (strcmp(txt, "ver codigo")) { FILE *f = fopen(PANEL "/espera", "w"); if (f) fclose(f); }   /* un solo clic por pedido */
            registrar("panel", "decision", txt); bput(&b, "{\"ok\":true}"); ok_json(c, 202, &b);
        }
    }
    else if (get && !strcmp(ruta, "/api/programas")) {
        int rc = 0; char *r = agente("programas-json", NULL, NULL, &rc);
        if (r && !rc) { bput(&b, "{\"programas\":%s}", r); ok_json(c, 200, &b); } else error_json(c, 503, "UNAVAILABLE", "No pude leer los programas");
        free(r);
    }
    else if (post && !strcmp(ruta, "/api/programas")) {
        const char *ac = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "accion")), *no = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "nombre"));
        cJSON *da = cJSON_GetObjectItemCaseSensitive(j, "datos"), *x; int mal = 0;
        cJSON_ArrayForEach(x, da) if (!cJSON_IsString(x) || strlen(x->valuestring) > 12000 || !utf8_valido(x->valuestring)) mal = 1;
        int corre = ac && !strcmp(ac, "correr");
        if (!ac || !programa_valido(no) || mal || (corre && !cJSON_IsObject(da)) || (!corre && strcmp(ac, "codigo") && strcmp(ac, "anterior") && strcmp(ac, "borrar"))) error_json(c, 400, "BAD_REQUEST", "Pedido inválido");
        else {
            char *d = corre ? cJSON_PrintUnformatted(da) : NULL; int rc = 0; char *r = agente(corre ? "ventana" : ac, no, d, &rc); free(d);
            if (!corre) registrar("panel", ac, no);
            bput(&b, "{\"ok\":%s,\"texto\":", rc ? "false" : "true"); bstr(&b, r && utf8_valido(r) ? r : "El programa devolvió texto que no se puede mostrar."); bput(&b, "}"); ok_json(c, 200, &b); free(r);
        }
    }
    else if (get && !strcmp(ruta, "/api/ia/eventos")) { long d = 0; if (qs && !strncmp(qs, "desde=", 6)) d = strtol(qs + 6, NULL, 10); if (d < 0) d = 0;
        char vi[40] = ""; const char *pv = qs ? strstr(qs, "&permiso=") : NULL; if (pv) { snprintf(vi, sizeof vi, "%s", pv + 9); vi[strcspn(vi, "&")] = 0; }
        ia_eventos(&b, d, pv ? vi : NULL); ok_json(c, 200, &b); }
    else if (get && !strcmp(ruta, "/api/ia/estado")) { ia_estado(&b); ok_json(c, 200, &b); }
    else if (post && !strcmp(ruta, "/api/ia/frenar")) { int rc = 0; char *o = agente("frenar", NULL, NULL, &rc); free(o); registrar("panel", "ia_frenar", ""); bput(&b, "{\"ok\":true}"); ok_json(c, 200, &b); }
    else if (post && (!strcmp(ruta, "/api/ia/orden") || !strcmp(ruta, "/api/ia/respuesta"))) {
        const char *t = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "texto")); int orden = ruta[8] == 'o';
        while (t && *t == ' ') t++;
        if (!t || !t[0]) error_json(c, 400, "BAD_REQUEST", "Texto vacío");
        else if (strlen(t) > 12000 || !utf8_valido(t)) error_json(c, 413, "TOO_LARGE", "Texto demasiado largo o inválido");
        else if (ia_ocupado()) error_json(c, 409, "BUSY", "Estoy trabajando: tu mensaje queda esperando.");
        else {
            mkdir(IA_DIR, 0700);
            if (orden) { unlink(IA_DIR "/espera"); ia_evento("inicio", sin_clave(t)); } else ia_evento("respondido", t);
            registrar("panel", orden ? "ia_orden" : "ia_respuesta", sin_clave(t));
            if (ia_lanzar(orden ? "decir" : "responder", t)) error_json(c, 503, "UNAVAILABLE", "No pude lanzar la IA");
            else { bput(&b, "{\"ok\":true}"); ok_json(c, 200, &b); }
        }
    }
    else if (get && !strcmp(ruta, "/api/brazos")) {                               /* lo escribe octo_brazos.py */
        int mi = open("/run/octopus/brazos-mira", O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600); if (mi >= 0) { futimens(mi, NULL); close(mi); }      /* con la pantalla abierta, el servicio mira también el disco con Windows */
        char *s = NULL; size_t n = 0; FILE *f = fopen("/run/octopus/brazos.json", "r"); if (f) { s = malloc(65536); n = s ? fread(s, 1, 65535, f) : 0; fclose(f); if (s) s[n] = 0; }
        if (n && s[0] == '{') { bput(&b, "%s", s); ok_json(c, 200, &b); } else error_json(c, 503, "UNAVAILABLE", "Todavía estoy mirando los pendrives");
        free(s);
    }
    else if (post && !strcmp(ruta, "/api/brazos")) {                              /* pedidos del dueño: se arma de nuevo, solo con lo esperado */
        const char *a = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "accion")), *d = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "disco")), *id = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "id")); cJSON *n = cJSON_GetObjectItemCaseSensitive(j, "brazo");
        static const char *A[] = {"cargar", "no", "primero", "sacar", "pausar", "seguir", "cerebro", "windows", "preparar", "preparar-terminar", "entendido", "avisar", "vaciar"}; int ok = 0; for (int i = 0; a && i < 13; i++) ok |= !strcmp(a, A[i]);
        d = d ? d : ""; id = id ? id : ""; if (strlen(d) > 40 || strlen(id) > 40) ok = 0;
        for (const char *p = d; *p; p++) if (!isalnum((unsigned char)*p) && !strchr("._-", *p)) ok = 0;
        for (const char *p = id; *p; p++) if (!isalnum((unsigned char)*p) && *p != '-') ok = 0;
        if (!ok) error_json(c, 400, "BAD_REQUEST", "Pedido inválido");
        else {
            static int cual; char p1[120], p2[120]; mkdir("/run/octopus/brazos-pedidos", 0700); snprintf(p2, sizeof p2, "/run/octopus/brazos-pedidos/%ld-%05d", (long)time(NULL), ++cual); snprintf(p1, sizeof p1, "/run/octopus/brazos-pedido.n"); FILE *f = fopen(p1, "w");
            if (f) { fprintf(f, "{\"accion\":\"%s\",\"disco\":\"%s\",\"id\":\"%s\",\"brazo\":%d}", a, d, id, cJSON_IsNumber(n) ? n->valueint : 0); fclose(f); }
            if (!f || rename(p1, p2)) error_json(c, 503, "UNAVAILABLE", "No pude pasar el pedido"); else { registrar("panel", "brazos", a); bput(&b, "{\"ok\":true}"); ok_json(c, 200, &b); }
        }
    }
    else if (get && !strcmp(ruta, "/api/ia/archivos")) {
        int rc = 0; char *r = agente("archivos-json", NULL, NULL, &rc); bput(&b, "{\"archivos\":%s}", r && !rc && r[0] == '[' && utf8_valido(r) ? r : "[]"); ok_json(c, 200, &b); free(r);
    }
    else if (post && !strcmp(ruta, "/api/ia/app/usar")) {          /* los datos van en el orden de los casilleros; acá no se puede pedir un archivo */
        const char *no = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "nombre")); cJSON *da = cJSON_GetObjectItemCaseSensitive(j, "datos"), *x; char p[300], t[13000]; int n = 0, mal = 0;
        size_t l = (size_t)snprintf(t, sizeof t, "%s ", programa_valido(no) ? no : ""); snprintf(p, sizeof p, "%s/biblioteca/%s/interfaz.html", persistente() ? "/data/octopus" : "/run/octopus", programa_valido(no) ? no : "-");
        cJSON_ArrayForEach(x, da) {
            if (n >= 20) break;
            if (!cJSON_IsString(x) || strlen(x->valuestring) > 6000 || l + strlen(x->valuestring) + 8 > sizeof t || !utf8_valido(x->valuestring)) { mal = 1; break; }
            if (n++) l += (size_t)snprintf(t + l, sizeof t - l, "; ");
            for (const char *s = x->valuestring; *s; s++) t[l++] = *s == ';' ? ',' : (unsigned char)*s < 32 ? ' ' : *s;
            t[l] = 0;
        }
        if (!programa_valido(no) || mal) error_json(c, 400, "BAD_REQUEST", "Pedido inválido");
        else if (access(p, F_OK)) error_json(c, 404, "NOT_FOUND", "No tiene ventana propia");
        else {
            int rc = 0; char *r = agente("usar", t, NULL, &rc); if (r && strlen(r) > 8000) { size_t z = 8000; while (z && ((unsigned char)r[z] & 0xC0) == 0x80) z--; r[z] = 0; }
            bput(&b, "{\"ok\":%s,\"salida\":", rc ? "false" : "true"); bstr(&b, r && utf8_valido(r) ? r : "El programa devolvió texto que no se puede mostrar."); bput(&b, "}"); ok_json(c, 200, &b); free(r);
        }
    }
    else if (post && (!strcmp(ruta, "/api/ia/app/datos") || !strcmp(ruta, "/api/ia/app/excel"))) {      /* programas base: cada uno guarda y lee solo LO SUYO; el Excel ya lo aprobó el dueño en la pantalla */
        const char *no = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "nombre")), *da = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "datos")), *rz = persistente() ? "/data/octopus" : "/run/octopus"; char p[300];
        snprintf(p, sizeof p, "%s/biblioteca/%s/ficha.json", rz, programa_valido(no) ? no : "-");
        if (!programa_valido(no) || (da && !utf8_valido(da))) error_json(c, 400, "BAD_REQUEST", "Pedido inválido");
        else if (access(p, F_OK)) error_json(c, 404, "NOT_FOUND", "No es un programa base");
        else if (ruta[12] == 'e') {
            char tmp[] = "/run/octopus/excel-XXXXXX", o[700] = "", *sl; const char *cs2 = getenv("OCTO_PROGRAMAS"); int f = mkstemp(tmp), rc = 1; if (f >= 0) close(f);
            if (da && f >= 0 && !escribir_archivo(tmp, da)) { const char *a[] = {"excel", rz, tmp, cs2 && cs2[0] ? cs2 : "/home/persona/Programas", NULL}; rc = saber(o, sizeof o, a); }
            if (f >= 0) unlink(tmp);
            sl = rc ? NULL : strrchr(o, '/'); registrar("panel", rc ? "excel_fallo" : "excel", o); bput(&b, "{\"ok\":%s,\"salida\":", rc ? "false" : "true"); bstr(&b, sl ? sl + 1 : o); bput(&b, "}"); ok_json(c, 200, &b);
        } else {
            snprintf(p, sizeof p, "%s/biblioteca/%s/datos.json", rz, no);
            if (da) { int mal = escribir_archivo(p, da); bput(&b, "{\"ok\":%s}", mal ? "false" : "true"); ok_json(c, 200, &b); }
            else { char *d = leer_archivo(p, 8000000); bput(&b, "{\"ok\":true,\"salida\":"); bstr(&b, d ? d : ""); bput(&b, "}"); ok_json(c, 200, &b); free(d); }
        }
    }
    else if (get && !strcmp(ruta, "/api/puerta")) { api_puerta(&b, NULL, 1); ok_json(c, 200, &b); }
    else if (post && !strcmp(ruta, "/api/puerta")) {
        const char *a = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "accion"));
        if (!a || (strcmp(a, "prender") && strcmp(a, "apagar") && strcmp(a, "vincular") && strcmp(a, "olvidar"))) error_json(c, 400, "BAD_REQUEST", "Pedido inválido");
        else { int rc = 1; char *r = puerta(a, &rc); registrar("panel", "puerta", a); api_puerta(&b, r, !rc); ok_json(c, 200, &b); free(r); }
    }
    else if (post && !strcmp(ruta, "/api/apps/launch")) {
        const char *a = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "app"));
        if (!a || abrir(a)) error_json(c, 400, "BAD_REQUEST", "Esa aplicación no está disponible");
        else { registrar("panel", "abrir", a); bput(&b, "{\"ok\":true}"); ok_json(c, 202, &b); }
    }
    else if (!get && !post) error_json(c, 405, "METHOD", "Método no permitido");
    else error_json(c, 404, "NOT_FOUND", "No existe");
    cJSON_Delete(j);
}

static void cabecera(const char *cab, const char *nombre, char *o, size_t n) {
    o[0] = 0; size_t k = strlen(nombre);
    for (const char *l = strstr(cab, "\r\n"); l && l[2]; l = strstr(l + 2, "\r\n")) {
        const char *p = l + 2;
        if (!strncasecmp(p, nombre, k) && p[k] == ':') { p += k + 1; while (*p == ' ') p++; size_t m = strcspn(p, "\r\n"); snprintf(o, n, "%.*s", (int)m, p); return; }
    }
}
static void conexion(int c) {
    struct timeval tv = {3, 0}; setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    char *buf = malloc(MAX_CAB + MAX_CUERPO + 1); size_t n = 0; char *fin = NULL; buf[0] = 0;
    while (!(fin = strstr(buf, "\r\n\r\n")) && n < MAX_CAB) { ssize_t k = read(c, buf + n, MAX_CAB - n); if (k <= 0) break; n += k; buf[n] = 0; }
    if (!fin) { if (n >= MAX_CAB) error_json(c, 413, "TOO_LARGE", "Cabecera demasiado grande"); free(buf); return; }
    ped_t q = {0}; *fin = 0; char *cuerpo = fin + 4; size_t ya = n - (size_t)(cuerpo - buf);
    char ver[16] = "";
    if (sscanf(buf, "%7s %599s %15s", q.metodo, q.ruta, ver) != 3 || strncmp(ver, "HTTP/1.", 7)) { error_json(c, 400, "BAD_REQUEST", "Pedido inválido"); free(buf); return; }
    cabecera(buf, "Host", q.host, sizeof q.host); cabecera(buf, "Origin", q.origen, sizeof q.origen);
    cabecera(buf, "X-Octopus-Token", q.tok, sizeof q.tok); cabecera(buf, "Content-Type", q.tipo, sizeof q.tipo);
    cabecera(buf, "Sec-Fetch-Site", q.sitio, sizeof q.sitio);
    char cl[24]; cabecera(buf, "Content-Length", cl, sizeof cl); q.largo = cl[0] ? strtol(cl, NULL, 10) : 0;
    char te[24]; cabecera(buf, "Transfer-Encoding", te, sizeof te);
    if (te[0] || q.largo < 0) { error_json(c, 400, "BAD_REQUEST", "Pedido inválido"); free(buf); return; }
    if (q.largo > MAX_CUERPO) { error_json(c, 413, "TOO_LARGE", "Pedido demasiado grande"); free(buf); return; }
    if (q.largo) {
        memmove(buf + MAX_CAB, cuerpo, ya); cuerpo = buf + MAX_CAB;
        while ((long)ya < q.largo) { ssize_t k = read(c, cuerpo + ya, q.largo - ya); if (k <= 0) break; ya += k; }
        if ((long)ya < q.largo) { free(buf); return; }
        cuerpo[q.largo] = 0; q.cuerpo = cuerpo;
    }
    atender(c, &q);
    free(buf);
}

int main(void) {
    signal(SIGPIPE, SIG_IGN); signal(SIGCHLD, SIG_DFL);
    const char *t = getenv("OCTO_PANEL_TOKEN");
    if (!t || strlen(t) < 32 || strlen(t) >= sizeof token) { fprintf(stderr, "octo-panel: falta OCTO_PANEL_TOKEN (32 a 128 caracteres)\n"); return 2; }
    snprintf(token, sizeof token, "%s", t); unsetenv("OCTO_PANEL_TOKEN");
    if (getenv("OCTO_PANEL_PUERTO")) puerto = atoi(getenv("OCTO_PANEL_PUERTO"));
    if (getenv("OCTO_PANEL_WWW")) www = getenv("OCTO_PANEL_WWW");
    int s = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0), uno = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &uno, sizeof uno);
    struct sockaddr_in a = {0}; a.sin_family = AF_INET; a.sin_port = htons((uint16_t)puerto); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (s < 0 || bind(s, (struct sockaddr *)&a, sizeof a) || listen(s, 16)) { perror("octo-panel"); return 1; }
    mkdir("/run/octopus", 0755); mkdir(PANEL, 0700); mkdir(PANEL "/entrada", 0700);
    mkdir(IA_DIR, 0700); unlink(IA_EV); unlink(IA_DIR "/espera"); unlink(IA_DIR "/trabajando");
    char d[40]; snprintf(d, sizeof d, "127.0.0.1:%d", puerto); registrar("panel", "servir", d);
    int hijos = 0;
    for (;;) {
        int c = accept4(s, NULL, NULL, SOCK_CLOEXEC);
        if (c < 0) { if (errno != EINTR) usleep(100000); continue; }
        while (waitpid(-1, NULL, WNOHANG) > 0) hijos--;
        char v[32] = ""; ssize_t k = recv(c, v, sizeof v - 1, MSG_PEEK);               /* correr un programa tarda: va aparte para no congelar la pantalla */
        if (k > 0 && (((!strncmp(v, "POST /api/programas ", 20) || !strncmp(v, "POST /api/ia/app/", 17)) && hijos < 4) || (!strncmp(v, "GET /api/ia/", 12) && hijos < 8))) {
            pid_t h = fork(); if (h == 0) { close(s); conexion(c); _exit(0); }
            if (h > 0) { hijos++; close(c); continue; }
        }
        conexion(c); close(c);
    }
}
