/* octo-hal: detecta el hardware y escribe el perfil en /run/octopus/hardware.{txt,json}.
 * Fase 0 de OCTOPUS OS. Sin dependencias: lee /proc y /sys. */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <unistd.h>

static char *trim(char *s) {
    while (*s == ' ' || *s == '\t') s++;
    size_t n = strlen(s);
    while (n && (s[n - 1] == '\n' || s[n - 1] == ' ' || s[n - 1] == '\r')) s[--n] = 0;
    return s;
}

static int readline_file(const char *path, char *out, size_t sz) {
    FILE *f = fopen(path, "r");
    if (!f) { out[0] = 0; return -1; }
    if (!fgets(out, (int)sz, f)) out[0] = 0;
    fclose(f);
    char *t = trim(out);
    if (t != out) memmove(out, t, strlen(t) + 1);
    return 0;
}

static const char *vendor_name(unsigned v) {
    switch (v) {
    case 0x8086: return "Intel";
    case 0x1002: return "AMD/ATI";
    case 0x1022: return "AMD";
    case 0x10de: return "NVIDIA";
    case 0x10ec: return "Realtek";
    case 0x14e4: return "Broadcom";
    case 0x168c: case 0x1969: return "Atheros";
    case 0x11ab: return "Marvell";
    case 0x1106: return "VIA";
    case 0x1039: return "SiS";
    case 0x1234: return "QEMU/Bochs";
    default: return "desconocido";
    }
}

int main(void) {
    FILE *t, *j;
    char buf[512], cpu[128] = "desconocido", flags[4096] = "";
    int cores = 0;
    mkdir("/run/octopus", 0755);
    t = fopen("/run/octopus/hardware.txt", "w");
    j = fopen("/run/octopus/hardware.json", "w");
    if (!t || !j) { perror("octo-hal"); return 1; }

    FILE *f = fopen("/proc/cpuinfo", "r");
    while (f && fgets(buf, sizeof buf, f)) {
        char *c = strchr(buf, ':');
        if (!c) continue;
        if (!strncmp(buf, "model name", 10) && !strcmp(cpu, "desconocido")) snprintf(cpu, sizeof cpu, "%s", trim(c + 1));
        if (!strncmp(buf, "flags", 5) && !flags[0]) snprintf(flags, sizeof flags, " %s ", trim(c + 1));
        if (!strncmp(buf, "processor", 9)) cores++;
    }
    if (f) fclose(f);
    int lm = strstr(flags, " lm ") != NULL, sse2 = strstr(flags, " sse2 ") != NULL;
    int avx2 = strstr(flags, " avx2 ") != NULL, pae = strstr(flags, " pae ") != NULL;
    struct utsname u; uname(&u);

    long mem_kb = 0, avail_kb = 0;
    f = fopen("/proc/meminfo", "r");
    while (f && fgets(buf, sizeof buf, f)) {
        sscanf(buf, "MemTotal: %ld kB", &mem_kb);
        sscanf(buf, "MemAvailable: %ld kB", &avail_kb);
    }
    if (f) fclose(f);

    const char *perfil, *nivel;
    if (mem_kb < 768 * 1024) { perfil = "minimo"; nivel = "1"; }
    else if (mem_kb < 1536 * 1024) { perfil = "basico"; nivel = "1"; }
    else if (mem_kb < 3584 * 1024) { perfil = "estandar"; nivel = "1"; }
    else if (mem_kb < 7168 * 1024) { perfil = "ia-pequena"; nivel = "2"; }
    else { perfil = "ia-avanzada"; nivel = "3"; }

    char vendor[128], product[128];
    readline_file("/sys/class/dmi/id/sys_vendor", vendor, sizeof vendor);
    readline_file("/sys/class/dmi/id/product_name", product, sizeof product);

    fprintf(t, "equipo=%s %s\ncpu=%s\nnucleos=%d\narquitectura_kernel=%s\ncpu_64bits=%s\nsse2=%s\navx2=%s\npae=%s\n",
            vendor, product, cpu, cores, u.machine, lm ? "si" : "no", sse2 ? "si" : "no", avx2 ? "si" : "no", pae ? "si" : "no");
    fprintf(t, "ram_mb=%ld\nram_disponible_mb=%ld\nperfil=%s\nnivel_ia=%s\n", mem_kb / 1024, avail_kb / 1024, perfil, nivel);
    fprintf(j, "{\n \"equipo\": \"%s %s\",\n \"cpu\": {\"modelo\": \"%s\", \"nucleos\": %d, \"64bits\": %s, \"sse2\": %s, \"avx2\": %s},\n",
            vendor, product, cpu, cores, lm ? "true" : "false", sse2 ? "true" : "false", avx2 ? "true" : "false");
    fprintf(j, " \"ram_mb\": %ld,\n \"perfil\": \"%s\",\n \"nivel_ia\": %s,\n", mem_kb / 1024, perfil, nivel);

    /* Pantalla */
    char fbname[64] = "", vs[64] = "", bpp[16] = "";
    readline_file("/sys/class/graphics/fb0/name", fbname, sizeof fbname);
    readline_file("/sys/class/graphics/fb0/virtual_size", vs, sizeof vs);
    readline_file("/sys/class/graphics/fb0/bits_per_pixel", bpp, sizeof bpp);
    for (char *p = vs; *p; p++) if (*p == ',') *p = 'x';
    fprintf(t, "pantalla=%s %s bits (%s)\n", vs[0] ? vs : "sin framebuffer", bpp, fbname);
    fprintf(j, " \"pantalla\": {\"resolucion\": \"%s\", \"bpp\": \"%s\", \"driver\": \"%s\"},\n", vs, bpp, fbname);

    /* Discos (no se montan: solo se describen) */
    DIR *d = opendir("/sys/block");
    struct dirent *e;
    int nd = 0;
    fprintf(j, " \"discos\": [");
    while (d && (e = readdir(d))) {
        if (e->d_name[0] == '.' || !strncmp(e->d_name, "loop", 4) || !strncmp(e->d_name, "ram", 3)) continue;
        char p[256], sz[32], rem[8], model[64];
        snprintf(p, sizeof p, "/sys/block/%s/size", e->d_name); readline_file(p, sz, sizeof sz);
        snprintf(p, sizeof p, "/sys/block/%s/removable", e->d_name); readline_file(p, rem, sizeof rem);
        snprintf(p, sizeof p, "/sys/block/%s/device/model", e->d_name); readline_file(p, model, sizeof model);
        long long gb10 = atoll(sz) * 512 / 100000000LL;
        fprintf(t, "disco=%s %lld.%lld GB %s%s\n", e->d_name, gb10 / 10, gb10 % 10, model, rem[0] == '1' ? " (extraible)" : "");
        fprintf(j, "%s{\"nombre\": \"%s\", \"gb\": %lld.%lld, \"modelo\": \"%s\", \"extraible\": %s}",
                nd ? ", " : "", e->d_name, gb10 / 10, gb10 % 10, model, rem[0] == '1' ? "true" : "false");
        nd++;
    }
    if (d) closedir(d);
    fprintf(j, "],\n");
    if (!nd) fprintf(t, "disco=ninguno detectado\n");

    /* Teclado y mouse */
    int kbd = 0, mouse = 0;
    char name[128] = "", handlers[256] = "";
    f = fopen("/proc/bus/input/devices", "r");
    while (f && fgets(buf, sizeof buf, f)) {
        if (!strncmp(buf, "N: Name=", 8)) snprintf(name, sizeof name, "%s", trim(buf + 8));
        if (!strncmp(buf, "H: Handlers=", 12)) {
            snprintf(handlers, sizeof handlers, "%s", buf);
            if (strstr(buf, "kbd") && strstr(buf, "event") && !strstr(name, "Button") && !strstr(name, "Speaker")) { kbd++; fprintf(t, "teclado=%s\n", name); }
        }
        if (!strncmp(buf, "B: REL=", 7) && strstr(handlers, "event")) { mouse++; fprintf(t, "mouse=%s\n", name); }
        if (!strncmp(buf, "B: ABS=", 7) && strstr(handlers, "event") && (strstr(name, "ouch") || strstr(name, "ynaptics") || strstr(name, "lps") || strstr(name, "LPS") || strstr(name, "ad"))) { mouse++; fprintf(t, "mouse=%s (touchpad)\n", name); }
    }
    if (f) fclose(f);
    if (!kbd) fprintf(t, "teclado=no detectado\n");
    if (!mouse) fprintf(t, "mouse=no detectado\n");
    fprintf(j, " \"teclados\": %d,\n \"mouses\": %d,\n", kbd, mouse);

    /* PCI: video y red (se detectan aunque no haya driver cargado) */
    int nnet = 0, ngpu = 0;
    d = opendir("/sys/bus/pci/devices");
    fprintf(j, " \"pci\": [");
    int first = 1;
    while (d && (e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        char p[300], cls[16], ven[16], dev[16], drv[300] = "";
        snprintf(p, sizeof p, "/sys/bus/pci/devices/%s/class", e->d_name); readline_file(p, cls, sizeof cls);
        snprintf(p, sizeof p, "/sys/bus/pci/devices/%s/vendor", e->d_name); readline_file(p, ven, sizeof ven);
        snprintf(p, sizeof p, "/sys/bus/pci/devices/%s/device", e->d_name); readline_file(p, dev, sizeof dev);
        snprintf(p, sizeof p, "/sys/bus/pci/devices/%s/driver", e->d_name);
        ssize_t n = readlink(p, drv, sizeof drv - 1);
        const char *dn = n > 0 ? strrchr((drv[n] = 0, drv), '/') + 1 : "sin driver";
        unsigned c = (unsigned)strtoul(cls, 0, 16) >> 16, v = (unsigned)strtoul(ven, 0, 16);
        const char *tipo = c == 0x02 ? "red" : c == 0x03 ? "video" : NULL;
        if (!tipo) continue;
        if (c == 0x02) nnet++; else ngpu++;
        fprintf(t, "%s=%s %s:%s (%s)\n", tipo, vendor_name(v), ven + 2, dev + 2, dn);
        fprintf(j, "%s{\"tipo\": \"%s\", \"fabricante\": \"%s\", \"id\": \"%s:%s\", \"driver\": \"%s\"}",
                first ? "" : ", ", tipo, vendor_name(v), ven + 2, dev + 2, dn);
        first = 0;
    }
    if (d) closedir(d);
    fprintf(j, "]\n}\n");
    if (!nnet) fprintf(t, "red=no detectada\n");
    if (!ngpu) fprintf(t, "video=no detectado por PCI\n");
    fclose(t); fclose(j);
    return 0;
}
