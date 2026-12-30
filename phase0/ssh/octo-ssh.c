/* octo-ssh: puerta SSH para que una IA de otra computadora (ej. Claude Desktop) use OCTOPUS por MCP.
 * Dropbear escucha SOLO con llave pública (compilado sin contraseñas, sin túneles, sin sftp) y entra como el
 * usuario sin privilegios "octopus", cuyo shell es octo-mcp: pida lo que pida, solo obtiene la puerta MCP
 * (octo-mcp puente -> socket del broker). Nunca hay consola. Apagado por defecto; lo prende el dueño.
 * Uso:
 *   octo-ssh prender        arranca dropbear (necesita al menos una llave autorizada)
 *   octo-ssh apagar         lo apaga y corta las sesiones abiertas
 *   octo-ssh estado         prendido/apagado, puerto, IPs, llaves, huella del equipo, sesiones
 *   octo-ssh vincular       muestra un código de un solo uso; la extensión de Claude en la PC lo escribe y queda autorizada
 *   octo-ssh olvidar        quita todas las PC autorizadas y apaga la puerta
 *   octo-ssh llave TEXTO    agrega una llave pública (ssh-ed25519 / ecdsa / ssh-rsa) a las autorizadas
 * Llaves: OCTODATA/octopus/ssh/llaves_autorizadas, los .pub de OCTODATA/octopus/ssh y los .pub de la raíz del pendrive.
 * Variables (pruebas): OCTO_SSH_DROPBEAR, OCTO_SSH_PUERTO, OCTO_SSH_DATOS, OCTO_SSH_RAIZ.
 * Autor: Nicolás Bergese. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <fcntl.h>
#include <errno.h>
#include <dirent.h>
#include <poll.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/random.h>
#include <time.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include "../common/acciones.h"

#define RUN "/run/octopus/ssh"           /* casa del usuario octopus: authorized_keys, pid, log */
#define PIDF RUN "/dropbear.pid"
#define LOG RUN "/ssh.log"
#define MAX_LLAVES 32
#define VINC "/run/octopus/vincular.txt"   /* código vigente (solo root) */
#define VINC_SEG 300

static const char *env(const char *k, const char *def) { const char *v = getenv(k); return v && v[0] ? v : def; }
static const char *dropbear(void) { return env("OCTO_SSH_DROPBEAR", "/octopus/bin/dropbearmulti"); }
static int puerto(void) { int p = atoi(env("OCTO_SSH_PUERTO", "22")); return p > 0 && p < 65536 ? p : 22; }
static void datos(char *p, size_t n) {
    const char *e = getenv("OCTO_SSH_DATOS");
    if (e && e[0]) snprintf(p, n, "%s", e);
    else if (persistente()) ruta_datos(p, n, "ssh");    /* OCTODATA/octopus/ssh: la llave del equipo sobrevive al reinicio */
    else snprintf(p, n, "/run/octopus/ssh-datos");    /* sin pendrive persistente: solo esta sesión */
}

/* usuario "octopus" de /etc/passwd (a mano: sin NSS en binarios estáticos) */
static int uid_octopus(void) {
    FILE *f = fopen("/etc/passwd", "r"); char l[300]; int u = -1;
    while (f && fgets(l, sizeof l, f)) if (!strncmp(l, "octopus:", 8)) { char *p = strchr(l + 8, ':'); if (p) u = atoi(p + 1); break; }
    if (f) fclose(f);
    return u > 0 ? u : -1;
}

/* una llave pública válida, sin opciones; la deja como "tipo base64 comentario" en 'out' */
static int llave_valida(const char *l, char *out, size_t n) {
    const char *tipos[] = {"ssh-ed25519", "ecdsa-sha2-nistp256", "ecdsa-sha2-nistp384", "ecdsa-sha2-nistp521", "ssh-rsa", NULL};
    while (*l == ' ' || *l == '\t') l++;
    int t = -1; for (int i = 0; tipos[i]; i++) { size_t k = strlen(tipos[i]); if (!strncmp(l, tipos[i], k) && l[k] == ' ') { t = i; l += k + 1; break; } }
    if (t < 0) return 0;
    while (*l == ' ') l++;
    char b64[2048]; size_t k = 0;
    for (; *l && *l != ' ' && *l != '\n' && *l != '\r'; l++) {
        if (!strchr("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/=", *l) || k >= sizeof b64 - 1) return 0;
        b64[k++] = *l;
    }
    b64[k] = 0; if (k < 60) return 0;
    char com[64] = ""; size_t c = 0; while (*l == ' ') l++;
    for (; *l && *l != '\n' && *l != '\r' && c < sizeof com - 1; l++) if (strchr("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789@._-", *l)) com[c++] = *l;
    com[c] = 0;
    snprintf(out, n, "%s %s%s%s", tipos[t], b64, com[0] ? " " : "", com);
    return 1;
}

/* junta las llaves de todos los lugares, sin repetir. Devuelve cuántas */
static char llaves[MAX_LLAVES][2200];
static int nllaves;
static void sumar_archivo(const char *p) {
    FILE *f = fopen(p, "r"); char l[2300], k[2200];
    while (f && fgets(l, sizeof l, f) && nllaves < MAX_LLAVES) {
        if (!llave_valida(l, k, sizeof k)) continue;
        int rep = 0; for (int i = 0; i < nllaves; i++) { char *a = strchr(llaves[i], ' ') + 1, *b = strchr(k, ' ') + 1; if (!strncmp(a, b, strcspn(b, " "))) rep = 1; }
        if (!rep) snprintf(llaves[nllaves++], sizeof llaves[0], "%s", k);
    }
    if (f) fclose(f);
}
static void sumar_pub(const char *dir) {
    DIR *d = opendir(dir); struct dirent *e; char p[600];
    while (d && (e = readdir(d))) {
        size_t n = strlen(e->d_name);
        if (!strncmp(e->d_name, "clave_equipo", 12)) continue;   /* la llave del propio equipo no autoriza a nadie */
        if (n > 4 && !strcasecmp(e->d_name + n - 4, ".pub")) { snprintf(p, sizeof p, "%s/%s", dir, e->d_name); sumar_archivo(p); }
    }
    if (d) closedir(d);
}
static int juntar_llaves(void) {
    char dd[300], p[400]; datos(dd, sizeof dd); nllaves = 0;
    snprintf(p, sizeof p, "%s/llaves_autorizadas", dd); sumar_archivo(p);
    sumar_pub(dd);
    sumar_pub(env("OCTO_SSH_RAIZ", "/data"));
    return nllaves;
}

static pid_t vivo(void) {
    FILE *f = fopen(PIDF, "r"); int p = 0;
    if (f) { if (fscanf(f, "%d", &p) != 1) p = 0; fclose(f); }
    if (p <= 1 || kill(p, 0)) return 0;
    char c[64], q[40]; snprintf(q, sizeof q, "/proc/%d/comm", p);
    FILE *g = fopen(q, "r"); int ok = g && fgets(c, sizeof c, g) && !strncmp(c, "dropbear", 8);
    if (g) fclose(g);
    return ok ? p : 0;
}

/* procesos del usuario octopus = sesiones de IA por SSH. matar=1 los corta */
static int sesiones(int matar) {
    int u = uid_octopus(), n = 0; if (u < 0) return 0;
    DIR *d = opendir("/proc"); struct dirent *e;
    while (d && (e = readdir(d))) {
        if (e->d_name[0] < '1' || e->d_name[0] > '9') continue;
        char p[64], l[200]; snprintf(p, sizeof p, "/proc/%s/status", e->d_name);
        FILE *f = fopen(p, "r"); int uid = -1;
        while (f && fgets(l, sizeof l, f)) if (!strncmp(l, "Uid:", 4)) { uid = atoi(l + 4); break; }
        if (f) fclose(f);
        if (uid == u) { n++; if (matar) kill(atoi(e->d_name), SIGKILL); }
    }
    if (d) closedir(d);
    return n;
}

static char publica[300];                /* "ssh-ed25519 AAAA..." del equipo, la completa huella() */
static void huella(const char *clave, char *out, size_t n) {
    out[0] = publica[0] = 0; int pf[2]; if (pipe(pf)) return;
    pid_t p = fork();
    if (p == 0) { dup2(pf[1], 1); int nul = open("/dev/null", O_WRONLY); dup2(nul, 2); close(pf[0]);
        execl(dropbear(), "dropbearkey", "-y", "-f", clave, (char *)0); _exit(127); }
    close(pf[1]); char b[2048]; size_t l = 0; ssize_t r;
    while (l < sizeof b - 1 && (r = read(pf[0], b + l, sizeof b - 1 - l)) > 0) l += (size_t)r;
    b[l] = 0; close(pf[0]); waitpid(p, NULL, 0);
    char *k = strstr(b, "ssh-ed25519 "); if (k) { size_t t = 12 + strcspn(k + 12, " \n"); snprintf(publica, sizeof publica, "%.*s", (int)t, k); }
    char *h = strstr(b, "Fingerprint: "); if (h) { h += 13; snprintf(out, n, "%.*s", (int)strcspn(h, "\n"), h); }
}

static void clave_equipo(char *p, size_t n) { char dd[300]; datos(dd, sizeof dd); snprintf(p, n, "%s/clave_equipo_ed25519", dd); }

/* la llave del equipo se crea una vez y queda en el pendrive */
static int crear_clave(void) {
    char clave[400], dd[300]; clave_equipo(clave, sizeof clave); datos(dd, sizeof dd); mkdir("/run/octopus", 0755); mkdir(dd, 0700);
    if (!access(clave, R_OK)) return 0;
    pid_t p = fork();
    if (p == 0) { int nul = open("/dev/null", O_WRONLY); dup2(nul, 1); dup2(nul, 2);
        execl(dropbear(), "dropbearkey", "-t", "ed25519", "-f", clave, (char *)0); _exit(127); }
    waitpid(p, NULL, 0);
    if (access(clave, R_OK)) { printf("no pude crear la llave del equipo en %s\n", clave); return 1; }
    registrar("ssh", "llave_equipo", "creada"); return 0;
}

static int prender(void) {
    if (vivo()) { printf("ya estaba prendido (puerto %d)\n", puerto()); return 0; }
    if (uid_octopus() < 0) { printf("falta el usuario octopus en /etc/passwd: esta imagen no trae SSH\n"); return 1; }
    if (access(dropbear(), X_OK)) { printf("esta imagen no trae el servidor SSH (dropbear)\n"); return 1; }
    char dd[300]; datos(dd, sizeof dd);
    if (!juntar_llaves()) {
        printf("todavía no hay ninguna PC autorizada. Escribí: ssh vincular (te da un código para poner en Claude, en tu PC)\n");
        return 1;
    }
    mkdir("/run/octopus", 0755); mkdir(RUN, 0755); chmod(RUN, 0755);
    if (chown(RUN, 0, 0)) {}
    char ak[64] = RUN "/authorized_keys", tmp[80] = RUN "/authorized_keys.tmp";
    FILE *f = fopen(tmp, "w"); if (!f) { printf("no pude escribir %s\n", tmp); return 1; }
    for (int i = 0; i < nllaves; i++) fprintf(f, "restrict,command=\"octo-mcp puente\" %s\n", llaves[i]);
    fclose(f); chmod(tmp, 0644); rename(tmp, ak);
    char clave[400]; clave_equipo(clave, sizeof clave);
    if (crear_clave()) return 1;
    struct stat sl; if (!stat(LOG, &sl) && sl.st_size > 512 * 1024) unlink(LOG);
    char pu[16]; snprintf(pu, sizeof pu, "%d", puerto());
    unlink(PIDF);
    pid_t p = fork();
    if (p == 0) {
        setsid();
        int nul = open("/dev/null", O_RDONLY), lg = open(LOG, O_WRONLY | O_CREAT | O_APPEND, 0600);
        dup2(nul, 0); if (lg >= 0) { dup2(lg, 1); dup2(lg, 2); }
        for (int fd = 3; fd < 64; fd++) close(fd);
        /* -F primer plano (sin syslog: registra en stderr = ssh.log)  -w sin root  -G solo grupo octopus  -T 3 intentos
         * -I/-K cortar sesiones colgadas  -c comando forzado (igual el shell de octopus es octo-mcp) */
        execl(dropbear(), "dropbear", "-F", "-w", "-G", "octopus", "-T", "3", "-I", "1800", "-K", "60",
              "-c", "octo-mcp puente", "-D", RUN, "-r", clave, "-p", pu, "-P", PIDF, (char *)0);
        _exit(127);
    }
    for (int i = 0; i < 30 && !vivo(); i++) { if (waitpid(p, NULL, WNOHANG) == p) break; poll(NULL, 0, 100); }
    if (!vivo()) { printf("dropbear no arrancó (ver %s)\n", LOG); registrar("ssh", "prender_fallo", LOG); return 1; }
    char h[120]; huella(clave, h, sizeof h);
    char d[200]; snprintf(d, sizeof d, "puerto %s, %d llave(s), huella %s", pu, nllaves, h); registrar("ssh", "prender", d);
    printf("prendido: puerto %s, %d llave(s) autorizada(s)\nhuella del equipo: %s\n", pu, nllaves, h);
    return 0;
}

static int apagar(void) {
    pid_t p = vivo();
    if (p) { kill(-p, SIGTERM); kill(p, SIGTERM); for (int i = 0; i < 20 && !kill(p, 0); i++) poll(NULL, 0, 100); kill(-p, SIGKILL); }
    int n = sesiones(1);                           /* toda sesión abierta se corta */
    unlink(PIDF); unlink(RUN "/authorized_keys");
    char d[80]; snprintf(d, sizeof d, "%s, %d sesión(es) cortada(s)", p ? "estaba prendido" : "ya estaba apagado", n);
    registrar("ssh", "apagar", d);
    printf("apagado%s\n", n ? " (sesiones cortadas)" : "");
    return 0;
}

static int leer_codigo(char *cod, size_t n, int *resta, int *pid) {
    char *t = leer_archivo(VINC, 200); long v = 0; char c[20] = ""; int p = 0, ok = 0;
    if (t && sscanf(t, "%19s %ld %d", c, &v, &p) == 3) { struct timespec a; clock_gettime(CLOCK_MONOTONIC, &a); *resta = (int)(v - a.tv_sec); *pid = p; ok = *resta > 0 && p > 1 && !kill(p, 0); }
    free(t); if (ok) snprintf(cod, n, "%s", c); return ok;
}
static int estado(void) {
    pid_t p = vivo(); char dd[300], clave[400], h[120] = ""; datos(dd, sizeof dd); clave_equipo(clave, sizeof clave);
    if (!access(clave, R_OK)) huella(clave, h, sizeof h);
    printf("estado=%s\npuerto=%d\nllaves=%d\n", p ? "prendido" : "apagado", puerto(), juntar_llaves());
    struct ifaddrs *ia, *i;
    if (!getifaddrs(&ia)) {
        for (i = ia; i; i = i->ifa_next) if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET && strcmp(i->ifa_name, "lo")) {
            char ip[32]; inet_ntop(AF_INET, &((struct sockaddr_in *)i->ifa_addr)->sin_addr, ip, sizeof ip); printf("ip=%s\n", ip); }
        freeifaddrs(ia);
    }
    char cod[20]; int resta, q; if (leer_codigo(cod, sizeof cod, &resta, &q)) printf("codigo=%s\nvence=%d\n", cod, resta);
    printf("huella=%s\nsesiones=%d\ncarpeta_llaves=%s\n", h[0] ? h : "(se crea al prender)", p ? sesiones(0) : 0, dd);
    return 0;
}

static int agregar_llave(const char *t) {
    char k[2200], dd[300], p[400];
    if (!t || !llave_valida(t, k, sizeof k)) { printf("eso no parece una llave pública (ssh-ed25519 AAAA... comentario)\n"); return 1; }
    datos(dd, sizeof dd); mkdir(dd, 0700); snprintf(p, sizeof p, "%s/llaves_autorizadas", dd);
    juntar_llaves();
    for (int i = 0; i < nllaves; i++) if (!strcmp(llaves[i], k)) { printf("esa llave ya estaba autorizada\n"); return 0; }
    FILE *f = fopen(p, "a"); if (!f) { printf("no pude escribir %s\n", p); return 1; }
    fprintf(f, "%s\n", k); fclose(f);
    char d[200]; snprintf(d, sizeof d, "%.40s... %s", k, strrchr(k, ' ') ? strrchr(k, ' ') + 1 : ""); registrar("ssh", "llave_agregada", d);
    printf("llave agregada%s\n", vivo() ? ". Apagá y prendé el SSH para que la tome" : "");
    return 0;
}

/* ---- vincular: código de un solo uso, 5 minutos, 5 intentos ----
 * Las dos partes demuestran que conocen el código (HMAC con clave PBKDF2) sin mandarlo por la red. Si coincide, OCTOPUS
 * autoriza la llave pública de la PC y la PC aprende la llave de este equipo: nadie en el medio puede cambiar ninguna. */
static void nombre_equipo(char *o, size_t n) {
    char *t = leer_archivo(env("OCTO_SSH_DMI", "/sys/class/dmi/id/sys_vendor"), 60); size_t k = 0;
    for (char *c = t; c && *c && *c != ' ' && *c != '\n' && *c != '-' && k < n - 1 && k < 20; c++) { char x = (char)(*c | 32); if ((x >= 'a' && x <= 'z') || (*c >= '0' && *c <= '9')) o[k++] = *c >= '0' && *c <= '9' ? *c : x; }
    o[k] = 0; if (!strcmp(o, "hewlett")) snprintf(o, n, "hp"); if (k < 2) snprintf(o, n, "equipo"); free(t);
}
static int leer_linea(int fd, char *b, size_t n, int ms) {
    size_t k = 0; struct timespec a, z; clock_gettime(CLOCK_MONOTONIC, &a);
    while (k < n - 1) {
        clock_gettime(CLOCK_MONOTONIC, &z); int q = ms - (int)((z.tv_sec - a.tv_sec) * 1000 + (z.tv_nsec - a.tv_nsec) / 1000000);
        struct pollfd p = {fd, POLLIN, 0}; if (q <= 0 || poll(&p, 1, q) <= 0 || read(fd, b + k, 1) != 1) return 0;
        if (b[k] == '\n') { b[k] = 0; return 1; }
        k++;
    }
    return 0;
}
static int igual(const char *a, const char *b) { unsigned d = 0; for (int i = 0; i < 64; i++) d |= (unsigned)(a[i] ^ b[i]); return !d; }
static int hexa(const char *s, size_t n) { return strlen(s) == n && strspn(s, "0123456789abcdef") == n; }
static int agregar_llave(const char *t);
static int apagar(void);
static int atender(int fd, const char *cod) {                  /* 1 = vinculada, 0 = intento fallido, -1 = ni lo intentó */
    unsigned char r[16], k[32]; char ns[33], l[2600], msg[4000], mac[65];
    if (getrandom(r, sizeof r, 0) != sizeof r) return -1;
    for (int i = 0; i < 16; i++) snprintf(ns + 2 * i, 3, "%02x", r[i]);
    dprintf(fd, "OCTOPUS-VINCULAR 1 %s\n", ns);
    if (!leer_linea(fd, l, sizeof l, 8000)) return -1;
    char *nc = strtok(l, " "), *mc = strtok(NULL, " "), *pub = strtok(NULL, ""), lim[2200];
    if (!nc || !mc || !pub || !hexa(nc, 32) || !hexa(mc, 64) || !llave_valida(pub, lim, sizeof lim) || strcmp(lim, pub)) return -1;
    pbkdf2_sha256(cod, ns, 200000, k);
    snprintf(msg, sizeof msg, "pc\n%s\n%s\n%s", ns, nc, pub); hmac_sha256_hex(k, msg, mac);
    if (!igual(mac, mc)) { dprintf(fd, "NO\n"); return 0; }
    char clave[400], h[120], nom[32]; clave_equipo(clave, sizeof clave); huella(clave, h, sizeof h); nombre_equipo(nom, sizeof nom);
    if (agregar_llave(pub)) return -1;
    if (vivo()) apagar();
    if (prender()) return -1;
    snprintf(msg, sizeof msg, "octopus\n%s\n%s\n%s\n%s", ns, nc, publica, nom); hmac_sha256_hex(k, msg, mac);
    dprintf(fd, "OK %s %s %s\n", mac, nom, publica);
    registrar("ssh", "vinculada", strrchr(pub, ' ') ? strrchr(pub, ' ') + 1 : "");
    return 1;
}
static void cortar_vinculo(void) { char c[20]; int s, p; if (leer_codigo(c, sizeof c, &s, &p)) kill(p, SIGTERM); unlink(VINC); }
static int vincular(void) {
    if (uid_octopus() < 0 || access(dropbear(), X_OK)) { printf("esta imagen no trae SSH\n"); return 1; }
    if (crear_clave()) return 1;
    cortar_vinculo();
    unsigned char r[8]; char cod[9], txt[80]; if (getrandom(r, 8, 0) != 8) return 1;
    for (int i = 0; i < 8; i++) cod[i] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"[r[i] & 31];
    cod[8] = 0;
    int s = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0), si = 1; setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &si, sizeof si);
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons((unsigned short)atoi(env("OCTO_SSH_VINCULAR", "7072"))), .sin_addr.s_addr = htonl(INADDR_ANY)};
    for (int i = 0; bind(s, (struct sockaddr *)&a, sizeof a); i++) { if (i > 10) { printf("no pude abrir la vinculación: %s\n", strerror(errno)); return 1; } poll(NULL, 0, 200); }
    listen(s, 4);
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); long fin = t.tv_sec + VINC_SEG;
    fflush(stdout); pid_t p = fork(); if (p < 0) return 1;
    if (p == 0) {
        setsid(); signal(SIGPIPE, SIG_IGN); int nul = open("/dev/null", O_RDWR); dup2(nul, 0); dup2(nul, 1); dup2(nul, 2);
        for (int mal = 0; mal < 5; ) {
            clock_gettime(CLOCK_MONOTONIC, &t); long q = fin - t.tv_sec; if (q <= 0) break;
            struct pollfd pf = {s, POLLIN, 0}; if (poll(&pf, 1, (int)q * 1000) <= 0) continue;
            int c = accept4(s, NULL, NULL, SOCK_CLOEXEC); if (c < 0) continue;
            int v = atender(c, cod); close(c);
            if (v == 1) break;
            if (!v) { mal++; registrar("ssh", "vincular_fallo", "código equivocado"); }
        }
        unlink(VINC); _exit(0);
    }
    close(s);
    snprintf(txt, sizeof txt, "%s %ld %d\n", cod, fin, (int)p); umask(077); unlink(VINC); escribir_archivo(VINC, txt);
    registrar("ssh", "vincular", "código mostrado al dueño");
    printf("Código para vincular tu PC: %.4s-%s\nVale 5 minutos y sirve una sola vez. En Claude, en tu PC, escribí: vinculá OCTOPUS con el código %.4s-%s\n", cod, cod + 4, cod, cod + 4);
    return 0;
}
static int olvidar(void) {
    char dd[300], p[700]; datos(dd, sizeof dd); cortar_vinculo();
    snprintf(p, sizeof p, "%s/llaves_autorizadas", dd); unlink(p);
    const char *dirs[2] = {dd, env("OCTO_SSH_RAIZ", "/data")};
    for (int i = 0; i < 2; i++) { DIR *d = opendir(dirs[i]); struct dirent *e;
        while (d && (e = readdir(d))) { size_t n = strlen(e->d_name); if (n > 4 && !strcasecmp(e->d_name + n - 4, ".pub") && strncmp(e->d_name, "clave_equipo", 12)) { snprintf(p, sizeof p, "%s/%s", dirs[i], e->d_name); unlink(p); } }
        if (d) closedir(d); }
    registrar("ssh", "olvidar", "todas las PC"); printf("Quité todas las PC autorizadas. Puerta: "); return apagar();
}

int main(int argc, char **argv) {
    if (getuid() != 0) { fprintf(stderr, "octo-ssh: solo el dueño (root) maneja el SSH\n"); return 1; }
    if (argc >= 2 && !strcmp(argv[1], "prender")) return prender();
    if (argc >= 2 && !strcmp(argv[1], "apagar")) return apagar();
    if (argc >= 2 && !strcmp(argv[1], "estado")) return estado();
    if (argc >= 2 && !strcmp(argv[1], "vincular")) return vincular();
    if (argc >= 2 && !strcmp(argv[1], "olvidar")) return olvidar();
    if (argc >= 3 && !strcmp(argv[1], "llave")) {
        char t[2400] = ""; for (int i = 2; i < argc; i++) { strncat(t, argv[i], sizeof t - strlen(t) - 2); strcat(t, " "); }
        return agregar_llave(t);
    }
    fprintf(stderr, "uso: octo-ssh prender | apagar | estado | vincular | olvidar | llave TEXTO\n");
    return 1;
}
