/* octo-solucion: probar aparte y aplicar un arreglo escrito con código (guion de sh o Python).
 *   octo-solucion probar DIR     DIR/guion.sh o DIR/guion.py. Lo corre en una copia descartable del sistema: sin red, sin tus archivos de /data, sin equipos, con tope de tiempo y memoria.
 *                                Deja en DIR/cambios los archivos que tocó y dice cuáles son. El sistema de verdad no cambia.
 *   octo-solucion aplicar DIR    pone en el sistema SOLO esos archivos (los mismos que se probaron), guardando antes los de ahora. El guion no se vuelve a correr.
 *   octo-solucion deshacer DIR   vuelve a lo de antes
 * Solo se dejan aplicar cambios en configuración: /etc (menos usuarios, claves, arranque y lo de OCTOPUS), /usr/local y la carpeta del usuario.
 * Autor: Nicolás Bergese. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <limits.h>
#include <linux/capability.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/sysmacros.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#define T "/run/octopus/.solucion"
#define TOPE 40
static char D[PATH_MAX], CB[340]; static int nc, nno, modo;
static const char *PROHIBIDO[] = {"/etc/passwd", "/etc/shadow", "/etc/group", "/etc/gshadow", "/etc/sudoers", "/etc/doas", "/etc/octopus", "/etc/apk", "/etc/init", "/etc/inittab", "/etc/ssl", "/etc/ssh", "/etc/pam", "/etc/security", "/etc/ld", "/etc/ld-musl", "/etc/profile", "/etc/crontab", "/etc/periodic", "/etc/modprobe", "/etc/modules", "/etc/udev", "/etc/dbus", "/etc/polkit", "/etc/fstab", "/etc/mtab", NULL};
static int permitido(const char *p) {
    if (strstr(p, "/../") || strstr(p, "\n")) return 0;
    for (int i = 0; PROHIBIDO[i]; i++) if (!strncmp(p, PROHIBIDO[i], strlen(PROHIBIDO[i]))) return 0;
    return !strncmp(p, "/etc/", 5) || !strncmp(p, "/usr/local/", 11) || !strncmp(p, "/home/persona/", 14);
}
static int copiar(const char *de, const char *a) {
    struct stat s; char t[1200]; if (lstat(de, &s) || !(S_ISREG(s.st_mode) || S_ISLNK(s.st_mode))) return -1;
    snprintf(t, sizeof t, "%s.solucion", a); unlink(t);
    if (S_ISLNK(s.st_mode)) { char l[1000]; ssize_t n = readlink(de, l, sizeof l - 1); if (n < 0) return -1; l[n] = 0; if (symlink(l, t)) return -1; if (lchown(t, s.st_uid, s.st_gid)) {} }
    else {
        int x = open(de, O_RDONLY | O_NOFOLLOW | O_CLOEXEC), y = open(t, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600), ok = x >= 0 && y >= 0; char b[65536]; ssize_t n;
        while (ok && (n = read(x, b, sizeof b)) != 0) if (n < 0 || write(y, b, (size_t)n) != n) ok = 0;
        if (ok) ok = !fchown(y, s.st_uid, s.st_gid) && !fchmod(y, s.st_mode & 01777) && !fsync(y);      /* nunca setuid */
        if (x >= 0) close(x);
        if (y >= 0) close(y);
        if (!ok) { unlink(t); return -1; }
    }
    if (rename(t, a)) { unlink(t); return -1; }
    return 0;
}
static void padres(const char *p) { char d[1200]; snprintf(d, sizeof d, "%s", p); for (char *c = d + 1; (c = strchr(c, '/')); c++) { *c = 0; mkdir(d, 0755); *c = '/'; } }
/* un camino de carpetas de verdad: que ningún enlace mande la escritura a otro lado */
static int recto(const char *p) { char d[1200]; struct stat s; snprintf(d, sizeof d, "%s", p); for (char *c = d + 1; (c = strchr(c, '/')); c++) { *c = 0; int m = !lstat(d, &s) && !S_ISDIR(s.st_mode); *c = '/'; if (m) return 0; } return 1; }
static int tocado(const char *p, const struct stat *s, int f, struct FTW *w) {      /* lo que quedó en la capa de arriba */
    (void)w; const char *r = p + strlen(T "/arriba"); if (!*r || f == FTW_D || f == FTW_DNR) return 0;
    int saco = S_ISCHR(s->st_mode) && s->st_rdev == makedev(0, 0); if (!strncmp(r, "/tmp/", 5) || !strncmp(r, "/run/", 5) || !strncmp(r, "/var/", 5) || strstr(r, "/__pycache__/") || !strncmp(r, "/root/", 6) || !strncmp(r, "/solucion", 9)) return 0;
    if (!saco && !S_ISREG(s->st_mode) && !S_ISLNK(s->st_mode)) return 0;
    if (!permitido(r)) { if (nno++ < 8) printf("NO PUEDO aplicar un cambio en %s (es una parte protegida del sistema)\n", r); return 0; }
    if (++nc > 60) return 0;
    char a[1200]; snprintf(a, sizeof a, "%s%s%s", CB, saco ? "/saca" : "/pone", r); padres(a);
    if (saco) { int x = open(a, O_WRONLY | O_CREAT | O_CLOEXEC, 0600); if (x >= 0) close(x); printf("saca    %s\n", r); return 0; }
    if (copiar(p, a)) return 0;
    struct stat v; int hay = !lstat(r, &v); printf("%s %s\n", hay ? "cambia " : "agrega ", r);
    return 0;
}
static int renglones(const char *p, const struct stat *s, int f, struct FTW *w) {      /* qué renglones cambian, comparando con lo de ahora */
    (void)w; struct stat v; const char *r = p + strlen(CB) + 5; if (f != FTW_F || s->st_size > 65536 || lstat(r, &v) || !S_ISREG(v.st_mode) || strchr(r, '\'')) return 0;
    fflush(stdout); char c[2600]; printf("%s:\n", r); snprintf(c, sizeof c, "diff -U0 '%s' '%s' 2>/dev/null | sed -n '3,$p' | grep -v '^@@' | head -14 | cut -c1-160", r, p); if (system(c)) {}
    return 0;
}
static int probar(void) {
    char g[400], c[900]; int py = 0; snprintf(g, sizeof g, "%.200s/guion.sh", D); if (access(g, R_OK)) { snprintf(g, sizeof g, "%s/guion.py", D); py = 1; } if (access(g, R_OK)) { printf("No hay ningún guion para probar.\n"); return 2; }
    snprintf(c, sizeof c, "rm -rf '%s'", CB); if (system(c)) {} mkdir(CB, 0700); mkdir(T, 0700);
    int pf[2]; if (pipe2(pf, O_CLOEXEC)) return 2;
    fflush(stdout); pid_t h = fork(); if (h < 0) return 2;
    if (!h) {
        close(pf[0]); if (unshare(CLONE_NEWNS | CLONE_NEWNET | CLONE_NEWPID | CLONE_NEWIPC | CLONE_NEWUTS)) _exit(120);
        if (mount(NULL, "/", NULL, MS_REC | MS_PRIVATE, NULL) || mount("tmpfs", T, "tmpfs", MS_NOSUID, "size=200m,mode=700")) _exit(121);
        mkdir(T "/arriba", 0755); mkdir(T "/trabajo", 0755); mkdir(T "/raiz", 0755);
        if (mount("overlay", T "/raiz", "overlay", 0, "lowerdir=/,upperdir=" T "/arriba,workdir=" T "/trabajo")) _exit(122);
        int e[2]; if (pipe(e)) _exit(123);
        pid_t n = fork();
        if (!n) {
            setsid();                                             /* kill 0 llega a todo el grupo, aunque esté afuera de la copia */
            snprintf(c, sizeof c, T "/raiz/solucion.%s", py ? "py" : "sh"); if (copiar(g, c)) _exit(124);
            if (chroot(T "/raiz") || chdir("/")) _exit(125);
            mkdir("/proc", 0555); mkdir("/dev", 0755); mkdir("/tmp", 01777); mkdir("/run", 0755); mkdir("/data", 0755);
            if (mount("proc", "/proc", "proc", MS_NOSUID | MS_NODEV | MS_NOEXEC | MS_RDONLY, NULL) || mount("tmpfs", "/dev", "tmpfs", MS_NOSUID, "size=64k,mode=755") || mount("tmpfs", "/run", "tmpfs", MS_NOSUID | MS_NODEV, "size=16m") || mount("tmpfs", "/tmp", "tmpfs", MS_NOSUID | MS_NODEV, "size=64m,mode=1777")) _exit(126);
            mknod("/dev/null", S_IFCHR | 0666, makedev(1, 3)); mknod("/dev/zero", S_IFCHR | 0666, makedev(1, 5)); mknod("/dev/urandom", S_IFCHR | 0666, makedev(1, 9)); chmod("/dev/null", 0666);
            for (int k = 0; k < 64; k++) if (k != CAP_CHOWN && k != CAP_DAC_OVERRIDE && k != CAP_FOWNER) prctl(PR_CAPBSET_DROP, k, 0, 0, 0);
            struct __user_cap_header_struct hd = {_LINUX_CAPABILITY_VERSION_3, 0}; struct __user_cap_data_struct dt[2] = {{0}}; dt[0].permitted = dt[0].effective = 1u << CAP_CHOWN | 1u << CAP_DAC_OVERRIDE | 1u << CAP_FOWNER;
            if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) || syscall(SYS_capset, &hd, dt)) _exit(119);
            struct rlimit r = {TOPE, TOPE}; setrlimit(RLIMIT_CPU, &r); r.rlim_cur = r.rlim_max = 700u << 20; setrlimit(RLIMIT_AS, &r); r.rlim_cur = r.rlim_max = 64; setrlimit(RLIMIT_NPROC, &r); r.rlim_cur = r.rlim_max = 50u << 20; setrlimit(RLIMIT_FSIZE, &r); r.rlim_cur = r.rlim_max = 0; setrlimit(RLIMIT_CORE, &r);
            int nul = open("/dev/null", O_RDONLY); dup2(nul, 0); dup2(e[1], 1); dup2(e[1], 2); for (int k = 3; k < 256; k++) close(k);
            char *en[] = {"PATH=/usr/sbin:/usr/bin:/sbin:/bin", "HOME=/home/persona", "LANG=es_AR.UTF-8", "PYTHONHOME=/octopus/python/usr", "PYTHONDONTWRITEBYTECODE=1", "PYTHONUTF8=1", NULL};
            if (py) execle("/octopus/python/lib64/ld-linux-x86-64.so.2", "python", "--library-path", "/octopus/python/lib/x86_64-linux-gnu", "/octopus/python/usr/bin/python3", "/solucion.py", (char *)0, en);
            else execle("/bin/sh", "sh", "-e", "/solucion.sh", (char *)0, en);
            _exit(127);
        }
        close(e[1]); alarm(TOPE + 20); char b[4096]; size_t tot = 0; ssize_t k; dup2(pf[1], 1); setvbuf(stdout, NULL, _IOLBF, 0);
        signal(SIGALRM, SIG_DFL); while ((k = read(e[0], b, sizeof b)) > 0) { if (tot < 6000) { size_t q = (size_t)k; if (tot + q > 6000) q = 6000 - tot; if (write(1, b, q) < 0) break; } tot += (size_t)k; }
        int st = 0; waitpid(n, &st, 0); int rc = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
        if (tot) printf("\n");
        if (rc) { printf("El guion terminó con error (%d).\n", rc); _exit(1); }
        nftw(T "/arriba", tocado, 20, FTW_PHYS); if (!nc && !nno) printf("El guion anduvo, pero no cambia ningún archivo.\n");
        if (nc > 60) { printf("Son demasiados cambios (%d): no lo dejo aplicar.\n", nc); nno++; }
        fflush(stdout); _exit(nno ? 4 : nc ? 0 : 3);
    }
    close(pf[1]); char b[4096]; ssize_t k; while ((k = read(pf[0], b, sizeof b)) > 0) fwrite(b, 1, (size_t)k, stdout);
    int st; waitpid(h, &st, 0); int rc = WIFEXITED(st) ? WEXITSTATUS(st) : 1; if (WIFSIGNALED(st)) printf("Tardó demasiado y lo corté.\n"); if (rc > 100) printf("No pude armar la copia para probar (%d).\n", rc);
    if (!rc || rc == 4) { snprintf(c, sizeof c, "%s/pone", CB); if (!access(c, F_OK)) nftw(c, renglones, 20, FTW_PHYS); }
    snprintf(c, sizeof c, "%s/bien", D); if (!rc) { int x = open(c, O_WRONLY | O_CREAT | O_CLOEXEC, 0600); if (x >= 0) close(x); } else unlink(c);
    return rc;
}
static int mover(const char *p, const struct stat *s, int f, struct FTW *w) {      /* modo 1: pone, 2: saca, 3: vuelve lo de antes, 4: quita lo agregado */
    (void)s; (void)w; if (f == FTW_D || f == FTW_DNR) return 0;
    const char *r = p + strlen(CB) + 5; char a[1200]; snprintf(a, sizeof a, "%s", r);
    if (!permitido(a) || !recto(a)) { nno++; return 0; }
    if (modo <= 2) { struct stat v; char g[1300]; snprintf(g, sizeof g, "%s/%s%s", CB, lstat(a, &v) ? "nada" : "ante", a); padres(g); if (!lstat(a, &v)) { if (copiar(a, g)) { nno++; return 0; } } else { int x = open(g, O_WRONLY | O_CREAT | O_CLOEXEC, 0600); if (x >= 0) close(x); } }
    if (modo == 2 || modo == 4) { if (unlink(a) && errno != ENOENT) nno++; else nc++; }
    else { padres(a); if (copiar(p, a)) nno++; else nc++; }
    return 0;
}
static int recorrer(const char *q, int m) { char d[400]; snprintf(d, sizeof d, "%s/%s", CB, q); modo = m; if (access(d, F_OK)) return 0; return nftw(d, mover, 20, FTW_PHYS); }
static int deshacer(void) { nc = nno = 0; recorrer("ante", 3); recorrer("nada", 4); printf(nno ? "Volví atrás, pero %d archivos no se pudieron.\n" : "Volví todo a como estaba antes.\n", nno); return nno ? 1 : 0; }
int main(int argc, char **argv) {
    if (argc < 3 || geteuid()) { fputs("uso (root): octo-solucion probar|aplicar|deshacer CARPETA\n", stderr); return 2; }
    if (!realpath(argv[2], D) || strncmp(D, "/run/octopus/soluciones/", 24) || strlen(D) > 200) { if (strncmp(D, "/data/octopus/soluciones/", 25)) { puts("Esa carpeta no es de una solución."); return 2; } }
    snprintf(CB, sizeof CB, "%.200s/cambios", D); umask(022); setvbuf(stdout, NULL, _IOLBF, 0);
    if (!strcmp(argv[1], "probar")) return probar();
    if (!strcmp(argv[1], "deshacer")) return deshacer();
    if (strcmp(argv[1], "aplicar")) return 2;
    char b[400]; snprintf(b, sizeof b, "%s/bien", D); if (access(b, F_OK)) { puts("Esa solución no pasó la prueba: no la aplico."); return 1; }
    snprintf(b, sizeof b, "rm -rf '%s/ante' '%s/nada'", CB, CB); if (system(b)) {}
    recorrer("pone", 1); recorrer("saca", 2);
    if (nno) { printf("No pude con %d archivos, así que vuelvo atrás.\n", nno); deshacer(); return 1; }
    printf("Listo: %d archivo%s como en la prueba. Si no te sirve, decime: deshacé la solución.\n", nc, nc == 1 ? " quedó" : "s quedaron"); return 0;
}
