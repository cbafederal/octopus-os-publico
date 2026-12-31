/* octo-persist: identidad persistente de OCTOPUS en el pendrive.
 * montar  : busca el pendrive de arranque (ISO híbrida) y monta su partición OCTODATA en /data.
 *           Además importa la configuración de un archivo octopus.txt en cualquier pendrive (FAT).
 * crear   : crea la partición OCTODATA (FAT32) en el espacio libre del pendrive de arranque.
 * revisar : el pendrive se cerró para escritura: suelta /data, lo revisa con fsck.vfat, prueba que devuelva lo que se le escribe y recién ahí lo abre.
 * Nunca toca discos internos: solo dispositivos USB, y para escribir solo el pendrive que contiene la ISO. */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fs.h>
#include <linux/blkpg.h>
#include <stdarg.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <signal.h>
#include <ctype.h>
#include <time.h>
#include <unistd.h>
static void msleep(int ms) { poll(NULL, 0, ms); }

#define LABEL "OCTODATA   "
static const char *VFAT_OPTS = "utf8,shortname=mixed,flush,fmask=0077,dmask=0077";

static void dbg(const char *fmt, ...) {
    FILE *f = fopen("/run/octopus/persist.log", "a"); if (!f) return;
    struct timespec ts; clock_gettime(CLOCK_BOOTTIME, &ts);
    fprintf(f, "%ld.%03ld ", (long)ts.tv_sec, ts.tv_nsec / 1000000);
    va_list ap; va_start(ap, fmt); vfprintf(f, fmt, ap); va_end(ap); fputc('\n', f); fclose(f);
}
static int is_usb(const char *dev) {
    char p[64], l[512]; snprintf(p, sizeof p, "/sys/block/%s", dev);
    ssize_t n = readlink(p, l, sizeof l - 1);
    if (n <= 0) return 0;
    l[n] = 0;
    return strstr(l, "/usb") != NULL;
}
static int has_iso(const char *dev) {
    char p[64], b[8]; snprintf(p, sizeof p, "/dev/%s", dev);
    int fd = open(p, O_RDONLY | O_CLOEXEC); if (fd < 0) return 0;
    ssize_t rr = pread(fd, b, 6, 32768);
    int ok = rr == 6 && !memcmp(b + 1, "CD001", 5);
    dbg("has_iso %s read=%zd errno=%d ok=%d", dev, rr, errno, ok);
    close(fd);
    return ok;
}
static int fat_label(const char *part, char *label) {
    char p[64]; unsigned char b[512]; snprintf(p, sizeof p, "/dev/%s", part);
    int fd = open(p, O_RDONLY | O_CLOEXEC); if (fd < 0) return 0;
    int ok = pread(fd, b, 512, 0) == 512 && b[510] == 0x55 && b[511] == 0xAA;
    close(fd);
    if (!ok) return 0;
    if (!memcmp(b + 82, "FAT32", 5)) { memcpy(label, b + 71, 11); label[11] = 0; if (!memcmp(b + 3, "OCTOPUS ", 8) && !memcmp(label, "NO NAME", 7)) strcpy(label, LABEL); return 32; }      /* fsck.vfat le borra el nombre: la marca de quien la formateó queda */
    if (!memcmp(b + 54, "FAT1", 4)) { memcpy(label, b + 43, 11); label[11] = 0; return 16; }
    return 0;
}
static long long sectors(const char *dev) {
    char p[64], v[32] = ""; snprintf(p, sizeof p, "/sys/block/%s/size", dev);
    FILE *f = fopen(p, "r"); if (f) { if (!fgets(v, sizeof v, f)) v[0] = 0; fclose(f); }
    return atoll(v);
}
static void part_name(const char *disk, int n, char *out, size_t sz) { snprintf(out, sz, "%s%s%d", disk, (disk[strlen(disk) - 1] >= '0' && disk[strlen(disk) - 1] <= '9') ? "p" : "", n); }
/* El disco que está detrás de /mnt/medio (la ISO abierta por un loop en el initramfs). 0 = encontrado, -1 = hay medio pero no se sabe cuál es, 1 = no hay /mnt/medio (base vieja) */
static int medio_disk(char *out) {
    char l[1024], loop[32] = "", p[96], b[128] = ""; FILE *f = fopen("/proc/mounts", "r"); int hay = 0;
    while (f && fgets(l, sizeof l, f)) { char d[256], m[256]; if (sscanf(l, "%255s %255s", d, m) == 2 && !strcmp(m, "/mnt/medio")) { hay = 1; loop[0] = 0; if (!strncmp(d, "/dev/", 5)) snprintf(loop, sizeof loop, "%.31s", d + 5); } }
    if (f) fclose(f);
    if (!hay) return 1;
    snprintf(b, sizeof b, "/dev/%s", loop);
    if (!strncmp(loop, "loop", 4)) { b[0] = 0; snprintf(p, sizeof p, "/sys/block/%s/loop/backing_file", loop); if ((f = fopen(p, "r"))) { if (!fgets(b, sizeof b, f)) b[0] = 0; fclose(f); } }
    b[strcspn(b, "\n")] = 0; char *n = strrchr(b, '/'); n = n ? n + 1 : b;
    dbg("medio: loop=%s disco=%s", loop, n);
    if (!*n || strchr(n, ' ') || strlen(n) > 30) return -1;       /* "sda (deleted)": lo sacaron y lo volvieron a enchufar */
    snprintf(out, 32, "%s", n); return 0;
}
/* El pendrive que arrancó y ningún otro. Si no se puede saber cuál fue, no se elige: escribir en el equivocado borra cosas. */
static int find_boot_disk(char *out) {
    int r = medio_disk(out); if (r < 0) return -1;
    if (!r) { for (int t = 0; t < 16; t++) { if (!strncmp(out, "sd", 2) && is_usb(out) && has_iso(out)) return 0; if (strncmp(out, "sd", 2)) break; msleep(500); } return -1; }
    for (int t = 0; t < 16; t++) {
        DIR *d = opendir("/sys/block"); struct dirent *e; int n = 0;
        while (d && (e = readdir(d))) if (!strncmp(e->d_name, "sd", 2) && is_usb(e->d_name) && has_iso(e->d_name) && !n++) snprintf(out, 32, "%.31s", e->d_name);
        if (d) closedir(d);
        if (n) return n == 1 ? 0 : -1;
        msleep(500); /* el USB tarda unos segundos en aparecer */
    }
    return -1;
}
static void status(const char *fmt, ...) {
    FILE *f = fopen("/run/octopus/persist.txt", "w"); if (!f) return;
    va_list ap; va_start(ap, fmt); vfprintf(f, fmt, ap); va_end(ap);
    fputc('\n', f); fclose(f);
}

/* ---------- revisar la partición: un corte de luz deja el FAT marcado como "sin cerrar" y Linux lo cierra para escritura al primer error ---------- */
#define VFLAGS (MS_NOSUID | MS_NODEV | MS_NOEXEC | MS_NOATIME)
static int correr(char *const a[], int seg) {                          /* código de salida, o -1 si no está o no terminó a tiempo (un pendrive que falla puede colgarse) */
    pid_t h = fork(); if (h < 0) return -1;
    if (!h) { int f = open("/run/octopus/revisar.log", O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644); if (f >= 0) { dup2(f, 1); dup2(f, 2); } execvp(a[0], a); _exit(127); }
    for (int i = 0, st; i < seg * 10; i++) { pid_t r = waitpid(h, &st, WNOHANG); if (r == h) return WIFEXITED(st) && WEXITSTATUS(st) != 127 ? WEXITSTATUS(st) : -1; msleep(100); }
    kill(h, SIGKILL); return -1;
}
static int montada(const char *dev) {
    FILE *f = fopen("/proc/mounts", "r"); char l[1200], d[300]; int n = 0;
    while (f && fgets(l, sizeof l, f)) if (sscanf(l, "%299s", d) == 1 && !strcmp(d, dev)) n++;
    if (f) fclose(f);
    return n;
}
/* sin cerrar bien (o con errores anotados), o con la primera hoja rota y la copia sana */
static int hay_que_revisar(const char *part) {
    char p[64]; unsigned char b[512], c[512]; snprintf(p, sizeof p, "/dev/%s", part); int fd = open(p, O_RDONLY | O_CLOEXEC); if (fd < 0) return 0;
    int r = pread(fd, b, 512, 0) == 512, s = pread(fd, c, 512, 6 * 512) == 512; close(fd);
    int sana = r && b[510] == 0x55 && b[511] == 0xAA && !memcmp(b + 82, "FAT32", 5), copia = s && c[510] == 0x55 && c[511] == 0xAA && !memcmp(c + 82, "FAT32", 5) && !memcmp(c + 3, "OCTOPUS ", 8);
    return sana ? !memcmp(b + 3, "OCTOPUS ", 8) && (b[65] & 1) : copia ? 2 : 0;
}
/* 0 = estaba bien, 1 = tenía errores y quedó corregida, -1 = no se pudo. Nunca con la partición montada. */
static int revisar_fat(const char *part) {
    char dev[48], lab[16] = ""; snprintf(dev, sizeof dev, "/dev/%s", part); if (montada(dev)) return -1;
    if (hay_que_revisar(part) == 2) { unsigned char c[512]; int fd = open(dev, O_RDWR | O_CLOEXEC | O_SYNC); if (fd < 0) return -1; int ok = pread(fd, c, 512, 6 * 512) == 512 && pwrite(fd, c, 512, 0) == 512; close(fd); if (!ok) return -1; dbg("%s: repuse la primera hoja con su copia", part); }
    char *ver[] = {"fsck.vfat", "-n", dev, NULL}, *arr[] = {"fsck.vfat", "-a", dev, NULL}, *nom[] = {"fatlabel", dev, "OCTODATA", NULL};
    int r = correr(arr, 300); dbg("fsck.vfat -a %s = %d", part, r); if (r != 0 && r != 1) return -1;
    int fd = open(dev, O_RDONLY | O_CLOEXEC); unsigned char b[512]; int sin = fd < 0 || pread(fd, b, 512, 0) != 512 || memcmp(b + 71, LABEL, 11); if (fd >= 0) close(fd);
    if (sin) correr(nom, 60);
    if (correr(ver, 300) != 0) { correr(arr, 300); if (correr(ver, 300) != 0) return -1; }
    if (fat_label(part, lab) != 32 || strcmp(lab, LABEL)) return -1;
    return r;
}
/* Hay pendrives que dicen tener más lugar del que tienen, o que ya no graban: aceptan todo y devuelven otra cosa. Se escribe en 12 lugares, se lee y se deja como estaba.
 * Guardar y reponer lo que había importa: en uno falso, escribir lejos pisa el principio. 0 = devuelve lo que se le escribe. */
static int miente(const char *dev, long long base, long long sectores, long long *desde) {      /* solo adentro de [base, base + sectores): el sistema que está andando no se toca */
    int fd = open(dev, O_RDWR | O_CLOEXEC | O_SYNC | O_DIRECT); enum { N = 12, T = 4096 }; unsigned char *m, *an, *lee; long long pos[N]; int mal = -1, hechos = 0;
    if (fd < 0) return 0;
    if (posix_memalign((void **)&m, T, T) || posix_memalign((void **)&lee, T, T) || posix_memalign((void **)&an, T, N * T)) { close(fd); return 0; }
    unsigned sem = (unsigned)time(0) ^ (unsigned)getpid();
    for (int i = 0; i < N; i++) { pos[i] = (base * 512 + T - 1) / T * T + (sectores * 512 / T - 2) * (i + 1) / N * T; if (pread(fd, an + i * T, T, pos[i]) != T) { mal = i; break; } for (int k = 0; k < T; k++) m[k] = (unsigned char)((sem * (unsigned)(i + 7) + (unsigned)k * 31u) >> (k % 13)); hechos = i + 1; if (pwrite(fd, m, T, pos[i]) != T) { mal = i; break; } }
    fsync(fd); ioctl(fd, BLKFLSBUF, 0);
    for (int i = 0; i < N && mal < 0; i++) { for (int k = 0; k < T; k++) m[k] = (unsigned char)((sem * (unsigned)(i + 7) + (unsigned)k * 31u) >> (k % 13)); if (pread(fd, lee, T, pos[i]) != T || memcmp(m, lee, T)) mal = i; }
    for (int i = hechos - 1; i >= 0; i--) if (pwrite(fd, an + i * T, T, pos[i]) != T && mal < 0) mal = i;      /* al revés: gana lo que había primero */
    fsync(fd); close(fd); free(m); free(an); free(lee); if (mal >= 0 && desde) *desde = pos[mal]; if (mal >= 0) dbg("%s no devuelve lo que se le escribe en el byte %lld", dev, pos[mal]);
    return mal >= 0;
}

/* Tipo de sistema de archivos legible para importar: vfat, exfat o ntfs3 */
static const char *fs_type(const char *part) {
    char p[64]; unsigned char b[512]; snprintf(p, sizeof p, "/dev/%s", part);
    int fd = open(p, O_RDONLY | O_CLOEXEC); if (fd < 0) return NULL;
    ssize_t r = pread(fd, b, 512, 0); close(fd);
    if (r != 512) return NULL;
    if (!memcmp(b + 3, "EXFAT   ", 8)) return "exfat";
    if (!memcmp(b + 3, "NTFS    ", 8)) return "ntfs3";
    if (b[510] == 0x55 && b[511] == 0xAA && (!memcmp(b + 82, "FAT32", 5) || !memcmp(b + 54, "FAT1", 4))) return "vfat";
    return NULL;
}
/* Lee un octopus.txt ya accesible y agrega valores reconocidos a importado.txt */
static int import_file(const char *path, const char *origin) {
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    FILE *o = fopen("/run/octopus/importado.txt", "a");
    char l[700]; int n = 0;
    while (o && fgets(l, sizeof l, f)) {
        char *s = l;
        while (*s == ' ' || *s == '\t' || (unsigned char)*s == 0xEF || (unsigned char)*s == 0xBB || (unsigned char)*s == 0xBF) s++;
        s[strcspn(s, "\r\n")] = 0;
        for (size_t k = strlen(s); k && (s[k - 1] == ' ' || s[k - 1] == '\t'); k--) s[k - 1] = 0;
        if (!*s || *s == '#') continue;
        if (!strchr(s, '=')) {
            if (!strncmp(s, "gsk_", 4)) { fprintf(o, "ia_clave=%s\nia_proveedor=groq\n", s); n++; }
            else if (!strncmp(s, "sk-or-", 6)) { fprintf(o, "ia_clave=%s\nia_proveedor=openrouter\n", s); n++; }
            continue;
        }
        if (!strncmp(s, "ia_", 3) || !strncmp(s, "ntfy_", 5) || !strncmp(s, "teclado=", 8)) { fprintf(o, "%s\n", s); n++; }
    }
    if (o) fclose(o);
    fclose(f);
    dbg("importado %d valores de %s (%s)", n, path, origin);
    FILE *a = fopen("/run/octopus/registro.log", "a");
    if (a) { fprintf(a, "importacion\t%d valores desde %s\n", n, origin); fclose(a); }
    return n;
}

/* octo-persist clave: busca una clave gsk_… en los .txt sueltos (hasta 64 KB) de los pendrives y la muestra. Solo lee.
 * Sale con 0 si la encontró, 1 si no está y 2 si no hay ningún pendrive. */
static int clave_en(const char *dir) {
    DIR *d = opendir(dir); struct dirent *e; int si = 0;
    while (d && !si && (e = readdir(d))) {
        size_t l = strlen(e->d_name); if (l < 5 || strcasecmp(e->d_name + l - 4, ".txt")) continue;
        char p[600]; struct stat s; snprintf(p, sizeof p, "%s/%s", dir, e->d_name); int fd = open(p, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK); if (fd < 0) continue;
        static char t[65537]; ssize_t n = fstat(fd, &s) || !S_ISREG(s.st_mode) || s.st_size > 65536 ? 0 : read(fd, t, 65536); close(fd); if (n <= 0) continue;
        size_t m = 0; for (ssize_t i = 0; i < n; i++) if (t[i]) t[m++] = t[i];          /* el Bloc de notas puede guardar en UTF-16 */
        t[m] = 0;
        for (char *q = t; !si && (q = strstr(q, "gsk_")); q += 4) { size_t k = 4 + strspn(q + 4, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789"); if (k >= 24 && k <= 204) { printf("%.*s\n", (int)k, q); si = 1; } }
        memset(t, 0, sizeof t);
    }
    if (d) closedir(d);
    return si;
}
static int clave_dev(const char *part) {
    char dev[48]; const char *t = fs_type(part); if (!t) return 0;
    snprintf(dev, sizeof dev, "/dev/%s", part); mkdir("/mnt/imp", 0700);
    if (mount(dev, "/mnt/imp", t, MS_RDONLY | MS_NOSUID | MS_NODEV | MS_NOEXEC, !strcmp(t, "vfat") ? VFAT_OPTS : NULL)) return 0;
    int r = clave_en("/mnt/imp"); umount("/mnt/imp"); return r;
}
static int clave(void) {
    const char *pr = getenv("OCTO_CLAVE_DIR"); if (pr) return !clave_en(pr);           /* pruebas */
    int usb = 0; struct dirent *e; if (clave_en("/data")) return 0;
    DIR *m = opendir("/media"); while (m && (e = readdir(m))) if (e->d_name[0] != '.') { char p[300]; snprintf(p, sizeof p, "/media/%s", e->d_name); usb = 1; if (clave_en(p)) { closedir(m); return 0; } }      /* los que ya están abiertos en Archivos: no se pueden montar otra vez */
    if (m) closedir(m);
    DIR *d = opendir("/sys/block");
    while (d && (e = readdir(d))) {
        if (strncmp(e->d_name, "sd", 2) || !is_usb(e->d_name)) continue;
        usb = 1; if (clave_dev(e->d_name)) { closedir(d); return 0; }
        for (int n = 1; n <= 8; n++) { char p[40]; part_name(e->d_name, n, p, sizeof p); if (clave_dev(p)) { closedir(d); return 0; } }
    }
    if (d) closedir(d);
    return usb ? 1 : 2;
}

/* Importa claves conocidas de octopus.txt (pendrive con FAT) a /run/octopus/importado.txt */
static void import_from(const char *dev, const char *type) {
    mkdir("/mnt/imp", 0700);
    if (mount(dev, "/mnt/imp", type, MS_RDONLY | MS_NOSUID | MS_NODEV | MS_NOEXEC, !strcmp(type, "vfat") ? VFAT_OPTS : NULL)) { dbg("no pude montar %s (%s) errno=%d", dev, type, errno); return; }
    const char *names[] = {"/mnt/imp/octopus.txt", "/mnt/imp/OCTOPUS.TXT", "/mnt/imp/Octopus.txt", "/mnt/imp/octopus.txt.txt", "/mnt/imp/OCTOPUS.txt", NULL};
    int found = 0;
    for (int i = 0; names[i] && !found; i++) if (import_file(names[i], dev) >= 0) found = 1;
    if (!found) dbg("%s (%s) montado: no hay octopus.txt", dev, type);
    umount("/mnt/imp");
}

static int montar(void) {
    char disk[32], cl[2048] = "";
    mkdir("/data", 0700);
    unlink("/run/octopus/importado.txt");
    { FILE *f = fopen("/proc/cmdline", "r"); if (f) { if (!fgets(cl, sizeof cl, f)) cl[0] = 0; fclose(f); } }
    if (strstr(cl, "octopus.limpio")) { status("estado=limpio"); return 0; }      /* «arrancar limpio»: lo guardado no se lee ni se toca */
    /* 1. importar octopus.txt desde cualquier pendrive con FAT (solo lectura) */
    /* esperar a que la lista de pendrives USB se estabilice (máx. ~8 s) */
    int last = -1, stable = 0;
    for (int t = 0; t < 32 && stable < 6; t++) {
        DIR *d = opendir("/sys/block"); struct dirent *e; int cnt = 0;
        while (d && (e = readdir(d))) if (!strncmp(e->d_name, "sd", 2) && is_usb(e->d_name)) cnt++;
        if (d) closedir(d);
        if (cnt == last && cnt > 0) stable++; else stable = 0;
        dbg("usb count=%d stable=%d", cnt, stable);
        last = cnt;
        msleep(250);
    }
    DIR *d = opendir("/sys/block"); struct dirent *e;
    while (d && (e = readdir(d))) {
        if (strncmp(e->d_name, "sd", 2) || !is_usb(e->d_name)) continue;
        for (int n = 1; n <= 8; n++) {
            char part[40], lab[16] = "", dev[48]; part_name(e->d_name, n, part, sizeof part);
            const char *t = fs_type(part);
            if (!t) continue;
            fat_label(part, lab);
            if (!strcmp(lab, LABEL)) continue; /* OCTODATA se lee después, ya montada */
            snprintf(dev, sizeof dev, "/dev/%s", part);
            import_from(dev, t);
        }
        /* pendrive formateado sin particiones */
        char dev[48]; const char *t = fs_type(e->d_name);
        if (t) { snprintf(dev, sizeof dev, "/dev/%s", e->d_name); import_from(dev, t); }
    }
    if (d) closedir(d);
    /* instalado en el disco (octo-instalar): la raíz entera es persistente, no hace falta OCTODATA */
    if (!access("/run/octopus/instalado", F_OK)) {
        mkdir("/data/octopus", 0700); struct statvfs s; statvfs("/data", &s);
        status("estado=montado disco=interno particion=OCTOSISTEMA libre_mb=%llu", (unsigned long long)s.f_bavail * s.f_frsize / 1048576);
        return 0;
    }
    /* 2. montar OCTODATA del pendrive de arranque */
    if (find_boot_disk(disk)) { status("estado=sin_usb"); return 1; }
    for (int n = 1; n <= 4; n++) {
        char part[40], lab[16], dev[48]; part_name(disk, n, part, sizeof part);
        if (hay_que_revisar(part) != 2 && (fat_label(part, lab) != 32 || strcmp(lab, LABEL))) continue;
        snprintf(dev, sizeof dev, "/dev/%s", part);
        int rev = 0, ro = 0; if (!montada(dev) && hay_que_revisar(part)) {
            rev = revisar_fat(part); FILE *f = fopen("/run/octopus/pendrive.txt", "w"); if (f) { fprintf(f, "%d\n", rev); fclose(f); }      /* lo cuenta octo-cuida */
            ro = rev < 0;
        }
        if (mount(dev, "/data", "vfat", VFLAGS | (ro ? MS_RDONLY : 0), VFAT_OPTS)) { status("estado=error_montaje disco=%s error=%d", disk, errno); return 1; }
        if (ro) { status("estado=solo_lectura disco=%s particion=%s", disk, part); return 0; }
        mkdir("/data/octopus", 0700);
        struct statvfs s; statvfs("/data", &s);
        /* también acepta octopus.txt dentro de OCTODATA (editable desde Windows), leído directo */
        const char *names[] = {"/data/octopus.txt", "/data/OCTOPUS.TXT", "/data/Octopus.txt", "/data/octopus.txt.txt", NULL};
        int found = 0;
        for (int i = 0; names[i] && !found; i++) if (import_file(names[i], "OCTODATA") >= 0) found = 1;
        if (!found) dbg("OCTODATA: no hay octopus.txt");
        status("estado=montado disco=%s particion=%s libre_mb=%llu", disk, part, (unsigned long long)s.f_bavail * s.f_frsize / 1048576);
        return 0;
    }
    long long total = sectors(disk);
    status("estado=sin_particion disco=%s libre_mb=%lld", disk, (total - 18432) / 2048);
    return 2;
}

/* ---------- formateo FAT32 propio ---------- */
static int wr(int fd, const void *b, size_t n, off_t off) { return pwrite(fd, b, n, off) == (ssize_t)n ? 0 : -1; }
static int mkfat32(const char *dev, uint32_t total, uint32_t hidden) {
    int fd = open(dev, O_RDWR | O_CLOEXEC | O_SYNC);
    if (fd < 0) return -1;
    uint32_t spc = total < 16777216 ? 8 : total < 33554432 ? 16 : total < 67108864 ? 32 : 64;
    uint32_t rsv = 32, nf = 2;
    uint32_t tmp1 = total - rsv, tmp2 = (256 * spc + nf) / 2;
    uint32_t fatsz = (tmp1 + tmp2 - 1) / tmp2;
    unsigned char bs[512] = {0}, fsi[512] = {0}, zero[65536] = {0};
    bs[0] = 0xEB; bs[1] = 0x58; bs[2] = 0x90; memcpy(bs + 3, "OCTOPUS ", 8);
    bs[11] = 0x00; bs[12] = 0x02; bs[13] = (unsigned char)spc; bs[14] = (unsigned char)rsv; bs[16] = (unsigned char)nf;
    bs[21] = 0xF8; bs[24] = 63; bs[26] = 255;
    memcpy(bs + 28, &hidden, 4); memcpy(bs + 32, &total, 4); memcpy(bs + 36, &fatsz, 4);
    uint32_t v = 2; memcpy(bs + 44, &v, 4);
    bs[48] = 1; bs[50] = 6; bs[64] = 0x80; bs[66] = 0x29;
    v = (uint32_t)time(0); memcpy(bs + 67, &v, 4);
    memcpy(bs + 71, LABEL, 11); memcpy(bs + 82, "FAT32   ", 8);
    bs[510] = 0x55; bs[511] = 0xAA;
    v = 0x41615252; memcpy(fsi, &v, 4); v = 0x61417272; memcpy(fsi + 484, &v, 4);
    v = (total - rsv - nf * fatsz) / spc - 1; memcpy(fsi + 488, &v, 4); v = 3; memcpy(fsi + 492, &v, 4);
    v = 0xAA550000; memcpy(fsi + 508, &v, 4);
    int err = 0;
    for (uint32_t s = 0; s < rsv; s += 128) err |= wr(fd, zero, 65536, (off_t)s * 512);
    for (uint32_t f = 0; f < nf; f++) {
        off_t base = (off_t)(rsv + f * fatsz) * 512;
        for (uint32_t s = 0; s < fatsz; s += 128) err |= wr(fd, zero, (size_t)((fatsz - s < 128 ? fatsz - s : 128) * 512), base + (off_t)s * 512);
        uint32_t ent[3] = {0x0FFFFFF8, 0x0FFFFFFF, 0x0FFFFFFF};
        err |= wr(fd, ent, 12, base);
    }
    err |= wr(fd, zero, spc * 512, (off_t)(rsv + nf * fatsz) * 512);
    unsigned char raiz[32] = {0}; memcpy(raiz, LABEL, 11); raiz[11] = 0x08; raiz[24] = 0x21; raiz[25] = 0x5C; err |= wr(fd, raiz, 32, (off_t)(rsv + nf * fatsz) * 512);      /* el nombre va también acá: si no, fsck.vfat lo borra */
    /* las hojas que dicen "esto es OCTODATA" van al final: si se corta la luz a la mitad, no parece terminada */
    err |= fsync(fd) | wr(fd, fsi, 512, 512) | wr(fd, fsi, 512, 7 * 512) | wr(fd, bs, 512, 6 * 512) | wr(fd, bs, 512, 0);
    fsync(fd); close(fd);
    return err;
}

/* otro pendrive con la misma ISO y tampoco preparado: ni GRUB ni el sistema pueden saber cuál de los dos arrancó */
static int hay_gemelo(const char *disk) {
    char a[17] = "", b[17] = "", p[64], x[32], l[64]; int si = 0; snprintf(p, sizeof p, "/dev/%s", disk);
    int fd = open(p, O_RDONLY | O_CLOEXEC); if (fd < 0) return 0;
    if (pread(fd, a, 16, 33598) != 16) a[0] = 0;
    close(fd);
    DIR *d = opendir("/sys/block"); struct dirent *e;
    while (!si && d && (e = readdir(d))) {
        if (strncmp(e->d_name, "sd", 2) || !strcmp(e->d_name, disk) || !has_iso(e->d_name)) continue;
        snprintf(p, sizeof p, "/dev/%.31s", e->d_name); if ((fd = open(p, O_RDONLY | O_CLOEXEC)) < 0) continue;
        if (pread(fd, b, 16, 33598) != 16) b[0] = 0;
        close(fd); snprintf(x, sizeof x, "%.28s3", e->d_name); l[0] = 0;
        si = a[0] && !memcmp(a, b, 16) && !(fat_label(x, l) && !strncmp(l, "OCTODATA", 8));
    }
    if (d) closedir(d);
    return si;
}
#define DUDA "/run/octopus/guardar-duda.txt"
/* Una partición al final del pendrive sin terminar de preparar (se cortó la luz, o falló): 1 = vacía, 0 = tiene algo que no se reconoce */
static int esta_vacia(const char *part) {
    char p[64]; static unsigned char b[16384]; snprintf(p, sizeof p, "/dev/%s", part); int fd = open(p, O_RDONLY | O_CLOEXEC); if (fd < 0) return 0;
    ssize_t n = pread(fd, b, sizeof b, 0); close(fd); if (n != sizeof b) return 0;
    for (size_t i = 0; i < sizeof b; i++) if (b[i]) return 0;
    return 1;
}
static int crear(int terminar) {
    char disk[32], dev[48], cl[2048] = ""; unlink(DUDA);
    { FILE *f = fopen("/proc/cmdline", "r"); if (f) { if (!fgets(cl, sizeof cl, f)) cl[0] = 0; fclose(f); } }
    if (strstr(cl, "octopus.limpio")) { printf("Arrancaste en limpio, así que no toco lo guardado. Reiniciá y elegí el arranque de siempre.\n"); return 1; }
    if (find_boot_disk(disk)) { printf("No puedo asegurar cuál es el pendrive que arrancó, así que no escribí en ninguno. Si lo sacaste y lo volviste a enchufar, reiniciá. Si arrancaste desde un CD, ahí no se puede guardar.\n"); return 1; }
    if (hay_gemelo(disk)) { printf("Hay dos pendrives iguales de OCTOPUS y no puedo saber cuál arrancó, así que no escribí en ninguno. Apagá, sacá uno y volvé a prender.\n"); return 1; }
    snprintf(dev, sizeof dev, "/dev/%s", disk);
    int fd = open(dev, O_RDWR | O_CLOEXEC | O_SYNC);
    unsigned char mbr[512];
    if (fd < 0 || pread(fd, mbr, 512, 0) != 512 || mbr[510] != 0x55 || mbr[511] != 0xAA) { printf("No pude leer la tabla de particiones de %s.\n", disk); return 1; }
    uint32_t end = 0, n_med = 0; int slot = -1, med = -1; unsigned char otro = 0;
    /* ¿quedó una a medio preparar de otra vez? Las que arma OCTOPUS son FAT32 (0x0C) con estos bytes, después de todo lo demás */
    for (int i = 0; i < 4; i++) { unsigned char *p = mbr + 446 + 16 * i; if (p[4] == 0x0C && p[1] == 0xFE && p[2] == 0xFF && p[3] == 0xFF && p[5] == 0xFE && p[6] == 0xFF && p[7] == 0xFF) { med = i; memcpy(&n_med, p + 12, 4); } else if (p[4]) otro = p[4]; }
    if (med >= 0) {
        char part[40], lab[16] = "", pd[48]; part_name(disk, med + 1, part, sizeof part); snprintf(pd, sizeof pd, "/dev/%s", part);
        if (montada(pd)) { printf("Ya estoy guardando en este pendrive.\n"); close(fd); return 1; }
        if (hay_que_revisar(part) == 2 || (fat_label(part, lab) == 32 && !strcmp(lab, LABEL))) {      /* tiene lo guardado: nunca se formatea, se revisa y se abre */
            close(fd); int r = montar(); if (r == 0 && access("/data/octopus", W_OK) == 0) { printf("Ya estaba preparado: lo revisé y lo volví a abrir.\n"); return 0; }
            printf("Lo que tenías guardado está en este pendrive, pero no lo puedo abrir para escribir. No lo toco para no perderlo: enchufalo en otra PC, copiá lo que sirva y después grabalo de nuevo.\n"); return 1;
        }
        if (!terminar && !esta_vacia(part)) {
            FILE *f = fopen(DUDA, "w"); if (f) { fprintf(f, "%u\n", n_med / 2048); fclose(f); }
            printf("El pendrive ya tiene al final una partición de %u MB que quedó sin terminar o no reconozco. Para guardar ahí hay que prepararla de nuevo, y lo que tenga se pierde. Tocá «Sin guardar» en la barra y te lo pregunto.\n", n_med / 2048); close(fd); return 4;
        }
    }
    for (int i = 0; i < 4; i++) {
        if (i == med) continue;
        unsigned char *p = mbr + 446 + 16 * i;
        uint32_t st, n; memcpy(&st, p + 8, 4); memcpy(&n, p + 12, 4);
        if (p[4] == 0) { if (slot < 0) slot = i; continue; }
        if (p[4] == 0xEE) { printf("El pendrive usa tabla GPT: no la modifico para no romper el arranque.\n"); close(fd); return 1; }
        if (st + n > end) end = st + n;
    }
    uint32_t iso_blocks; if (pread(fd, &iso_blocks, 4, 32768 + 80) == 4 && iso_blocks * 4 > end) end = iso_blocks * 4;
    uint32_t start = (end + 2047) / 2048 * 2048; if (med >= 0) { uint32_t s; memcpy(&s, mbr + 446 + 16 * med + 8, 4); if (s >= start) start = s; else med = -2; slot = med; }
    long long total = sectors(disk);
    long long size = total - start;
    if (size > 0xFFFFFFFFLL) size = 0xFFFFFFFFLL;
    if (slot < 0) { printf("La tabla de este pendrive no tiene lugar para otra partición, o las que hay se pisan. Grabalo de nuevo con Rufus en modo Imagen DD.\n"); close(fd); return 1; }
    if (size < 2048LL * 300) { if (total / 2048 < 3900) printf("El pendrive es chico: quedan %lld MB libres y hacen falta 300. Tiene que ser de 4 GB o más.\n", size > 0 ? size / 2048 : 0); else printf("El resto del pendrive ya está ocupado por otra partición (tipo %02X) que no es de OCTOPUS, y no la toco. Para usarlo entero, grabalo de nuevo con Rufus en modo Imagen DD.\n", otro); close(fd); return 1; }
    { char todo[48]; long long d = 0; snprintf(todo, sizeof todo, "/dev/%s", disk); if (miente(todo, start, size, &d)) { printf("Este pendrive no devuelve lo que se le escribe (falla cerca de los %lld MB). Está roto o es falso: dice tener más lugar del que tiene. No guardo ahí para que no pierdas nada. Usá otro.\n", d >> 20); close(fd); return 1; } }
    unsigned char *p = mbr + 446 + 16 * slot;
    memset(p, 0, 16);
    p[1] = 0xFE; p[2] = 0xFF; p[3] = 0xFF; p[4] = 0x0C; p[5] = 0xFE; p[6] = 0xFF; p[7] = 0xFF;
    uint32_t sz = (uint32_t)size; memcpy(p + 8, &start, 4); memcpy(p + 12, &sz, 4);
    if (pwrite(fd, mbr, 512, 0) != 512) { printf("No pude escribir la tabla de particiones.\n"); close(fd); return 1; }
    fsync(fd);
    if (ioctl(fd, BLKRRPART, 0)) {               /* disco en uso (base Alpine: la ISO está montada): agregar solo la partición nueva */
        struct blkpg_partition bp = {0};
        bp.start = (long long)start * 512; bp.length = (long long)sz * 512; bp.pno = slot + 1;
        struct blkpg_ioctl_arg ba = {0}; ba.op = BLKPG_ADD_PARTITION; ba.datalen = sizeof bp; ba.data = &bp;
        if (ioctl(fd, BLKPG, &ba)) dbg("BLKPG falló errno=%d", errno);
    }
    close(fd);
    char part[40], pdev[48]; part_name(disk, slot + 1, part, sizeof part); snprintf(pdev, sizeof pdev, "/dev/%s", part);
    /* al cerrar el disco recién escrito, udev vuelve a leer la tabla: la partición desaparece un instante y vuelve. Hay que esperar a que termine, o queda creada y sin formatear */
    char *quieto[] = {"udevadm", "settle", "--timeout=15", NULL}; msleep(300); correr(quieto, 20);
    struct stat st; for (int t = 0; t < 40 && stat(pdev, &st); t++) msleep(250);
    { char l[16] = ""; int mal = 1; for (int v = 0; v < 3 && mal; v++) { if (v) { dbg("preparar %s: reintento %d", part, v); msleep(1000); correr(quieto, 20); } l[0] = 0; mal = mkfat32(pdev, sz, start); for (int t = 0; t < 20 && !mal && fat_label(part, l) != 32; t++) msleep(250); if (strcmp(l, LABEL)) mal = 1; }
      correr(quieto, 20); if (mal) { printf("El pendrive no dejó terminar de prepararlo. Puede estar fallando: probá de nuevo o usá otro.\n"); return 1; } }
    FILE *a = fopen("/run/octopus/registro.log", "a");
    if (a) { fprintf(a, "persistencia.crear\t%s %u MB\n", part, sz / 2048); fclose(a); }
    printf("Partición OCTODATA creada en %s (%u MB).\n", part, sz / 2048);
    return montar() == 0 ? 0 : 1;
}

/* Los que usan /data y son de OCTOPUS se cierran un momento (octo-cuida los vuelve a abrir). Devuelve cuántos ajenos quedan usándolo. */
static int soltar(void) {
    int ajenos = 0; DIR *d = opendir("/proc"); struct dirent *e;
    while (d && (e = readdir(d))) {
        if (!isdigit((unsigned char)e->d_name[0])) continue;
        int pid = atoi(e->d_name), usa = 0; char p[300], l[600], c[600] = ""; if (pid <= 1 || pid == getpid() || pid == getppid()) continue;
        snprintf(p, sizeof p, "/proc/%d/fd", pid); DIR *q = opendir(p); struct dirent *x;
        while (q && !usa && (x = readdir(q))) { snprintf(p, sizeof p, "/proc/%d/fd/%.40s", pid, x->d_name); ssize_t n = readlink(p, l, sizeof l - 1); if (n > 0) { l[n] = 0; usa = !strncmp(l, "/data/", 6) || !strcmp(l, "/data"); } }
        if (q) closedir(q);
        snprintf(p, sizeof p, "/proc/%d/cwd", pid); { ssize_t n = readlink(p, l, sizeof l - 1); if (n > 0) { l[n] = 0; usa |= !strncmp(l, "/data", 5); } }
        snprintf(p, sizeof p, "/proc/%d/maps", pid); FILE *f = usa ? NULL : fopen(p, "r"); while (f && !usa && fgets(l, sizeof l, f)) usa = strstr(l, " /data/") != NULL; if (f) fclose(f);
        if (!usa) continue;
        snprintf(p, sizeof p, "/proc/%d/cmdline", pid); if ((f = fopen(p, "r"))) { size_t n = fread(c, 1, sizeof c - 1, f); fclose(f); for (size_t i = 0; i < n; i++) if (!c[i]) c[i] = ' '; }
        if (strstr(c, "/octopus/") || strstr(c, "octo-") || strstr(c, "llama-server") || strstr(c, "/usr/libexec/iwd")) { dbg("cierro %d (%.80s) para revisar el pendrive", pid, c); kill(pid, SIGTERM); } else { dbg("%d (%.80s) usa /data", pid, c); ajenos++; }
    }
    if (d) closedir(d);
    return ajenos;
}
/* Sale con 0: estaba sano y quedó abierto · 1: tenía errores, corregidos, y quedó abierto · 3: está en uso, no se pudo revisar · 5: no se pudo corregir o no graba bien */
static int revisar(void) {
    char l[1200], d[300], m[300], t[60], dev[300] = "", *n; FILE *f = fopen("/proc/mounts", "r"); char ot[8][300]; int k = 0, no = 0;
    while (f && fgets(l, sizeof l, f)) if (sscanf(l, "%299s %299s %59s", d, m, t) == 3 && !strcmp(m, "/data") && !strcmp(t, "vfat")) strcpy(dev, d);
    if (f) rewind(f);
    while (f && dev[0] && fgets(l, sizeof l, f)) if (sscanf(l, "%299s %299s", d, m) == 2 && !strcmp(d, dev) && strcmp(m, "/data")) { if (!strcmp(m, "/mnt/sistema")) no = 1; else if (k < 8) strcpy(ot[k++], m); }
    if (f) fclose(f);
    if (strncmp(dev, "/dev/", 5) || no) return 3;      /* arrancó desde ahí mismo (una versión actualizada): solo se puede revisar al prender */
    n = dev + 5; sync(); int libre = 0;
    for (int i = 0; i < 12 && !libre; i++) { int aj = soltar(); while (k > 0 && !umount(ot[k - 1])) k--; if (!k && !umount("/data")) libre = 1; else if (aj && i > 5) break; else msleep(700); }
    if (!libre) return 3;
    long long s = 0; { char p[80], v[32] = ""; snprintf(p, sizeof p, "/sys/class/block/%.40s/size", n); FILE *g = fopen(p, "r"); if (g) { if (!fgets(v, sizeof v, g)) v[0] = 0; fclose(g); } s = atoll(v); }
    int mal = s > 4096 && miente(dev, 0, s, NULL), r = revisar_fat(n); if (mal || r < 0) { mount(dev, "/data", "vfat", VFLAGS | MS_RDONLY, VFAT_OPTS); return 5; }
    if (mount(dev, "/data", "vfat", VFLAGS, VFAT_OPTS)) return 5;
    int fd = open("/data/.octo-prueba", O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600), ok = fd >= 0 && write(fd, "x", 1) == 1 && !fsync(fd); if (fd >= 0) close(fd);
    unlink("/data/.octo-prueba"); return ok ? r : 5;
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    mkdir("/run/octopus", 0755);
    if (argc > 1 && !strcmp(argv[1], "crear")) return crear(argc > 2 && !strcmp(argv[2], "terminar"));
    if (argc > 1 && !strcmp(argv[1], "revisar")) return revisar();
    if (argc > 1 && !strcmp(argv[1], "montar")) return montar();
    if (argc > 1 && !strcmp(argv[1], "clave")) return clave();
    fprintf(stderr, "uso: octo-persist montar | crear [terminar] | revisar | clave\n");
    return 2;
}
