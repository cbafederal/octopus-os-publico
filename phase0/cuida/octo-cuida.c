/* octo-cuida: OCTOPUS se controla y se repara solo. Sin internet, sin cerebro y sin preguntar cuando el arreglo es seguro.
 *   octo-cuida servicio   root, lo levanta octo-init desde /mnt/base (la copia sana y de solo lectura del sistema): aunque se rompa lo instalado, él anda
 *   octo-cuida aceptar    lo que el dueño cambió con sudo (octo-admin correr) queda anotado como suyo y no se repone. Con un sudo abierto no se toca ningún archivo
 *   octo-cuida una        una pasada, y dice qué encontró
 *   octo-cuida lista      qué reparó   ·   octo-cuida barra   lo mismo para la barra (JSON de waybar)
 * Cada arreglo se comprueba; si no quedó, se dice. Nunca pisa lo que cambió el dueño: un archivo de un paquete solo se repone si no coincide con lo que apk instaló.
 * Autor: Nicolás Bergese. */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pwd.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/sysmacros.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "../agent/cJSON.h"
#define BASE "/mnt/base"
#define LOG "/run/octopus/reparaciones.txt"
#define LOGD "/data/octopus/reparaciones.txt"
static int hechas, falladas, hablar;

static double ahora(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
/* qué parte de la pantalla toca: octo-luces lleva la luz ahí */
static void luz(int ok, const char *m) {
    static const char *L[][2] = {{"Wi-Fi", "wifi"}, {"conexión a la red", "wifi"}, {"internet", "wifi"}, {"reloj", "reloj"}, {"zona horaria", "reloj"}, {"octo-volumen", "reloj"}, {"/foot", "icono4"}, {"firefox", "icono2"}, {"octo-web", "icono2"}, {"octo-archivos", "icono3"}, {"buscador", "icono3"}, {"octo-agent", "icono0"}, {"pantallas", "icono0"}, {"octopus/panel", "icono0"}, {"barra", "barra"}, {"escritorio", "barra"}, {"guard", "guardar"}, {".json", "guardar"}, {".txt", "guardar"}, {NULL, NULL}};
    const char *d = "adentro"; for (int i = 0; L[i][0]; i++) if (strstr(m, L[i][0])) { d = L[i][1]; break; }
    int f = open("/run/octopus/luz", O_WRONLY | O_CREAT | O_CLOEXEC, 0644); if (f >= 0) { char b[60]; int n = snprintf(b, sizeof b, "%s\t%-10s\n", ok ? "ok" : "no", d); if (write(f, b, (size_t)n) < 0) {} close(f); }
}
static void anotar(int ok, const char *f, ...) {
    char m[600], h[40]; va_list a; va_start(a, f); vsnprintf(m, sizeof m, f, a); va_end(a);
    /* una reparación que se repite no es una reparación: a la tercera igual en 10 minutos se dice así, y se calla media hora */
    static struct { char m[600]; int n; double t, calla; } R[16]; static unsigned sig;
    if (ok) {
        unsigned i = 0; while (i < 16 && strcmp(R[i].m, m)) i++;
        if (i == 16) { i = sig++ % 16; snprintf(R[i].m, sizeof R[i].m, "%s", m); R[i].n = 0; R[i].t = ahora(); R[i].calla = 0; }
        if (ahora() < R[i].calla) return;
        if (R[i].calla || ahora() - R[i].t > 600) { R[i].n = 0; R[i].t = ahora(); R[i].calla = 0; }
        if (++R[i].n >= 3) { R[i].calla = ahora() + 1800; ok = 0; char x[600]; snprintf(x, sizeof x, "Esto se vuelve a romper cada vez que lo arreglo, así que no está reparado: %.440s", m); snprintf(m, sizeof m, "%s", x); }
    }
    time_t t = time(0); strftime(h, sizeof h, "%Y-%m-%d %H:%M", localtime(&t)); ok ? hechas++ : falladas++;
    const char *d[] = {LOG, access("/data/octopus", F_OK) ? NULL : LOGD};
    for (int i = 0; i < 2; i++) { FILE *g = d[i] ? fopen(d[i], "a") : NULL; if (g) { fprintf(g, "%s\t%s\t%.0f\t%s\n", h, ok ? "ok" : "no", ahora(), m); fclose(g); chmod(d[i], 0644); } }
    luz(ok, m);
    if (hablar) { printf("%s %s\n", ok ? "✓" : "✗", m); fflush(stdout); }
}
static char *leer(const char *p, size_t *n, size_t tope) {
    int fd = open(p, O_RDONLY | O_CLOEXEC); struct stat s; if (n) *n = 0;
    if (fd < 0) return NULL;
    if (fstat(fd, &s) || !S_ISREG(s.st_mode) || (size_t)s.st_size > tope) { close(fd); return NULL; }
    char *b = malloc((size_t)s.st_size + 1); size_t l = 0; ssize_t r;
    while (b && l < (size_t)s.st_size && (r = read(fd, b + l, (size_t)s.st_size - l)) > 0) l += (size_t)r;
    close(fd); if (b) b[l] = 0;
    if (n) *n = l;
    return b;
}

/* ---------- procesos ---------- */
struct serv { const char *nom, *busca, *cmd; int desde, visto, caidas; double prox, primera; };
static struct serv SERV[] = {
    {"el detector de lo que enchufás", "udevd --daemon", "/sbin/udevd --daemon", 0, 0, 0, 0, 0},
    {"el mensajero interno", "dbus-daemon --system", "rm -f /run/dbus/dbus.pid /run/dbus/pid; dbus-daemon --system", 0, 0, 0, 0, 0},
    {"la conexión a la red", "octo-net daemon", "exec /octopus/bin/octo-net daemon", 0, 0, 0, 0, 0},
    {"el Wi-Fi", "/usr/libexec/iwd", "exec /usr/libexec/iwd", 0, 0, 0, 0, 0},
    {"la puerta para otras IA", "octo-mcp servir", "exec /octopus/bin/octo-mcp servir", 0, 0, 0, 0, 0},
    {"el buscador de archivos", "octo-archivos servicio", "exec /octopus/bin/octo-archivos servicio", 0, 0, 0, 0, 0},
    {"los brazos", "octo_brazos.py servicio", "exec /octopus/bin/octo-brazos servicio", 60, 0, 0, 0, 0},
    {NULL, NULL, NULL, 0, 0, 0, 0, 0}};
/* pid del primero cuyo comando contiene busca (0 = no está). Uno congelado (T) se descongela. */
static int solo_t;                                               /* 1 = buscar nada más que los congelados */
static int proceso(const char *busca, int *congelado) {
    DIR *d = opendir("/proc"); struct dirent *e; int r = 0;
    while (d && !r && (e = readdir(d))) {
        int pid = atoi(e->d_name); if (pid <= 1 || pid == getpid()) continue;
        char p[64], b[600]; snprintf(p, sizeof p, "/proc/%d/cmdline", pid); int fd = open(p, O_RDONLY | O_CLOEXEC); if (fd < 0) continue;
        ssize_t l = read(fd, b, sizeof b - 1); close(fd); if (l <= 0) continue;
        for (ssize_t i = 0; i < l; i++) if (!b[i]) b[i] = ' ';
        b[l] = 0; if (!strstr(b, busca) || !strncmp(b, "/bin/sh -c", 10) || !strncmp(b, "sh -c", 5)) continue;
        snprintf(p, sizeof p, "/proc/%d/stat", pid); char *s = leer(p, NULL, 1 << 16), est = '?';
        if (!s && (fd = open(p, O_RDONLY | O_CLOEXEC)) >= 0) { l = read(fd, b, sizeof b - 1); close(fd); if (l > 0) { b[l] = 0; s = strdup(b); } }
        char *q = s ? strrchr(s, ')') : NULL; if (q && q[1]) est = q[2];
        if (!s || !q) { snprintf(p, sizeof p, "/proc/%d/stat", pid); FILE *f = fopen(p, "r"); if (f) { if (fgets(b, sizeof b, f) && (q = strrchr(b, ')'))) est = q[2]; fclose(f); } }
        free(s); if (est == 'Z' || est == 'X') continue;
        if (solo_t && est != 'T') continue;
        if (est == 'T' && congelado) *congelado = 1;
        r = pid;
    }
    if (d) closedir(d);
    return r;
}
static void lanzar(const char *cmd) {
    pid_t h = fork(); if (h) { if (h > 0) waitpid(h, NULL, 0); return; }
    setsid(); if (fork()) _exit(0);
    int n = open("/dev/null", O_RDWR), g = open("/run/octopus/cuida-servicios.log", O_WRONLY | O_CREAT | O_APPEND, 0644); dup2(n, 0); dup2(g < 0 ? n : g, 1); dup2(g < 0 ? n : g, 2);
    for (int i = 3; i < 64; i++) close(i);
    execl(access("/bin/sh", X_OK) ? BASE "/bin/sh" : "/bin/sh", "sh", "-c", cmd, (char *)0); _exit(127);
}
static double callado;                                                 /* hasta cuándo no contar que se reabre algo que cerré yo (al revisar el pendrive) */
static void servicios(void) {
    for (struct serv *s = SERV; s->nom; s++) {
        int c = 0, pid = proceso(s->busca, &c); double t = ahora();
        if (pid && c) { kill(pid, SIGCONT); anotar(1, "Se había congelado %s. Ya está andando de nuevo.", s->nom); continue; }
        if (pid) { s->visto = 1; if (s->caidas && t - s->primera > 600) s->caidas = 0; continue; }
        if (!s->visto && t < 90 + s->desde) continue;
        if (t < s->prox) continue;
        if (!s->caidas++) s->primera = t;
        lanzar(s->cmd); int ok = 0; for (int i = 0; i < 20 && !(ok = proceso(s->busca, NULL) > 0); i++) usleep(300000);
        if (ok) { sleep(1); ok = proceso(s->busca, NULL) > 0; }
        if (ok) { s->visto = 1; if (t < callado) { s->caidas = 0; continue; } anotar(1, "Se había caído %s. Ya está andando de nuevo.", s->nom); s->prox = s->caidas >= 5 ? t + 300 : 0; }
        else { s->prox = t + (s->caidas >= 3 ? 300 : 10); if (s->caidas == 3) anotar(0, "No pude levantar %s. Sigo probando cada 5 minutos.", s->nom); }
    }
}
/* las pantallas: que el proceso exista no alcanza, tiene que contestar. Si no, se corta y octo-escritorio abre otro */
static int mem_baja(void) { FILE *f = fopen("/proc/meminfo", "r"); char k[64]; long v; int r = 0; while (f && fscanf(f, "%63s %ld kB", k, &v) == 2) if (!strcmp(k, "MemAvailable:")) { r = v < 250000; break; } if (f) fclose(f); return r; }
static int contesta(int seg, int puerto) {
    int s = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0), ok = 0; struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons((uint16_t)puerto), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    struct timeval t = {seg, 0}; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t); setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof t); char b[16];
    if (!connect(s, (struct sockaddr *)&a, sizeof a) && send(s, "GET / HTTP/1.0\r\n\r\n", 18, MSG_NOSIGNAL) == 18) ok = recv(s, b, sizeof b, 0) > 0;
    close(s); return ok;
}
static void pantallas(void) {
    static int mal, visto; int pid = proceso("octo-panel", NULL);
    int ocupado = !access("/run/octopus/bajando", F_OK) || mem_baja();      /* bajando los brazos, o con poca RAM libre: está lento, no caído. No lo mato: empeoraría */
    if (pid && contesta(ocupado ? 25 : 7, 7070)) { if (mal >= 2) anotar(1, "Las pantallas de OCTOPUS iban lentas y ya responden de nuevo."); mal = 0; visto = 1; return; }
    if (!visto || ocupado) { mal = 0; return; }                            /* mientras baja o falta memoria, nunca declara que se cayeron ni reinicia */
    if (++mal == 3 || mal == 8) { if (pid) kill(pid, SIGKILL); }
    if (mal == 14) anotar(0, "Las pantallas de OCTOPUS no contestan y no pude volver a abrirlas. Probá reiniciar.");
}

/* ---------- archivos del sistema: comparar con la copia sana ---------- */
static void sha1(const unsigned char *d, size_t n, unsigned char o[20]) {
    uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0}, w[80]; size_t t = ((n + 8) / 64 + 1) * 64;
    for (size_t k = 0; k < t; k += 64) {
        for (int i = 0; i < 16; i++) { w[i] = 0; for (int j = 0; j < 4; j++) { size_t p = k + (size_t)(i * 4 + j); unsigned c = p < n ? d[p] : p == n ? 0x80 : p >= t - 8 ? (unsigned)(((uint64_t)n * 8) >> (8 * (t - 1 - p))) & 255 : 0; w[i] = w[i] << 8 | c; } }
        for (int i = 16; i < 80; i++) { uint32_t x = w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16]; w[i] = x << 1 | x >> 31; }
        uint32_t a = h[0], b = h[1], c = h[2], e = h[3], f = h[4];
        for (int i = 0; i < 80; i++) {
            uint32_t g = i < 20 ? ((b & c) | (~b & e)) + 0x5A827999 : i < 40 ? (b ^ c ^ e) + 0x6ED9EBA1 : i < 60 ? ((b & c) | (b & e) | (c & e)) + 0x8F1BBCDC : (b ^ c ^ e) + 0xCA62C1D6;
            uint32_t x = (a << 5 | a >> 27) + g + f + w[i]; f = e; e = c; c = b << 30 | b >> 2; b = a; a = x;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += e; h[4] += f;
    }
    for (int i = 0; i < 20; i++) o[i] = (unsigned char)(h[i / 4] >> (24 - 8 * (i % 4)));
}
static void firma(const char *p, char o[40]) {          /* como la guarda apk: Q1 + base64 del sha1 */
    static const char A[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; size_t n; unsigned char *b = (unsigned char *)leer(p, &n, 600u << 20), h[21] = {0}; o[0] = 0; if (!b) return;
    sha1(b, n, h); free(b); int k = 0; o[k++] = 'Q'; o[k++] = '1';
    for (int i = 0; i < 21; i += 3) { unsigned v = (unsigned)h[i] << 16 | (unsigned)h[i + 1] << 8 | h[i + 2]; o[k++] = A[v >> 18]; o[k++] = A[v >> 12 & 63]; o[k++] = A[v >> 6 & 63]; o[k++] = A[v & 63]; }
    o[k - 1] = '='; o[k] = 0;
}
/* lo que apk dice de un archivo: 0 = no es de ningún paquete; 1 = sí (z = su firma, puede ser vacía; paq = de cuál) */
static char *db[2];
static int en_apk(int cual, const char *rel, char z[40], char *paq, size_t np) {
    if (!db[cual]) db[cual] = leer(cual ? BASE "/lib/apk/db/installed" : "/lib/apk/db/installed", NULL, 64 << 20);
    if (!db[cual]) return 0;
    const char *b = strrchr(rel, '/'); size_t ld = b ? (size_t)(b - rel) : 0; b = b ? b + 1 : rel; int en = 0; char pq[80] = ""; z[0] = 0;
    for (char *l = db[cual], *f; l && *l; l = f ? f + 1 : NULL) {
        f = strchr(l, '\n'); size_t n = f ? (size_t)(f - l) : strlen(l); if (n < 2 || l[1] != ':') continue;
        if (l[0] == 'P') { snprintf(pq, sizeof pq, "%.*s", (int)n - 2, l + 2); en = 0; }
        else if (l[0] == 'F') en = n - 2 == ld && !strncmp(l + 2, rel, ld);
        else if (en && l[0] == 'R' && n - 2 == strlen(b) && !strncmp(l + 2, b, n - 2)) {
            if (paq) snprintf(paq, np, "%s", pq);
            for (char *q = f; q && q[1] && (q[1] == 'a' || q[1] == 'Z') && q[2] == ':'; q = strchr(q + 1, '\n')) if (q[1] == 'Z') { char *g = strchr(q + 1, '\n'); snprintf(z, 40, "%.*s", (int)(g ? g - q - 3 : 38), q + 3); }
            return 1;
        }
    }
    return 0;
}
static int mismo(const char *a, const char *b) {
    int x = open(a, O_RDONLY | O_CLOEXEC), y = open(b, O_RDONLY | O_CLOEXEC), r = x >= 0 && y >= 0; static char p[65536], q[65536];
    while (r) { ssize_t n = read(x, p, sizeof p), m = read(y, q, sizeof q); if (n != m || n < 0 || memcmp(p, q, (size_t)n)) r = 0; else if (!n) break; }
    if (x >= 0) close(x);
    if (y >= 0) close(y);
    return r;
}
static int copiar(const char *de, const char *a) {        /* un archivo o enlace, con dueño, permisos y fecha; entra entero o no entra */
    struct stat s; char t[1100]; if (lstat(de, &s)) return -1;
    snprintf(t, sizeof t, "%s.cuida", a); unlink(t);
    if (S_ISLNK(s.st_mode)) { char l[1024]; ssize_t n = readlink(de, l, sizeof l - 1); if (n < 0) return -1; l[n] = 0; if (symlink(l, t)) return -1; if (lchown(t, s.st_uid, s.st_gid)) {} }
    else {
        int x = open(de, O_RDONLY | O_CLOEXEC), y = open(t, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600), ok = x >= 0 && y >= 0; static char b[65536]; ssize_t n;
        while (ok && (n = read(x, b, sizeof b)) != 0) if (n < 0 || write(y, b, (size_t)n) != n) ok = 0;
        if (ok) { struct timespec u[2] = {s.st_atim, s.st_mtim}; ok = !fchown(y, s.st_uid, s.st_gid) && !fchmod(y, s.st_mode & 07777) && !futimens(y, u) && !fsync(y); }
        if (x >= 0) close(x);
        if (y >= 0) close(y);
        if (!ok) { unlink(t); return -1; }
    }
    struct stat d; if (!lstat(a, &d) && S_ISDIR(d.st_mode)) { char q[1100]; snprintf(q, sizeof q, "%s.danado", a); rename(a, q); }
    if (rename(t, a)) { unlink(t); return -1; }
    return 0;
}
static int nrep, nmal, nraiz; static char rep1[300], raiz1[300]; static char paqs[8][80]; static int npaqs;
static int empieza(const char *s, const char *p) { return !strncmp(s, p, strlen(p)); }
static int propio(const char *r) { return empieza(r, "octopus/") || empieza(r, "etc/octopus/") || empieza(r, "usr/share/octopus/"); }
static void a_paquete(const char *p) { for (int i = 0; i < npaqs; i++) if (!strcmp(paqs[i], p)) return; if (npaqs < 8) snprintf(paqs[npaqs++], 80, "%s", p); }
/* ---------- cambios del dueño: RUTA<tab>SELLO en cambios-dueno.txt. Si después el archivo se daña (el sello ya no coincide), vuelve la copia sana ---------- */
static FILE *aceptando; static char *suyos;
static const char *f_suyos(void) { return access("/data/octopus", F_OK) ? "/run/octopus/cambios-dueno.txt" : "/data/octopus/cambios-dueno.txt"; }
static void sello(const char *p, char *o, size_t n) {
    struct stat s; if (lstat(p, &s)) { snprintf(o, n, "-"); return; }
    if (S_ISLNK(s.st_mode)) { char l[900]; ssize_t k = readlink(p, l, sizeof l - 1); l[k > 0 ? k : 0] = 0; for (char *c = l; *c; c++) if (*c == '\n') *c = ' '; snprintf(o, n, "L%s", l); return; }
    char f[40] = ""; if (S_ISREG(s.st_mode)) firma(p, f);
    snprintf(o, n, "%s:%o:%u:%u", f, s.st_mode, s.st_uid, s.st_gid);
}
static int suyo(const char *rel) {
    size_t l = strlen(rel); for (char *c = suyos; c && *c; c = strchr(c, '\n'), c = c ? c + 1 : NULL) if (!strncmp(c, rel, l) && c[l] == '\t') {
        char a[1024], o[1000]; snprintf(a, sizeof a, "/%s", rel); sello(a, o, sizeof o); size_t k = strlen(o); return !strncmp(c + l + 1, o, k) && c[l + 1 + k] == '\n'; }
    return 0;
}
static void aceptar(const char *rel) { char a[1024], o[1000]; snprintf(a, sizeof a, "/%s", rel); if (strpbrk(rel, "\t\n")) return; sello(a, o, sizeof o); fprintf(aceptando, "%s\t%s\n", rel, o); }
static int sudo_abierto(void) { DIR *d = opendir("/run/octopus/admin-usando"); struct dirent *e; int si = 0; while (d && (e = readdir(d))) { int p = atoi(e->d_name); if (p > 1) { if (!kill(p, 0)) si = 1; else unlinkat(dirfd(d), e->d_name, 0); } } if (d) closedir(d); return si; }
static void reponer(const char *rel) {
    char a[1024], b[1024]; snprintf(a, sizeof a, "/%s", rel); snprintf(b, sizeof b, BASE "/%s", rel);
    if (copiar(b, a)) { nmal++; return; }
    if (!nrep++) snprintf(rep1, sizeof rep1, "%s", a);
}
/* falta en el sistema y está en la copia sana: ¿se repone? No, si lo sacó apk a pedido del dueño */
static int corresponde(const char *rel) { char z[40]; if (propio(rel) || en_apk(0, rel, z, NULL, 0)) return 1; return !en_apk(1, rel, z, NULL, 0) && !empieza(rel, "etc/"); }
static void falta(const char *rel) {
    char b[1024], z[40], f[40], pq[80]; snprintf(b, sizeof b, BASE "/%s", rel); struct stat s; if (lstat(b, &s)) return;
    if (S_ISDIR(s.st_mode)) {
        DIR *d = opendir(b); struct dirent *e; char a[1024], h[1024]; snprintf(a, sizeof a, "/%s", rel); int antes = nrep; struct stat v; int nuevo = lstat(a, &v);
        while (d && (e = readdir(d))) { if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue; snprintf(h, sizeof h, "%s/%s", rel, e->d_name); struct stat x; char hb[1100]; snprintf(hb, sizeof hb, BASE "/%s", h); if (lstat(hb, &x) || (!S_ISDIR(x.st_mode) && (!corresponde(h) || (!aceptando && suyo(h))))) continue; if (nuevo && !aceptando) { mkdir(a, s.st_mode & 07777); if (chown(a, s.st_uid, s.st_gid)) {} chmod(a, s.st_mode & 07777); } falta(h); }
        if (d) closedir(d);
        if (aceptando) return;
        if (nuevo && nrep == antes) rmdir(a); else if (nuevo && !nraiz++) snprintf(raiz1, sizeof raiz1, "%s", a);
        return;
    }
    if (!corresponde(rel)) return;
    if (aceptando) { aceptar(rel); return; }
    if (suyo(rel)) return;
    if (!propio(rel) && S_ISREG(s.st_mode) && en_apk(0, rel, z, pq, sizeof pq) && z[0]) { firma(b, f); if (strcmp(f, z)) { a_paquete(pq); return; } }
    reponer(rel);
}
static struct { uint64_t h; } sano[4096];
static uint64_t huella(const char *r, const struct stat *s) {
    uint64_t h = 1469598103934665603ull; for (; *r; r++) h = (h ^ (unsigned char)*r) * 1099511628211ull;
    uint64_t v[] = {(uint64_t)s->st_size, (uint64_t)s->st_mtim.tv_sec, (uint64_t)s->st_mtim.tv_nsec, (uint64_t)s->st_ctim.tv_sec, (uint64_t)s->st_ctim.tv_nsec, s->st_mode, s->st_uid, s->st_ino};
    for (unsigned i = 0; i < sizeof v / sizeof *v; i++) h = (h ^ v[i]) * 1099511628211ull;
    return h ? h : 1;
}
static void cambiado(const char *rel, int solo_vacio) {                /* está en los dos lados */
    char a[1024], b[1024], z[40], f[40], pq[80]; struct stat x, y; snprintf(a, sizeof a, "/%s", rel); snprintf(b, sizeof b, BASE "/%s", rel);
    if (lstat(a, &x) || lstat(b, &y)) return;
    uint64_t h = huella(rel, &x); if (!aceptando && sano[h % 4096].h == h) return;
    if (aceptando) { char o[1000], q[1000]; sello(a, o, sizeof o); sello(b, q, sizeof q); if (strcmp(o, q)) aceptar(rel); return; }
    if (suyo(rel)) { sano[h % 4096].h = h; return; }
    int es = en_apk(0, rel, z, pq, sizeof pq), mio = propio(rel);
    if ((x.st_mode & S_IFMT) != (y.st_mode & S_IFMT)) { if (mio || (es && !solo_vacio)) reponer(rel); return; }
    if (S_ISLNK(x.st_mode)) { char l[1024], m[1024]; ssize_t n = readlink(a, l, sizeof l), k = readlink(b, m, sizeof m); if ((n != k || memcmp(l, m, (size_t)n)) && (mio || (es && !solo_vacio && access(a, F_OK)))) { reponer(rel); return; } }
    else if (S_ISREG(x.st_mode)) {
        int igual = x.st_size == y.st_size && mismo(a, b);
        if (!igual) {
            if (mio) { reponer(rel); return; }
            if (solo_vacio || !es || !z[0]) { if (!x.st_size && y.st_size && strcmp(rel, "etc/resolv.conf")) { reponer(rel); return; } }
            else { firma(a, f); if (strcmp(f, z)) { firma(b, f); if (!strcmp(f, z)) reponer(rel); else a_paquete(pq); return; } }
        }
        if (igual && (mio || es) && ((x.st_mode ^ y.st_mode) & 07777 || x.st_uid != y.st_uid || x.st_gid != y.st_gid)) { if (chown(a, y.st_uid, y.st_gid) || chmod(a, y.st_mode & 07777)) nmal++; else if (!nrep++) snprintf(rep1, sizeof rep1, "%s", a); return; }
    }
    sano[h % 4096].h = h;
}
static const char *capa(void) { static const char *C[] = {"/mnt/capa/disco/arriba", "/mnt/capa/arriba", NULL}; for (int i = 0; C[i]; i++) if (!access(C[i], F_OK)) return C[i]; return NULL; }
static void recorrer(const char *up, const char *rel, int solo_vacio) {
    char u[1024], b[1024], a[1024], h[1024]; snprintf(u, sizeof u, "%s/%s", up, rel); snprintf(b, sizeof b, BASE "/%s", rel); snprintf(a, sizeof a, "/%s", rel); struct stat s, t; struct dirent *e;
    if (lstat(u, &s)) return;                                     /* nadie tocó esta parte */
    if (lstat(b, &t)) return;                                     /* no viene en OCTOPUS: es del dueño */
    if (!S_ISDIR(t.st_mode)) { if (lstat(a, &s)) falta(rel); else cambiado(rel, solo_vacio); return; }
    if (lstat(a, &s)) { falta(rel); return; }
    if (!S_ISDIR(s.st_mode)) return;
    DIR *d = opendir(b); while (d && (e = readdir(d))) { if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue; snprintf(h, sizeof h, "/%s/%s", rel, e->d_name); if (lstat(h, &s)) falta(h + 1); }
    if (d) closedir(d);
    if (!(d = opendir(u))) return;
    while ((e = readdir(d))) if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) { snprintf(h, sizeof h, "%s/%s", rel, e->d_name); recorrer(up, h, solo_vacio); }
    closedir(d);
}
static void archivos(void) {
    const char *up = capa(); if (!up || access(BASE "/octopus/bin", F_OK) || proceso("apk ", NULL) || proceso("octo-linux", NULL) || (!aceptando && sudo_abierto())) return;      /* a mitad de una instalación todo parece roto */
    free(suyos); suyos = aceptando ? NULL : leer(f_suyos(), NULL, 8 << 20);
    nrep = nmal = nraiz = npaqs = 0; struct stat s; const char *D[] = {"octopus", "etc/octopus", "usr/share/octopus", "usr", "lib", "sbin", "bin", NULL};
    char p[300]; snprintf(p, sizeof p, "%s/lib/apk/db/installed", up); if (!aceptando && (lstat("/lib/apk/db/installed", &s) || !s.st_size)) reponer("lib/apk/db/installed");
    for (int i = 0; D[i]; i++) recorrer(up, D[i], 0);
    recorrer(up, "etc", 1);
    free(db[0]); free(db[1]); db[0] = db[1] = NULL;
    if (aceptando) return;
    for (int i = 0; i < npaqs; i++) {
        static char ya[8][80]; static int nya; int v = 0; for (int k = 0; k < nya; k++) v |= !strcmp(ya[k], paqs[i]);
        if (v) continue;
        if (nya < 8) snprintf(ya[nya++], 80, "%s", paqs[i]);
        char c[300]; snprintf(c, sizeof c, "apk fix --no-network '%s' >/dev/null 2>&1 || apk fix '%s' >/dev/null 2>&1", paqs[i], paqs[i]); int r = system(c);
        anotar(!r, r ? "El programa «%s» está dañado y no lo pude reinstalar. Con internet pruebo de nuevo al reiniciar." : "El programa «%s» estaba dañado y lo reinstalé.", paqs[i]);
    }
    if (nraiz) anotar(1, nrep > 1 ? "Faltaba %s y la repuse (%d archivos)." : "Faltaba %s y la repuse.", raiz1, nrep);
    else if (nrep == 1) anotar(1, "Estaba dañado o faltaba %s y lo repuse.", rep1);
    else if (nrep) anotar(1, "Estaban dañados o faltaban %d archivos del sistema (%s y otros) y los repuse.", nrep, rep1);
    static int dicho; if (nmal && !dicho++) anotar(0, "Hay %d archivos del sistema dañados que no pude reponer. ¿Queda lugar?", nmal);
    if (!nmal) dicho = 0;
}

/* ---------- lo del dueño: configuración y memoria. Se guarda la última copia sana y se vuelve a ella si el archivo se rompe ---------- */
static int sano_datos(const char *nom, const char *b, size_t n) {
    if (memchr(b, 0, n)) return 0;                                /* lleno de ceros: lo típico de un corte de luz en un pendrive */
    size_t l = strlen(nom); if (l < 5 || strcmp(nom + l - 5, ".json")) return 1;
    cJSON *j = cJSON_Parse(b); if (!j) return 0;
    cJSON_Delete(j); return 1;
}
static void datos(void) {
    const char *D = access("/data/octopus", F_OK) ? "/run/octopus" : "/data/octopus"; char s[300], p[600], q[600], t[620]; snprintf(s, sizeof s, "%s/.sanos", D); mkdir(s, 0700); chmod(s, 0700);
    DIR *d = opendir(D); struct dirent *e; struct stat x, y;
    while (d && (e = readdir(d))) {
        const char *n = e->d_name; size_t l = strlen(n); if (n[0] == '.' || l < 5 || l > 200 || (strcmp(n + l - 5, ".json") && strcmp(n + l - 4, ".txt")) || empieza(n, "reparaciones")) continue;
        if (!strcmp(D, "/run/octopus") && strcmp(n, "config.txt") && strcmp(n + l - 5, ".json")) continue;
        snprintf(p, sizeof p, "%s/%s", D, n); snprintf(q, sizeof q, "%s/%s", s, n); if (stat(p, &x) || !S_ISREG(x.st_mode) || x.st_size > 2 << 20 || time(0) - x.st_mtime < 3) continue;
        int hay = !stat(q, &y); if (hay && x.st_mtime == y.st_mtime && x.st_size == y.st_size) continue;
        size_t k; char *b = leer(p, &k, 2 << 20); if (!b) continue;
        int ok = sano_datos(n, b, k); free(b); if (ok) { copiar(p, q); continue; }
        usleep(700000); if (!(b = leer(p, &k, 2 << 20))) continue;      /* quizás lo agarré a medio escribir */
        ok = sano_datos(n, b, k); free(b); if (ok) continue;
        snprintf(t, sizeof t, "%s.danado", p); rename(p, t);
        if (hay && !copiar(q, p)) anotar(1, "Se había dañado %s y volví a la última copia sana.", n); else anotar(1, "Se había dañado %s y no tenía copia: lo aparté para que se haga de nuevo.", n);
    }
    if (d) closedir(d);
    if ((d = opendir(s))) { while ((e = readdir(d))) { if (e->d_name[0] == '.') continue; snprintf(p, sizeof p, "%s/%s", D, e->d_name); snprintf(q, sizeof q, "%s/%s", s, e->d_name); if (lstat(p, &x)) unlink(q); } closedir(d); }      /* el dueño lo borró: la copia también se va */
}

/* ---------- lugar, permisos y montajes ---------- */
static int lleno(const char *p) { struct statvfs s; return !statvfs(p, &s) && s.f_blocks && s.f_bavail * 100 / s.f_blocks < 6; }
static void vaciar(const char *dir, int viejos) {
    DIR *d = opendir(dir); struct dirent *e; char p[600]; struct stat s;
    while (d && (e = readdir(d))) {
        snprintf(p, sizeof p, "%s/%s", dir, e->d_name); size_t l = strlen(p); if (lstat(p, &s) || !S_ISREG(s.st_mode)) continue;
        if (l > 4 && !strcmp(p + l - 4, ".log") && s.st_size > 1 << 20) { if (truncate(p, 0)) {} }
        else if (viejos && s.st_size > 1 << 20 && time(0) - s.st_mtime > viejos) unlink(p);
    }
    if (d) closedir(d);
}
static void lugar(void) {
    static struct { const char *p, *n; int dicho; } L[] = {{"/run", "la memoria de trabajo", 0}, {"/tmp", "la carpeta temporal", 0}, {"/data", "el lugar donde guardo tus cosas", 0}};
    for (int i = 0; i < 3; i++) {
        if (i == 2 && access("/data/octopus", F_OK)) continue;
        if (!lleno(L[i].p)) { L[i].dicho = 0; continue; }
        if (!i) { vaciar("/run/octopus", 0); vaciar("/run/persona", 0); vaciar("/run", 0); } else if (i == 1) vaciar("/tmp", 600);
        if (!lleno(L[i].p)) anotar(1, "Se había llenado %s y le hice lugar borrando registros y restos.", L[i].n);
        else if (!L[i].dicho++) anotar(0, i == 2 ? "Queda muy poco lugar en %s. No borro nada tuyo: fijate qué sacar." : "Se llenó %s y no pude hacerle lugar.", L[i].n);
    }
}
static void permisos(void) {
    static struct { const char *p; int hay; mode_t m; uid_t u; gid_t g; } P[] = {{"/tmp", 0, 0, 0, 0}, {"/dev/shm", 0, 0, 0, 0}, {"/run/persona", 0, 0, 0, 0}, {"/home/persona", 0, 0, 0, 0}, {"/run/octopus", 0, 0, 0, 0}, {"/run/octopus/sesion", 0, 0, 0, 0}};
    for (unsigned i = 0; i < sizeof P / sizeof *P; i++) {
        struct stat s; if (stat(P[i].p, &s)) { if (P[i].hay && !mkdir(P[i].p, P[i].m) && !chown(P[i].p, P[i].u, P[i].g) && !chmod(P[i].p, P[i].m)) anotar(1, "Faltaba la carpeta %s y la hice de nuevo.", P[i].p); continue; }
        if (!P[i].hay) { if (ahora() < 60) continue; P[i].hay = 1; P[i].m = s.st_mode & 07777; P[i].u = s.st_uid; P[i].g = s.st_gid; continue; }
        if ((s.st_mode & 07777) != P[i].m || s.st_uid != P[i].u || s.st_gid != P[i].g) if (!chown(P[i].p, P[i].u, P[i].g) && !chmod(P[i].p, P[i].m)) anotar(1, "Habían cambiado los permisos de %s y los volví a poner bien.", P[i].p);
    }
}
static int montaje(const char *punto, char *dev, size_t n, char *op, size_t no) {
    FILE *f = fopen("/proc/mounts", "r"); char l[1200], d[300], m[300], t[60], o[500]; int r = 0;
    while (f && fgets(l, sizeof l, f)) if (sscanf(l, "%299s %299s %59s %499s", d, m, t, o) == 4 && !strcmp(m, punto)) { snprintf(dev, n, "%s", d); snprintf(op, no, "%s", o); r = 1; }
    if (f) fclose(f);
    return r;
}
/* Wi-Fi: iwd trabaja con una carpeta en memoria, así anda aunque lo guardado esté dañado. Acá se copia lo nuevo al pendrive y se borran las redes que el dueño olvidó. */
#define WIFI "/var/lib/iwd"
#define WIFID "/data/octopus/wifi"
static int es_red(const char *n) { const char *p = strrchr(n, '.'); return n[0] != '.' && p && (!strcmp(p, ".psk") || !strcmp(p, ".open") || !strcmp(p, ".8021x")); }
static void wifi_guardar(void) {
    static char vistas[64][280]; static int nv; char a[600], b[600]; struct dirent *e; struct stat s, t; int hoy[64] = {0};
    if (access(WIFI "/.copiado", F_OK) || access("/data/octopus", W_OK)) return;      /* .copiado: arranque.sh ya trajo las guardadas */
    mkdir(WIFID, 0700); DIR *d = opendir(WIFI);
    while (d && (e = readdir(d))) {
        if (!es_red(e->d_name)) continue;
        snprintf(a, sizeof a, WIFI "/%s", e->d_name); snprintf(b, sizeof b, WIFID "/%s", e->d_name); if (stat(a, &s) || !s.st_size) continue;
        int i = 0; while (i < nv && strcmp(vistas[i], e->d_name)) i++;
        if (i == nv && nv < 64) snprintf(vistas[nv++], sizeof vistas[0], "%s", e->d_name);
        if (i < 64) hoy[i] = 1;
        if (!stat(b, &t) && t.st_size == s.st_size && t.st_mtime + 2 >= s.st_mtime) continue;
        if (!copiar(a, b)) { struct timespec h[2] = {s.st_atim, s.st_mtim}; utimensat(AT_FDCWD, b, h, 0); }
    }
    if (d) closedir(d);
    for (int i = 0; i < nv; i++) if (vistas[i][0] && !hoy[i]) { snprintf(b, sizeof b, WIFID "/%s", vistas[i]); unlink(b); nv--; memmove(vistas[i], vistas[nv], sizeof vistas[0]); hoy[i] = hoy[nv]; i--; }
}
static void sin_guardar(const char *dev) { FILE *f = fopen("/run/octopus/persist.txt", "w"); if (f) { fprintf(f, "estado=solo_lectura particion=%s\n", dev); fclose(f); } if (system("pkill -RTMIN+9 -x waybar 2>/dev/null")) {} }
/* lo que octo-persist encontró al prender */
static void al_prender(void) {
    static int visto; if (visto) return; visto = 1; char *t = leer("/run/octopus/pendrive.txt", NULL, 20); if (!t) return;
    int r = atoi(t); free(t); unlink("/run/octopus/pendrive.txt");
    if (r > 0) anotar(1, "La última vez se apagó de golpe y el pendrive quedó con errores. Lo revisé y lo corregí antes de abrirlo.");
    if (r < 0) anotar(0, "El pendrive tiene errores que no pude corregir. Lo abrí solo para leer: copiá lo importante y usá otro. Lo de ahora no se guarda.");
}
static void guardado(void) {
    static int estuvo, dicho, ajeno, revisado; al_prender(); char d[300], o[500]; int hay = montaje("/data", d, sizeof d, o, sizeof o);
    if (!hay) { if (estuvo && !dicho++) anotar(0, "Dejé de ver el pendrive donde guardo. Si lo sacaste, volvé a enchufarlo y reiniciá: lo de ahora no se guarda."); return; }
    estuvo = 1; char *md = leer("/mnt/medio.dev", NULL, 200);
    if (md && !ajeno && !strncmp(d, "/dev/sd", 7)) { md[strcspn(md, "\n")] = 0; size_t l = strlen(md); if (l && strncmp(md, d, l)) { ajeno = 1; if (!umount2("/data", MNT_DETACH)) anotar(1, "Estaba por guardar en %s, que no es el pendrive que arrancó. Lo solté para no escribir ahí.", d); } }
    free(md);
    if (!strncmp(o, "ro", 2) && (o[2] == ',' || !o[2])) {
        /* Linux lo cierra cuando le encuentra errores: reabrirlo sin revisar lo daña más. Se revisa UNA vez; si se vuelve a cerrar, queda para leer. */
        char *p = leer("/run/octopus/persist.txt", NULL, 2000); int ya = p && strstr(p, "solo_lectura") != NULL; free(p);
        if (ya || dicho) return;
        if (revisado++) { dicho = 1; sin_guardar(d); anotar(0, "El pendrive se volvió a cerrar después de revisarlo: está fallando. Lo dejo solo para leer, para no dañarlo más. Copiá lo importante y usá otro. Lo de ahora no se guarda."); return; }
        callado = ahora() + 60; int r = system("/octopus/bin/octo-persist revisar >/dev/null 2>&1"); r = WIFEXITED(r) ? WEXITSTATUS(r) : -1; callado = ahora() + 60;
        if (r == 0) anotar(1, "El lugar donde guardo se había cerrado para escritura. Lo solté, lo revisé, estaba sano y lo volví a abrir.");
        else if (r == 1) anotar(1, "El pendrive tenía errores (suele pasar con un corte de luz) y se había cerrado. Lo solté, los corregí y lo volví a abrir.");
        else if (r == 3) { dicho = 1; sin_guardar(d); anotar(0, "El pendrive tiene errores y no lo puedo revisar mientras está en uso. Lo dejo solo para leer. Reiniciá: lo reviso al prender. Lo de ahora no se guarda."); }
        else { dicho = 1; sin_guardar(d); anotar(0, "El pendrive está fallando y no lo pude corregir. Lo dejo solo para leer: copiá lo importante y usá otro. Lo de ahora no se guarda."); }
    } else wifi_guardar();
}
/* ---------- piezas de Linux que tienen que estar siempre: /dev, reloj, salida a internet y DNS. Se recuerda cómo estaban cuando andaban ---------- */
static int hay_ruta(void) { FILE *f = fopen("/proc/net/route", "r"); char l[300], i[40]; unsigned long d; int r = 0; while (f && fgets(l, sizeof l, f)) if (sscanf(l, "%39s %lx", i, &d) == 2 && !d && strcmp(i, "Iface")) r = 1; if (f) fclose(f); return r; }
static int hay_cable(void) {
    DIR *d = opendir("/sys/class/net"); struct dirent *e; char p[300], c = 0; int r = 0;
    while (d && !r && (e = readdir(d))) { if (e->d_name[0] == '.' || !strcmp(e->d_name, "lo")) continue; snprintf(p, sizeof p, "/sys/class/net/%s/carrier", e->d_name); int fd = open(p, O_RDONLY | O_CLOEXEC); if (fd < 0) continue; if (read(fd, &c, 1) == 1 && c == '1') r = 1; close(fd); }
    if (d) closedir(d);
    return r;
}
static void piezas(void) {
    static const struct { const char *p; int a, b; mode_t m; } N[] = {{"/dev/null", 1, 3, 0666}, {"/dev/zero", 1, 5, 0666}, {"/dev/full", 1, 7, 0666}, {"/dev/random", 1, 8, 0666}, {"/dev/urandom", 1, 9, 0666}, {"/dev/tty", 5, 0, 0666}, {"/dev/ptmx", 5, 2, 0666}};
    struct stat s; struct timespec b, r;
    for (unsigned i = 0; i < sizeof N / sizeof *N; i++) if (lstat(N[i].p, &s) || (!S_ISCHR(s.st_mode) && !S_ISLNK(s.st_mode)) || (S_ISCHR(s.st_mode) && (s.st_mode & 0666) != 0666)) { unlink(N[i].p); if (!mknod(N[i].p, S_IFCHR | N[i].m, makedev((unsigned)N[i].a, (unsigned)N[i].b)) && !chmod(N[i].p, N[i].m)) anotar(1, "Faltaba o estaba mal una pieza básica de Linux (%s) y la repuse.", N[i].p); }
    static time_t hecha; static double dif; if (!hecha && !stat(BASE "/etc/octopus/version", &s)) hecha = s.st_mtime;
    clock_gettime(CLOCK_BOOTTIME, &b); clock_gettime(CLOCK_REALTIME, &r);
    if (hecha && r.tv_sec >= hecha - 86400) dif = (double)r.tv_sec - (double)b.tv_sec;
    else if (hecha && dif > 0) { r.tv_sec = (time_t)(dif + (double)b.tv_sec); if (!clock_settime(CLOCK_REALTIME, &r)) { anotar(1, "El reloj había saltado a una fecha imposible y lo volví a poner."); if (hay_ruta()) lanzar("exec /octopus/bin/octo-cloud hora auto"); } }
    static int tuvo, sin, probe; static char dns[2000]; size_t n; char *t = leer("/etc/resolv.conf", &n, sizeof dns - 1);
    if (hay_ruta()) { if (tuvo && probe) anotar(1, "Se había perdido la salida a internet y la recuperé."); tuvo = 1; sin = probe = 0; }
    else if (tuvo && hay_cable()) { if (++sin == 2 || sin == 12) { int p = proceso("octo-net daemon", NULL); if (p) kill(p, SIGTERM); sleep(1); if (!proceso("octo-net daemon", NULL)) lanzar("exec /octopus/bin/octo-net daemon"); probe = 1; } if (sin == 20) anotar(0, "Hay cable o Wi-Fi, pero no consigo salir a internet."); }
    else sin = 0;
    if (t && strstr(t, "nameserver")) snprintf(dns, sizeof dns, "%s", t);
    else if (dns[0] && hay_ruta()) { FILE *f = fopen("/etc/resolv.conf", "w"); if (f) { fputs(dns, f); fclose(f); anotar(1, "Se había borrado la libreta de direcciones de internet (DNS) y la repuse."); } }
    free(t);
}
/* ---------- familias: montajes, sesión del escritorio, usuarios y configuración. Se compara con cómo estaba cuando andaba o con cómo viene de fábrica ---------- */
static void familias(void) {
    static struct { char p[60], d[60], t[20], o[300]; } M[12]; static int nm; static const char *Q[] = {"/dev/shm", "/dev/pts", "/run", "/tmp", "/sys", "/sys/fs/cgroup", NULL}; char d[300], o[500];
    if (!nm && ahora() > 60) { FILE *f = fopen("/proc/mounts", "r"); char l[1200], x[300], m[300], t[60], op[500]; while (f && fgets(l, sizeof l, f)) if (sscanf(l, "%299s %299s %59s %499s", x, m, t, op) == 4) for (int i = 0; Q[i]; i++) if (!strcmp(Q[i], m) && nm < 12) { snprintf(M[nm].p, 60, "%s", m); snprintf(M[nm].d, 60, "%s", x); snprintf(M[nm].t, 20, "%s", t); snprintf(M[nm++].o, 300, "%s", op); } if (f) fclose(f); }
    for (int i = 0; i < nm; i++) if (!montaje(M[i].p, d, sizeof d, o, sizeof o)) {
        char c[900]; mkdir(M[i].p, 0755); snprintf(c, sizeof c, "mount -t %s -o '%s' %s %s >/dev/null 2>&1", M[i].t, M[i].o, M[i].d, M[i].p);
        if (!system(c) && montaje(M[i].p, d, sizeof d, o, sizeof o)) anotar(1, "Se había soltado una carpeta de trabajo de Linux (%s) y la volví a montar.", M[i].p);
    }
    { char *f = leer("/sys/class/net/lo/flags", NULL, 8192); if (f && !(strtol(f, NULL, 16) & 1) && !system("ip link set lo up && { ip addr show lo | grep -q 127.0.0.1 || ip addr add 127.0.0.1/8 dev lo; }")) anotar(1, "Se había apagado la red interna, por donde se hablan mis partes. La prendí."); free(f); }
    static const char *S[][2] = {{"labwc", "el escritorio"}, {"seatd", "el teclado y el mouse"}, {"waybar", "la barra"}, {"swaybg", "el fondo"}, {"octo-shell-gui", "el asistente"}, {"octo-escritorio", "la sesión"}, {NULL, NULL}};
    for (int i = 0; S[i][0]; i++) { int c = 0; solo_t = 1; int p = proceso(S[i][0], &c); solo_t = 0; if (p && c) { kill(p, SIGCONT); anotar(1, "Se había congelado %s. Ya está andando de nuevo.", S[i][1]); } }
    static const char *U[] = {"/etc/passwd", "/etc/group", "/etc/shadow", NULL};
    for (int i = 0; U[i]; i++) {                                   /* los usuarios que trae OCTOPUS tienen que estar siempre; los agregados no se tocan */
        char b[100], *v, *n; snprintf(b, sizeof b, BASE "%s", U[i]); v = leer(b, NULL, 1 << 20); n = leer(U[i], NULL, 1 << 20); int k = 0;
        FILE *f = NULL; for (char *l = v ? strtok(v, "\n") : NULL; l; l = strtok(NULL, "\n")) { char *c = strchr(l, ':'), q[80]; if (!c) continue; snprintf(q, sizeof q, "\n%.*s:", (int)(c - l), l); if (n && (!strncmp(n, q + 1, strlen(q + 1)) || strstr(n, q))) continue; if (!f && !(f = fopen(U[i], "a"))) break; if (!k++ && n && *n && n[strlen(n) - 1] != '\n') fputc('\n', f); fprintf(f, "%s\n", l); }
        if (f) { fclose(f); anotar(1, "Faltaban usuarios del sistema en %s y los repuse.", U[i]); }
        free(v); free(n);
    }
    if (!access("/run/persona/wayland-0", F_OK)) {
        static const char *H = "/home/persona/.config", *E = "/etc/octopus/escritorio/config"; static const char *A[] = {"waybar/config", "waybar/style.css", "waybar/iconos.css", "labwc/rc.xml", "labwc/autostart", "labwc/menu.xml", "fuzzel/fuzzel.ini", NULL}; struct stat s, t; int k = 0; struct passwd *pw = getpwnam("persona");
        for (int i = 0; A[i] && pw; i++) { char a[300], b[300], *c; snprintf(a, sizeof a, "%s/%s", H, A[i]); snprintf(b, sizeof b, "%s/%s", E, A[i]); if (stat(b, &t) || !t.st_size || (!stat(a, &s) && s.st_size)) continue; char dir[300]; snprintf(dir, sizeof dir, "%s", a); for (c = dir + 6; (c = strchr(c + 1, '/')); ) { *c = 0; if (!mkdir(dir, 0755) && chown(dir, pw->pw_uid, pw->pw_gid)) {} *c = '/'; } if (!copiar(b, a) && !lchown(a, pw->pw_uid, pw->pw_gid)) k++; }
        if (k) anotar(1, "Faltaba la configuración del escritorio y la repuse como viene de fábrica.");
    }
}
/* zona horaria, memoria comprimida y el pendrive que se soltó pero sigue enchufado */
static void sueltos(void) {
    struct stat s; static int zram, veces; char d[300], o[500];
    if (lstat("/etc/localtime", &s)) { char *z = leer("/data/octopus/zona.txt", NULL, 200), t[300]; if (z) z[strcspn(z, "\n")] = 0; snprintf(t, sizeof t, "/usr/share/zoneinfo/%s", z && z[0] && !strstr(z, "..") ? z : "America/Argentina/Cordoba"); if (z && z[0] ? !symlink(t, "/etc/localtime") : !copiar(BASE "/etc/localtime", "/etc/localtime")) anotar(1, "Se había perdido la zona horaria y la repuse."); free(z); }
    FILE *f = fopen("/proc/swaps", "r"); char l[300]; int hay = 0; while (f && fgets(l, sizeof l, f)) if (strstr(l, "zram0")) hay = 1; if (f) fclose(f);
    if (hay) zram = 1; else if (zram && !system("swapon -p 100 /dev/zram0 2>/dev/null")) anotar(1, "Se había apagado la memoria de reserva y la prendí.");
    static int tuvo; if (montaje("/data", d, sizeof d, o, sizeof o)) { tuvo = 1; veces = 0; }
    else if (tuvo && access("/run/octopus/instalado", F_OK) && veces++ < 3 && !system("/octopus/bin/octo-persist montar >/dev/null 2>&1") && montaje("/data", d, sizeof d, o, sizeof o)) anotar(1, "Se había soltado el lugar donde guardo y lo volví a enganchar.");
}
/* arrancó bien: lo sabe el initramfs, que si falla varias veces seguidas vuelve a la copia sana */
static void arranque(void) {
    static int listo; if (listo || access("/mnt/capa/disco/arranques", F_OK)) return;
    char *n = leer("/mnt/capa/disco/reparado", NULL, 2000); if (n) { n[strcspn(n, "\n")] = 0; anotar(1, "%s", n); free(n); unlink("/mnt/capa/disco/reparado"); }
    static double t; int ok = !access("/run/persona/wayland-0", F_OK) || proceso("octo-shell", NULL); if (!ok) { t = 0; return; }
    if (!t) { t = ahora(); return; }
    if (ahora() - t < 25) return;
    FILE *f = fopen("/mnt/capa/disco/arranques", "w"); if (f) { fputs("0\n", f); fflush(f); fsync(fileno(f)); fclose(f); listo = 1; }
}
static void pasada(int n) { arranque(); familias(); sueltos(); piezas(); if (n % 2 == 0) archivos(); permisos(); lugar(); guardado(); servicios(); pantallas(); if (n % 3 == 0) datos(); }

static int barra(void) {
    char *b = leer(LOG, NULL, 4 << 20), *u = NULL; if (b) for (char *l = b; l && *l;) { char *f = strchr(l, '\n'); if (f) *f = 0; if (*l) u = l; l = f ? f + 1 : NULL; }
    char *c[4] = {u}; for (int i = 1; i < 4 && c[i - 1]; i++) { c[i] = strchr(c[i - 1], '\t'); if (c[i]) *c[i]++ = 0; }
    int ver = u && c[3] && ahora() - atof(c[2]) < 600; cJSON *j = cJSON_CreateObject(); char t[900]; snprintf(t, sizeof t, "%s\nTocá para ver todo lo que reparé.", ver ? c[3] : "");
    cJSON_AddStringToObject(j, "text", !ver ? "" : !strcmp(c[1], "ok") ? "Me reparé" : "Mirá esto"); cJSON_AddStringToObject(j, "tooltip", t); cJSON_AddStringToObject(j, "class", !ver ? "nada" : !strcmp(c[1], "ok") ? "ok" : "no");
    puts(cJSON_PrintUnformatted(j)); return 0;
}
static int lista(void) {
    char *b = leer(LOGD, NULL, 4 << 20); if (!b) b = leer(LOG, NULL, 4 << 20);
    if (!b || !*b) { puts("Todavía no tuve que reparar nada."); return 0; }
    char *l[2000]; int n = 0; for (char *p = b; *p;) { char *f = strchr(p, '\n'); l[n++ % 2000] = p; if (!f) break; *f = 0; p = f + 1; }
    puts("Lo que reparé solo (lo último primero):");
    for (int i = n - 1; i >= 0 && i >= n - 25; i--) { char *c[4] = {l[i % 2000]}; int k = 1; for (; k < 4; k++) { if (!(c[k] = strchr(c[k - 1], '\t'))) break; *c[k]++ = 0; } if (k == 4) printf("%s %s  %s\n", strcmp(c[1], "ok") ? "✗" : "✓", c[0], c[3]); }
    if (strstr(leer(LOG, NULL, 4 << 20) ? leer(LOG, NULL, 4 << 20) : "", "\tno\t")) puts("\nPara lo que no pude (✗), decime en la charla: dame la solución. Te muestro qué pasa y el código, y lo pruebo aparte antes de aplicarlo.");
    return 0;
}
int main(int argc, char **argv) {
    const char *q = argc > 1 ? argv[1] : ""; setenv("PATH", "/octopus/bin:/usr/sbin:/usr/bin:/sbin:/bin", 1);
    if (!strcmp(q, "barra")) return barra();
    if (!strcmp(q, "lista")) return lista();
    if (geteuid()) { fputs("Solo OCTOPUS (root) puede.\n", stderr); return 2; }
    if (!strcmp(q, "aceptar")) { char n[80]; snprintf(n, sizeof n, "%s.n", f_suyos()); umask(077); if (!(aceptando = fopen(n, "w"))) return 1; archivos(); int mal = fflush(aceptando) || fsync(fileno(aceptando)); fclose(aceptando); return mal || rename(n, f_suyos()); }
    if (!strcmp(q, "una")) { hablar = 1; archivos(); lugar(); guardado(); servicios(); datos(); if (!hechas && !falladas) puts("✓ Archivos, servicios y guardado: todo bien."); return falladas ? 1 : 0; }
    if (strcmp(q, "servicio")) { fputs("uso: octo-cuida servicio | una | lista | barra\n", stderr); return 2; }
    if (nice(5)) {}
    signal(SIGPIPE, SIG_IGN); { FILE *f = fopen("/proc/self/oom_score_adj", "w"); if (f) { fputs("-900", f); fclose(f); } }
    { int f = open("/run/octopus/luz", O_WRONLY | O_CREAT | O_CLOEXEC, 0644); if (f >= 0) close(f); }
    for (int n = 0;; n++) { pasada(n); sleep(n < 3 ? 4 : 10); }
}
