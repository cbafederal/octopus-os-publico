/* octo-archivos: buscador instantáneo de archivos por nombre. Sin internet y sin IA. (0.24)
 *   octo-archivos lista            arma o refresca la lista (solo como "persona", nunca root). La larga octo-lado al empezar a buscar.
 *   octo-archivos buscar TEXTO     hasta 8 resultados. Salida separada por \0: armando|listo, total y, por cada uno, tipo (A/C), ruta, nombre, lugar.
 *   octo-archivos cuantos TEXTO    cuántos hay (para octo-agent: así los nombres no pasan por la charla).
 *   octo-archivos servicio         root: lo único que necesita permisos. Presta OCTODATA sin la carpeta octopus y abre el disco de Windows si el dueño toca el botón.
 * La lista son nombres, nunca contenido. Un archivo por lugar en LISTA (RAM): mientras se arma es "X.n" y ya se puede buscar; al terminar pasa a "X".
 * Pendrives de los brazos: se abre una carpeta por vez y se cierra enseguida. Si aparece brazos-no/ID (el dueño tocó «Sacar») no se abre ninguna más.
 * Registros: "H" comienzo y duración · "D" ruta de la carpeta · "F" fecha en hexa, tab, nombre; todos terminados en \0. Autor: Nicolás Bergese. */
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sched.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <linux/fs.h>
#include <linux/mount.h>

#define MAX_ARCH 500000
#define MAX_RES 8
#define MAX_PAL 8
static char RUN[200], LISTA[200], CASA[200], DATA[200];
static void armar_ruta(char *b, size_t n, const char *var, const char *omision) { const char *v = getenv(var); snprintf(b, n, "%s", v && v[0] ? v : omision); }
static double ahora(void) { struct timespec t; clock_gettime(CLOCK_BOOTTIME, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }
static int existe(const char *p) { return !access(p, F_OK); }

/* ---------- los lugares ---------- */
struct lugar { char id[48], raiz[320], nombre[80], freno[320]; dev_t dev; };
static struct lugar L[40]; static int nl;
static void sumar(const char *id, const char *raiz, const char *nombre, const char *freno, int montado) {
    struct stat s, p; char arriba[340]; if (nl >= 40 || lstat(raiz, &s) || !S_ISDIR(s.st_mode)) return;
    snprintf(arriba, sizeof arriba, "%s/..", raiz); if (montado && (stat(arriba, &p) || p.st_dev == s.st_dev)) return;      /* la carpeta está, pero el pendrive ya no */
    if (freno && existe(freno)) return;
    struct lugar *l = &L[nl++]; snprintf(l->id, sizeof l->id, "%s", id); snprintf(l->raiz, sizeof l->raiz, "%s", raiz); snprintf(l->nombre, sizeof l->nombre, "%s", nombre); snprintf(l->freno, sizeof l->freno, "%s", freno ? freno : ""); l->dev = s.st_dev;
}
static void lugares(void) {
    char p[300], q[300], id[48]; struct dirent *e; DIR *d; nl = 0;
    sumar("casa", CASA, "Mi carpeta", NULL, 0);
    snprintf(p, sizeof p, "%s/archivos/octodata", RUN); sumar("octodata", p, "Pendrive de OCTOPUS", NULL, 0);
    for (int k = 0; k < 2; k++) {
        snprintf(p, sizeof p, k ? "%s/archivos/discos" : "%s/brazos", RUN); if (!(d = opendir(p))) continue;
        while ((e = readdir(d))) {
            if (e->d_name[0] == '.' || strlen(e->d_name) > 30) continue;
            char r[340]; snprintf(r, sizeof r, "%s/%s", p, e->d_name); snprintf(q, sizeof q, "%s/brazos-no/%.30s", RUN, e->d_name);
            snprintf(id, sizeof id, "%s-%s", k ? "disco" : "brazo", e->d_name); sumar(id, r, k ? "Disco de Windows" : "Pendrive", k ? NULL : q, 1);      /* brazos/octodata es un enlace: sumar() lo descarta */
        }
        closedir(d);
    }
}

/* ---------- armar la lista ---------- */
static int saltear(const struct lugar *l, int prof, const char *n) {
    static const char *SIEMPRE[] = {"System Volume Information", "lost+found", "node_modules", "__pycache__", NULL};
    static const char *WIN[] = {"Windows", "Program Files", "Program Files (x86)", "ProgramData", "Recovery", "PerfLogs", "MSOCache", "Config.Msi", "Windows.old", NULL};
    if (n[0] == '.' || n[0] == '$') return 1;
    for (int i = 0; SIEMPRE[i]; i++) if (!strcasecmp(n, SIEMPRE[i])) return 1;
    if (prof == 0 && !strncmp(l->id, "brazo-", 6) && !strcasecmp(n, "OCTOPUS")) return 1;
    if (!strncmp(l->id, "disco-", 6)) { if (prof == 0) for (int i = 0; WIN[i]; i++) if (!strcasecmp(n, WIN[i])) return 1; if (!strcasecmp(n, "AppData")) return 1; }
    return 0;
}
struct nodo { struct nodo *sig; short prof; char p[]; };
/* 0 terminó · 1 hay que largar (sacaron el pendrive) */
static int recorrer(struct lugar *l, FILE *f, int *n) {
    struct nodo *pri = NULL, *ult = NULL, *x; double dicho = ahora(); struct stat s; int mal = 0, sin_fecha = !strncmp(l->id, "disco-", 6);      /* en NTFS la fecha obliga a leer cada archivo */
    pri = ult = calloc(1, sizeof *x + 1);
    while ((x = pri)) {
        char dir[PATH_MAX]; if ((size_t)snprintf(dir, sizeof dir, "%s%s", l->raiz, x->p) >= sizeof dir) goto otro;
        if (l->freno[0] && existe(l->freno)) { mal = 1; break; }
        int fd = open(dir, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC); if (fd < 0) { if (!x->p[0]) mal = 1; goto otro; }
        if (fstat(fd, &s) || (s.st_dev != l->dev && !(x->prof == 1 && !strcmp(l->id, "octodata")) && strcmp(l->id, "octodata"))) { close(fd); if (!x->p[0]) mal = 1; goto otro; }
        DIR *d = fdopendir(fd); struct dirent *e; int k = 0; if (!d) { close(fd); goto otro; }
        fprintf(f, "D%s%c", x->p, 0);
        while (*n < MAX_ARCH && (e = readdir(d))) {
            if (l->freno[0] && !(++k & 63) && existe(l->freno)) { mal = 1; break; }
            if (saltear(l, x->prof, e->d_name)) continue;
            int t = e->d_type; long long m = 0;
            if (t == DT_UNKNOWN || (t == DT_REG && !sin_fecha)) { if (fstatat(fd, e->d_name, &s, AT_SYMLINK_NOFOLLOW)) continue; t = S_ISDIR(s.st_mode) ? DT_DIR : S_ISREG(s.st_mode) ? DT_REG : DT_LNK; m = s.st_mtime; }
            if (t == DT_REG) { fprintf(f, "F%llx\t%s%c", m > 0 ? m : 0, e->d_name, 0); ++*n; }
            else if (t == DT_DIR && x->prof < 40) {
                size_t a = strlen(x->p), b = strlen(e->d_name); struct nodo *y = malloc(sizeof *y + a + b + 2); if (!y) continue;
                y->sig = NULL; y->prof = (short)(x->prof + 1); memcpy(y->p, x->p, a); y->p[a] = '/'; memcpy(y->p + a + 1, e->d_name, b + 1); ult->sig = y; ult = y;
            }
        }
        closedir(d); if (mal) break;
        if (ahora() - dicho > 0.25) { fflush(f); dicho = ahora(); }
        if (*n >= MAX_ARCH) break;
otro:   pri = x->sig; free(x);
    }
    while (pri) { x = pri->sig; free(pri); pri = x; }
    return mal;
}
static int lista(void) {
    char p[300], q[300]; if (!geteuid()) { fprintf(stderr, "octo-archivos: la lista no se arma como root\n"); return 1; }
    umask(077); mkdir(LISTA, 0700); snprintf(p, sizeof p, "%s/traba", LISTA); int tr = open(p, O_RDWR | O_CREAT | O_CLOEXEC, 0600); if (tr < 0 || flock(tr, LOCK_EX)) return 1;
    if (nice(19) < 0) {} syscall(SYS_ioprio_set, 1, 0, 3 << 13);      /* cede el procesador y el disco a todo lo demás */
    lugares(); DIR *d = opendir(LISTA); struct dirent *e;
    while (d && (e = readdir(d))) {                               /* lugares que ya no están */
        if (e->d_name[0] == '.' || !strcmp(e->d_name, "traba")) continue;
        int va = 0; for (int i = 0; i < nl; i++) { size_t n = strlen(L[i].id); va |= !strcmp(e->d_name, L[i].id); if (!strncmp(e->d_name, L[i].id, n) && !strcmp(e->d_name + n, ".n")) va = 0; }
        if (!va) { snprintf(p, sizeof p, "%s/%s", LISTA, e->d_name); unlink(p); }
    }
    if (d) closedir(d);
    for (int i = 0; i < nl; i++) {
        double ini = 0, dur = 0; snprintf(p, sizeof p, "%s/%s", LISTA, L[i].id); snprintf(q, sizeof q, "%s.n", p); FILE *f = fopen(p, "r");
        if (f) { int ok = fscanf(f, "H%lf %lf", &ini, &dur) == 2; fclose(f); double pasa = dur * 20 < 600 ? dur * 20 : 600; if (ok && ahora() - ini - dur < pasa) continue; }      /* recién hecha: rehacerla costaría más de lo que aporta */
        if (!(f = fopen(q, "w"))) continue;
        int n = 0; ini = ahora(); fprintf(f, "H%-14.2f %-10.3f%c", ini, 0.0, 0);
        if (recorrer(&L[i], f, &n)) { fclose(f); unlink(q); unlink(p); continue; }
        rewind(f); fprintf(f, "H%-14.2f %-10.3f", ini, ahora() - ini);
        if (fflush(f) || ferror(f)) { fclose(f); unlink(q); continue; }
        fclose(f); rename(q, p);
    }
    return 0;
}

/* ---------- buscar ---------- */
static size_t plegar(const char *s, char *o, size_t n) {          /* minúsculas y sin acentos (UTF-8) */
    static const char T[] = "aaaaaaaceeeeiiiidnooooo/ouuuuypsaaaaaaaceeeeiiiidnooooo/ouuuuypy"; size_t k = 0; const unsigned char *c = (const unsigned char *)s;
    for (; *c && k + 1 < n; c++) {
        if (*c < 128) o[k++] = (char)(*c >= 'A' && *c <= 'Z' ? *c + 32 : *c);
        else if (*c == 0xC3 && c[1] >= 0x80 && c[1] < 0xC0) o[k++] = T[*++c - 0x80];
        else if ((*c == 0xCC && c[1] >= 0x80) || (*c == 0xCD && c[1] >= 0x80 && c[1] < 0xB0)) c++;       /* acento suelto (archivos de Mac) */
        else o[k++] = (char)*c;
    }
    o[k] = 0; return k;
}
struct res { int pun; long long m; char tipo, *ruta, *nom; const struct lugar *l; };
static struct res R[MAX_RES]; static int nr, total;
static int mejor(const struct res *a, const struct res *b) { return a->pun != b->pun ? a->pun > b->pun : a->m != b->m ? a->m > b->m : strlen(a->ruta) < strlen(b->ruta); }
static void anotar(int pun, long long m, char tipo, const struct lugar *l, const char *dir, const char *nom) {
    total++; char ruta[PATH_MAX * 2]; snprintf(ruta, sizeof ruta, "%s%s%s%s", l->raiz, dir, tipo == 'A' ? "/" : "", tipo == 'A' ? nom : "");
    struct res x = {pun, m, tipo, ruta, (char *)nom, l}; if (nr == MAX_RES) { if (!mejor(&x, &R[nr - 1])) return; nr--; free(R[nr].ruta); free(R[nr].nom); }
    int i = nr++; while (i && mejor(&x, &R[i - 1])) { R[i] = R[i - 1]; i--; } x.ruta = strdup(ruta); x.nom = strdup(nom); R[i] = x;
}
static char *PAL[MAX_PAL]; static int np;
static int palabras(char *t) {                                   /* "presupuesto de marzo" = presupuesto + marzo */
    static const char *VACIAS[] = {"de", "del", "la", "el", "los", "las", "y", "en", "mi", "mis", "un", "una", "con", "para", NULL}; char *s = NULL, *todas[24]; int n = 0;
    for (char *p = strtok_r(t, " \t\n", &s); p && n < 24; p = strtok_r(NULL, " \t\n", &s)) todas[n++] = p;
    for (int i = 0; i < n && np < MAX_PAL; i++) { int v = 0; for (int k = 0; VACIAS[k]; k++) v |= !strcmp(todas[i], VACIAS[k]); if (!v) PAL[np++] = todas[i]; }
    if (!np) for (int i = 0; i < n && np < MAX_PAL; i++) PAL[np++] = todas[i];
    return np;
}
static unsigned cuales(const char *s, int *pun) {
    unsigned m = 0; for (int i = 0; i < np; i++) { const char *p = strstr(s, PAL[i]); if (!p) continue; m |= 1u << i; if (pun) *pun += p == s ? 4 : !isalnum((unsigned char)p[-1]) ? 3 : 1; } return m;
}
static void mirar(const struct lugar *l, const char *b, size_t n) {
    char g[1100], dir[PATH_MAX] = "", gd[PATH_MAX]; unsigned todas = (1u << np) - 1, md = 0; int pun;
    const char *fin = b + n; while (fin > b && fin[-1]) fin--;       /* mientras se arma, el último registro puede estar por la mitad */
    for (const char *p = b; p < fin; p += strlen(p) + 1) {
        if (*p == 'D') {
            snprintf(dir, sizeof dir, "%s", p + 1); plegar(dir, gd, sizeof gd); md = cuales(gd, NULL);
            if (md == todas) { const char *u = strrchr(dir, '/'); char *gu = strrchr(gd, '/'); pun = 0; if (u && gu && cuales(gu + 1, &pun)) anotar(pun, 0, 'C', l, dir, u + 1); }
        } else if (*p == 'F') {
            char *t; long long m = strtoll(p + 1, &t, 16); if (*t != '\t') continue;
            plegar(t + 1, g, sizeof g); pun = 0; unsigned mn = cuales(g, &pun); if (mn && (mn | md) == todas) anotar(pun, m, 'A', l, dir, t + 1);
        }
    }
}
static int buscar(const char *texto, int solo_cuantos) {
    char t[600], p[300]; int falta = 0; plegar(texto, t, sizeof t); if (!palabras(t)) return 1; lugares();
    for (int i = 0; i < nl; i++) {
        snprintf(p, sizeof p, "%s/%s", LISTA, L[i].id); int f = open(p, O_RDONLY | O_CLOEXEC); if (f < 0) { falta = 1; strcat(p, ".n"); f = open(p, O_RDONLY | O_CLOEXEC); } if (f < 0) continue;
        struct stat s; if (!fstat(f, &s) && s.st_size > 0) { char *b = malloc((size_t)s.st_size); ssize_t n = b ? pread(f, b, (size_t)s.st_size, 0) : 0; if (n > 0) mirar(&L[i], b, (size_t)n); free(b); } close(f);
    }
    if (solo_cuantos) { printf("%d\n", total); return 0; }
    printf("%s%c%d%c", falta ? "armando" : "listo", 0, total, 0);
    for (int i = 0; i < nr; i++) {
        const char *rel = R[i].ruta + strlen(R[i].l->raiz), *u = strrchr(rel, '/'); while (*rel == '/' && rel < u) rel++;
        printf("%c%c%s%c%s%c%s%s%.*s%c", R[i].tipo, 0, R[i].ruta, 0, R[i].nom, 0, R[i].l->nombre, u > rel ? " › " : "", u > rel ? (int)(u - rel) : 0, rel, 0);
    }
    return 0;
}

/* ---------- servicio (root) ---------- */
static int uid_p = -1, gid_p = -1;
static void quien(void) { FILE *f = fopen("/etc/passwd", "r"); char l[400]; while (f && fgets(l, sizeof l, f)) if (!strncmp(l, "persona:", 8)) sscanf(l + 8, "%*[^:]:%d:%d", &uid_p, &gid_p); if (f) fclose(f); }
static int espacio_ids(void) {                                    /* lo que en OCTODATA es de root se le muestra a "persona" */
    int a[2], b[2]; char c, p[64], m[64]; if (pipe2(a, O_CLOEXEC) || pipe2(b, O_CLOEXEC)) return -1;
    pid_t h = fork(); if (!h) { char r = unshare(CLONE_NEWUSER) ? 'n' : 's'; if (write(a[1], &r, 1) != 1 || read(b[0], &c, 1) < 0) {} _exit(0); }
    int ns = -1; if (h > 0 && read(a[0], &c, 1) == 1 && c == 's') {
        int bien = 1; for (int k = 0; k < 2; k++) { snprintf(p, sizeof p, "/proc/%d/%s", h, k ? "gid_map" : "uid_map"); int n = snprintf(m, sizeof m, "0 %d 1", k ? gid_p : uid_p), f = open(p, O_WRONLY | O_CLOEXEC); if (f < 0 || write(f, m, (size_t)n) != n) bien = 0; if (f >= 0) close(f); }
        snprintf(p, sizeof p, "/proc/%d/ns/user", h); if (bien) ns = open(p, O_RDONLY | O_CLOEXEC);
    }
    if (write(b[1], "x", 1) < 0) {} close(a[0]); close(a[1]); close(b[0]); close(b[1]); if (h > 0) waitpid(h, NULL, 0); return ns;
}
/* cada carpeta y archivo suelto de OCTODATA que sea del dueño, prestado solo para leer. Lo de adentro (octopus, claves, cerebros, copias) no se presta. */
static int interno(const char *n) { return n[0] == '.' || n[0] == '$' || !strcasecmp(n, "octopus") || !strncasecmp(n, "octopus.", 8) || !strcasecmp(n, "modelos") || !strcasecmp(n, "copias") || !strcasecmp(n, "System Volume Information") || !strcasecmp(n, "lost+found"); }
static void octodata(void) {
    static int ns = -2; char o[600], v[600], dir[300]; struct dirent *e; struct stat s, w, x, y; snprintf(dir, sizeof dir, "%s/archivos/octodata", RUN); DIR *d = opendir(dir); int n = 0;
    while (d && (e = readdir(d))) {                               /* lo que ya no está en OCTODATA, o cambió, se devuelve */
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        snprintf(o, sizeof o, "%s/%s", DATA, e->d_name); snprintf(v, sizeof v, "%s/%s", dir, e->d_name);
        if (!lstat(o, &s) && !lstat(v, &w) && s.st_ino == w.st_ino && s.st_dev == w.st_dev) { n++; continue; }
        umount2(v, MNT_DETACH | UMOUNT_NOFOLLOW); if (unlink(v)) rmdir(v);
    }
    if (d) closedir(d);
    if (stat(DATA, &x) || lstat(DATA, &y) || !S_ISDIR(y.st_mode) || !(d = opendir(DATA))) return;
    if (ns == -2) ns = espacio_ids();
    while (ns >= 0 && n < 300 && (e = readdir(d))) {
        snprintf(o, sizeof o, "%s/%s", DATA, e->d_name); snprintf(v, sizeof v, "%s/%s", dir, e->d_name);
        if (interno(e->d_name) || !lstat(v, &w) || lstat(o, &s) || !(S_ISDIR(s.st_mode) || S_ISREG(s.st_mode))) continue;
        int a = (int)syscall(SYS_open_tree, AT_FDCWD, o, OPEN_TREE_CLONE | O_CLOEXEC | AT_SYMLINK_NOFOLLOW); if (a < 0) continue;
        struct mount_attr m = {.attr_set = MOUNT_ATTR_IDMAP | MOUNT_ATTR_RDONLY | MOUNT_ATTR_NOSUID | MOUNT_ATTR_NODEV | MOUNT_ATTR_NOEXEC, .userns_fd = (uint64_t)ns}; int r = -1;
        if (!syscall(SYS_mount_setattr, a, "", AT_EMPTY_PATH, &m, sizeof m)) {
            if (S_ISDIR(s.st_mode)) r = mkdir(v, 0700); else if ((r = open(v, O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC, 0600)) >= 0) close(r);
            if (r >= 0 && syscall(SYS_move_mount, a, "", AT_FDCWD, v, MOVE_MOUNT_F_EMPTY_PATH)) { if (unlink(v)) rmdir(v); r = -1; }
        } else { fprintf(stderr, "octodata: %s: %s\n", e->d_name, strerror(errno)); close(a); break; }      /* instalado en el disco: no se puede prestar, y ahí lo del dueño está en su carpeta */
        close(a); n += r >= 0;
    }
    closedir(d);
}
/* discos internos con Windows: "ID\tMB\testado" (libre, abierto, bitlocker, falla) */
struct disco { char id[32]; long mb; const char *est; }; static struct disco D[16]; static int nd;
static void discos_ver(void) {
    DIR *d = opendir("/sys/class/block"); struct dirent *e; char p[400], r[PATH_MAX]; unsigned char s[512];
    while (d && (e = readdir(d)) && nd < 16) {
        int ya = 0; for (int i = 0; i < nd; i++) ya |= !strcmp(D[i].id, e->d_name); if (ya || e->d_name[0] == '.' || strlen(e->d_name) > 30 || strspn(e->d_name, "abcdefghijklmnopqrstuvwxyz0123456789") != strlen(e->d_name)) continue;
        snprintf(p, sizeof p, "/sys/class/block/%s/partition", e->d_name); if (!existe(p)) continue;
        snprintf(p, sizeof p, "/sys/class/block/%s", e->d_name); if (!realpath(p, r) || strstr(r, "/usb")) continue;
        long long sec = 0; snprintf(p, sizeof p, "/sys/class/block/%s/size", e->d_name); FILE *f = fopen(p, "r"); if (f) { if (fscanf(f, "%lld", &sec) != 1) sec = 0; fclose(f); }
        if (sec >> 11 < (getenv("OCTO_DISCO_MIN") ? atoi(getenv("OCTO_DISCO_MIN")) : 2000)) continue;      /* las de recuperación de Windows */
        snprintf(p, sizeof p, "/dev/%s", e->d_name); int k = open(p, O_RDONLY | O_CLOEXEC); if (k < 0) continue; ssize_t n = read(k, s, sizeof s); close(k); if (n != sizeof s) continue;
        const char *est = !memcmp(s + 3, "NTFS    ", 8) ? "libre" : !memcmp(s + 3, "-FVE-FS-", 8) ? "bitlocker" : NULL; if (!est) continue;
        snprintf(D[nd].id, sizeof D[nd].id, "%s", e->d_name); D[nd].mb = (long)(sec >> 11); D[nd++].est = est;
    }
    if (d) closedir(d);
}
static void discos_decir(void) {
    char p[300], q[300]; snprintf(p, sizeof p, "%s/archivos/discos.txt", RUN); snprintf(q, sizeof q, "%s.n", p); FILE *f = fopen(q, "w"); if (!f) return;
    for (int i = 0; i < nd; i++) fprintf(f, "%s\t%ld\t%s\n", D[i].id, D[i].mb, D[i].est);
    fclose(f); chmod(q, 0644); rename(q, p);
}
static void disco_abrir(struct disco *x) {
    if (strcmp(x->est, "libre") && strcmp(x->est, "falla")) return;
    char dev[60], v[300], o[200]; snprintf(dev, sizeof dev, "/dev/%s", x->id); snprintf(v, sizeof v, "%s/archivos/discos/%s", RUN, x->id); mkdir(v, 0755);
    char br[300]; struct stat s1, s2; snprintf(br, sizeof br, "%s/brazos-windows/%s", RUN, x->id); snprintf(o, sizeof o, "%s/brazos-windows", RUN);
    if (!stat(br, &s1) && !stat(o, &s2) && s1.st_dev != s2.st_dev) {      /* lo están usando los brazos: se presta el mismo, solo para leer */
        int r = mount(br, v, NULL, MS_BIND, NULL); if (!r && (r = mount(NULL, v, NULL, MS_REMOUNT | MS_BIND | MS_RDONLY | MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL))) umount(v);
        if (r) rmdir(v);
        x->est = r ? "falla" : "abierto"; return;
    }
    int si = 1, k = open(dev, O_RDONLY | O_CLOEXEC); int cerrado = k >= 0 && !ioctl(k, BLKROSET, &si); if (k >= 0) close(k);      /* el propio kernel rechaza cualquier escritura en esa partición hasta apagar */
    snprintf(o, sizeof o, "uid=%d,gid=%d,fmask=0377,dmask=0277,iocharset=utf8", uid_p, gid_p);
    pid_t h = fork(); if (!h) { execlp("modprobe", "modprobe", "-q", "ntfs3", (char *)0); _exit(1); } if (h > 0) waitpid(h, NULL, 0);
    int r = cerrado ? mount(dev, v, "ntfs3", MS_RDONLY | MS_NOSUID | MS_NODEV | MS_NOEXEC | MS_NOATIME, o) : -1; if (r) { fprintf(stderr, "disco %s: %s\n", x->id, cerrado ? strerror(errno) : "no lo pude cerrar para escritura"); rmdir(v); }
    x->est = r ? "falla" : "abierto";
}
static int servicio(void) {
    char p[300], ped[300]; if (geteuid()) return 1; quien(); if (uid_p <= 0) return 1; umask(022); signal(SIGPIPE, SIG_IGN); mkdir(RUN, 0755);
    snprintf(p, sizeof p, "%s/archivos", RUN); mkdir(p, 0755);
    snprintf(p, sizeof p, "%s/archivos/octodata", RUN); mkdir(p, 0750); if (chown(p, 0, (gid_t)gid_p)) return 1;
    snprintf(p, sizeof p, "%s/archivos/discos", RUN); mkdir(p, 0750); if (chown(p, 0, (gid_t)gid_p)) return 1;
    snprintf(ped, sizeof ped, "%s/archivos/pedidos", RUN); mkdir(ped, 0700); if (chown(ped, (uid_t)uid_p, (gid_t)gid_p)) return 1;
    int in = inotify_init1(IN_CLOEXEC | IN_NONBLOCK), mo = open("/proc/self/mountinfo", O_RDONLY | O_CLOEXEC); inotify_add_watch(in, ped, IN_CREATE | IN_MOVED_TO | IN_ONLYDIR); discos_ver(); discos_decir();
    for (;;) {
        inotify_add_watch(in, DATA, IN_CREATE | IN_MOVED_TO | IN_MOVED_FROM | IN_DELETE | IN_ONLYDIR); octodata();
        DIR *d = opendir(ped); struct dirent *e; int c = 0;
        while (d && (e = readdir(d))) { if (e->d_name[0] == '.') continue; for (int i = 0; i < nd; i++) if (!strcmp(e->d_name, D[i].id)) { disco_abrir(&D[i]); c = 1; } unlinkat(dirfd(d), e->d_name, 0); }
        if (d) closedir(d);
        if (c) discos_decir();
        struct pollfd f[2] = {{in, POLLIN, 0}, {mo, POLLPRI, 0}}; char b[8192]; poll(f, 2, -1); usleep(100000); while (read(in, b, sizeof b) > 0) {}
        lseek(mo, 0, SEEK_SET); while (read(mo, b, sizeof b) > 0) {}
        int antes = nd; discos_ver(); if (nd != antes) discos_decir();
    }
}

int main(int c, char **v) {
    armar_ruta(RUN, sizeof RUN, "OCTO_RUN", "/run/octopus"); armar_ruta(DATA, sizeof DATA, "OCTO_DATA", "/data"); armar_ruta(CASA, sizeof CASA, "OCTO_CASA", "/home/persona"); armar_ruta(LISTA, sizeof LISTA, "OCTO_LISTA", "/run/persona/archivos");
    if (c == 2 && !strcmp(v[1], "lista")) return lista();
    if (c == 3 && !strcmp(v[1], "buscar")) return buscar(v[2], 0);
    if (c == 3 && !strcmp(v[1], "cuantos")) return buscar(v[2], 1);
    if (c == 2 && !strcmp(v[1], "servicio")) return servicio();
    fprintf(stderr, "uso: octo-archivos lista | buscar TEXTO | cuantos TEXTO | servicio\n"); return 2;
}
