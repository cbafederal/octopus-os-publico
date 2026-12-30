/* octo-drv: tentáculo de drivers de OCTOPUS OS.
 * Detecta dispositivos (PCI y USB), busca el driver en el catálogo de la imagen
 * (modules.alias / modules.dep / modules.softdep) y lo carga con sus dependencias.
 * Solo carga módulos que vienen dentro de la imagen; nunca descarga ni ejecuta código externo.
 * Uso: octo-drv scan        detecta y carga una vez
 *      octo-drv daemon      scan + escucha conexiones en caliente (USB) */
#define _GNU_SOURCE
#include <dirent.h>
#include <fcntl.h>
#include <fnmatch.h>
#include <linux/netlink.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

#define MAXA 4096
#define MAXM 512
static char base[128];
static struct { char pat[160], mod[48]; } al[MAXA];
static int nal;
static struct { char name[48], path[160], deps[512], pre[128]; } md[MAXM];
static int nmd;

static void modname(const char *path, char *out) {
    const char *b = strrchr(path, '/'); b = b ? b + 1 : path;
    size_t i = 0;
    for (; b[i] && b[i] != '.' && i < 47; i++) out[i] = b[i] == '-' ? '_' : b[i];
    out[i] = 0;
}
static int find_mod(const char *n) {
    char x[48]; size_t i = 0;
    for (; n[i] && i < 47; i++) x[i] = n[i] == '-' ? '_' : n[i];
    x[i] = 0;
    for (int k = 0; k < nmd; k++) if (!strcmp(md[k].name, x)) return k;
    return -1;
}
static void load_catalog(void) {
    struct utsname u; uname(&u);
    snprintf(base, sizeof base, "/lib/modules/%s", u.release);
    char p[256], l[1024];
    snprintf(p, sizeof p, "%s/modules.dep", base);
    FILE *f = fopen(p, "r");
    while (f && fgets(l, sizeof l, f) && nmd < MAXM) {
        l[strcspn(l, "\n")] = 0;
        char *c = strchr(l, ':'); if (!c) continue; *c = 0;
        snprintf(md[nmd].path, sizeof md[nmd].path, "%s", l);
        modname(l, md[nmd].name);
        snprintf(md[nmd].deps, sizeof md[nmd].deps, "%s", c + 1);
        nmd++;
    }
    if (f) fclose(f);
    snprintf(p, sizeof p, "%s/modules.alias", base);
    f = fopen(p, "r");
    while (f && fgets(l, sizeof l, f) && nal < MAXA)
        if (sscanf(l, "alias %159s %47s", al[nal].pat, al[nal].mod) == 2) nal++;
    if (f) fclose(f);
    snprintf(p, sizeof p, "%s/modules.softdep", base);
    f = fopen(p, "r");
    while (f && fgets(l, sizeof l, f)) {
        char m[48]; int k;
        if (sscanf(l, "softdep %47s", m) != 1 || (k = find_mod(m)) < 0) continue;
        char *pre = strstr(l, "pre:"); if (!pre) continue;
        pre += 4;
        char *post = strstr(pre, "post:"); if (post) *post = 0;
        snprintf(md[k].pre, sizeof md[k].pre, "%s", pre);
    }
    if (f) fclose(f);
}

static int loaded(const char *n) { char p[128]; struct stat st; snprintf(p, sizeof p, "/sys/module/%s", n); return !stat(p, &st); }

static int load(int k, int depth) {
    if (k < 0 || depth > 8) return -1;
    if (loaded(md[k].name)) return 0;
    char tmp[512], *s, *save;
    snprintf(tmp, sizeof tmp, "%s", md[k].pre);
    for (s = strtok_r(tmp, " \t\n", &save); s; s = strtok_r(0, " \t\n", &save)) load(find_mod(s), depth + 1);
    char *list[32]; int n = 0;
    snprintf(tmp, sizeof tmp, "%s", md[k].deps);
    for (s = strtok_r(tmp, " \t\n", &save); s && n < 32; s = strtok_r(0, " \t\n", &save)) list[n++] = s;
    for (int i = n - 1; i >= 0; i--) { char nm[48]; modname(list[i], nm); load(find_mod(nm), depth + 1); }
    char p[300]; snprintf(p, sizeof p, "%s/%s", base, md[k].path);
    int fd = open(p, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    int r = (int)syscall(SYS_finit_module, fd, "", 0);
    close(fd);
    return r == 0 || loaded(md[k].name) ? 0 : -1;
}

static void log_line(const char *dev, const char *mod, const char *res) {
    FILE *f = fopen("/run/octopus/drivers.txt", "a");
    if (!f) return;
    fprintf(f, "%s\t%s\t%s\n", dev, mod, res);
    fclose(f);
    FILE *a = fopen("/run/octopus/registro.log", "a");
    if (a) {
        time_t t = time(0); struct tm tm; localtime_r(&t, &tm);
        fprintf(a, "%04d-%02d-%02d %02d:%02d:%02d\tdriver.%s\t%s %s\n", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec, res, mod, dev);
        fclose(a);
    }
}

static void handle_alias(const char *alias, const char *dev) {
    char done[16][48]; int nd = 0;
    for (int i = 0; i < nal; i++) {
        if (fnmatch(al[i].pat, alias, 0)) continue;
        int dup = 0;
        for (int j = 0; j < nd; j++) if (!strcmp(done[j], al[i].mod)) dup = 1;
        if (dup || nd >= 16) continue;
        snprintf(done[nd++], 48, "%s", al[i].mod);
        int k = find_mod(al[i].mod);
        if (k < 0) continue;
        if (loaded(md[k].name)) continue;
        log_line(dev, md[k].name, load(k, 0) == 0 ? "cargado" : "error");
    }
}

static void scan_bus(const char *dir) {
    DIR *d = opendir(dir);
    struct dirent *e;
    while (d && (e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        char p[300], a[256] = "";
        snprintf(p, sizeof p, "%s/%s/modalias", dir, e->d_name);
        FILE *f = fopen(p, "r");
        if (!f) continue;
        if (fgets(a, sizeof a, f)) a[strcspn(a, "\n")] = 0;
        fclose(f);
        if (a[0]) handle_alias(a, e->d_name);
    }
    if (d) closedir(d);
}

static void scan(void) {
    scan_bus("/sys/bus/pci/devices");
    scan_bus("/sys/bus/usb/devices");
}

int main(int argc, char **argv) {
    mkdir("/run/octopus", 0755);
    load_catalog();
    if (!nmd) { fprintf(stderr, "octo-drv: catálogo vacío en %s\n", base); return 1; }
    scan();
    if (argc < 2 || strcmp(argv[1], "daemon")) return 0;
    int s = socket(AF_NETLINK, SOCK_DGRAM | SOCK_CLOEXEC, NETLINK_KOBJECT_UEVENT);
    struct sockaddr_nl sa = {.nl_family = AF_NETLINK, .nl_groups = 1, .nl_pid = 0};
    if (s < 0 || bind(s, (struct sockaddr *)&sa, sizeof sa) < 0) { for (;;) { sleep(5); scan(); } }
    char buf[4096];
    for (;;) {
        ssize_t n = recv(s, buf, sizeof buf - 1, 0);
        if (n <= 0) continue;
        buf[n] = 0;
        if (strncmp(buf, "add@", 4)) continue;
        for (char *p = buf; p < buf + n; p += strlen(p) + 1)
            if (!strncmp(p, "MODALIAS=", 9)) handle_alias(p + 9, strrchr(buf, '/') ? strrchr(buf, '/') + 1 : buf);
    }
}
