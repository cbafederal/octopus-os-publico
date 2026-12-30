/* octo-persist: identidad persistente de OCTOPUS en el pendrive.
 * montar  : busca el pendrive de arranque (ISO híbrida) y monta su partición OCTODATA en /data.
 *           Además importa la configuración de un archivo octopus.txt en cualquier pendrive (FAT).
 * crear   : crea la partición OCTODATA (FAT32) en el espacio libre del pendrive de arranque.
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
    if (!memcmp(b + 82, "FAT32", 5)) { memcpy(label, b + 71, 11); label[11] = 0; return 32; }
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
    int usb = 0; DIR *d = opendir("/sys/block"); struct dirent *e; if (clave_en("/data")) return 0;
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
    char disk[32];
    mkdir("/data", 0700);
    unlink("/run/octopus/importado.txt");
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
        if (fat_label(part, lab) != 32 || strcmp(lab, LABEL)) continue;
        snprintf(dev, sizeof dev, "/dev/%s", part);
        if (mount(dev, "/data", "vfat", MS_NOSUID | MS_NODEV | MS_NOEXEC | MS_NOATIME, VFAT_OPTS)) { status("estado=error_montaje disco=%s error=%d", disk, errno); return 1; }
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
    v = 0xFFFFFFFF; memcpy(fsi + 488, &v, 4); v = 3; memcpy(fsi + 492, &v, 4);
    v = 0xAA550000; memcpy(fsi + 508, &v, 4);
    int err = 0;
    for (uint32_t s = 0; s < rsv; s += 128) err |= wr(fd, zero, 65536, (off_t)s * 512);
    err |= wr(fd, bs, 512, 0) | wr(fd, fsi, 512, 512) | wr(fd, bs, 512, 6 * 512) | wr(fd, fsi, 512, 7 * 512);
    for (uint32_t f = 0; f < nf; f++) {
        off_t base = (off_t)(rsv + f * fatsz) * 512;
        for (uint32_t s = 0; s < fatsz; s += 128) err |= wr(fd, zero, (size_t)((fatsz - s < 128 ? fatsz - s : 128) * 512), base + (off_t)s * 512);
        uint32_t ent[3] = {0x0FFFFFF8, 0x0FFFFFFF, 0x0FFFFFFF};
        err |= wr(fd, ent, 12, base);
    }
    err |= wr(fd, zero, spc * 512, (off_t)(rsv + nf * fatsz) * 512);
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
static int crear(void) {
    char disk[32], dev[48];
    if (find_boot_disk(disk)) { printf("No puedo asegurar cuál es el pendrive que arrancó, así que no escribí en ninguno. Si lo sacaste y lo volviste a enchufar, reiniciá. Si arrancaste desde un CD, ahí no se puede guardar.\n"); return 1; }
    if (hay_gemelo(disk)) { printf("Hay dos pendrives iguales de OCTOPUS y no puedo saber cuál arrancó, así que no escribí en ninguno. Apagá, sacá uno y volvé a prender.\n"); return 1; }
    snprintf(dev, sizeof dev, "/dev/%s", disk);
    int fd = open(dev, O_RDWR | O_CLOEXEC | O_SYNC);
    unsigned char mbr[512];
    if (fd < 0 || pread(fd, mbr, 512, 0) != 512 || mbr[510] != 0x55 || mbr[511] != 0xAA) { printf("No pude leer la tabla de particiones de %s.\n", disk); return 1; }
    uint32_t end = 0; int slot = -1;
    for (int i = 0; i < 4; i++) {
        unsigned char *p = mbr + 446 + 16 * i;
        uint32_t st, n; memcpy(&st, p + 8, 4); memcpy(&n, p + 12, 4);
        if (p[4] == 0) { if (slot < 0) slot = i; continue; }
        if (p[4] == 0xEE) { printf("El pendrive usa tabla GPT: no la modifico para no romper el arranque.\n"); close(fd); return 1; }
        if (st + n > end) end = st + n;
    }
    uint32_t iso_blocks; if (pread(fd, &iso_blocks, 4, 32768 + 80) == 4 && iso_blocks * 4 > end) end = iso_blocks * 4;
    uint32_t start = (end + 2047) / 2048 * 2048;
    long long total = sectors(disk);
    long long size = total - start;
    if (size > 0xFFFFFFFFLL) size = 0xFFFFFFFFLL;
    if (slot < 0 || size < 2048LL * 300) { printf("No hay espacio o lugar en la tabla: libre %lld MB.\n", size / 2048); close(fd); return 1; }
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
    struct stat st; for (int t = 0; t < 20 && stat(pdev, &st); t++) msleep(250);
    if (mkfat32(pdev, sz, start)) { printf("Falló el formateo de %s.\n", part); return 1; }
    FILE *a = fopen("/run/octopus/registro.log", "a");
    if (a) { fprintf(a, "persistencia.crear\t%s %u MB\n", part, sz / 2048); fclose(a); }
    printf("Partición OCTODATA creada en %s (%u MB).\n", part, sz / 2048);
    return montar() == 0 ? 0 : 1;
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    mkdir("/run/octopus", 0755);
    if (argc > 1 && !strcmp(argv[1], "crear")) return crear();
    if (argc > 1 && !strcmp(argv[1], "montar")) return montar();
    if (argc > 1 && !strcmp(argv[1], "clave")) return clave();
    fprintf(stderr, "uso: octo-persist montar | crear | clave\n");
    return 2;
}
