#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <ifaddrs.h>
/* octo-shell: interfaz gráfica propia de OCTOPUS OS Fase 0.
 * Dibuja directo en /dev/fb0 y lee teclado por evdev. Sin X11, Wayland ni SDL.
 * Nivel 1: no hay IA. Las respuestas son comandos programados y se rotulan así. */
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <linux/kd.h>
#include <math.h>
#include <stdarg.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "font.h"
#ifdef OCTO_SDL
/* ventana del asistente dentro del escritorio (Wayland): mismo dibujo, salida por SDL2 */
#include <SDL2/SDL.h>
static SDL_Window *win; static SDL_Renderer *ren; static SDL_Texture *tex;
#endif
static void msleep(int ms) { poll(NULL, 0, ms); }
static int escritorio(void) { return getenv("WAYLAND_DISPLAY") != NULL; }

static const char *version_so(void) {
    static char v[40]; if (!v[0]) { FILE *f = fopen("/etc/octopus/version", "r"); if (!f || !fgets(v, sizeof v, f)) snprintf(v, sizeof v, "de desarrollo"); if (f) fclose(f); v[strcspn(v, "\n")] = 0; }
    return v;
}
#define VERSION version_so()
#define C_BG 0x0B1220
#define C_PANEL 0x111B2E
#define C_LINE 0x1E2A42
#define C_TEXT 0xE6EDF3
#define C_MUTED 0x8A96A8
#define C_TEAL 0x19C3B5
#define C_CORAL 0xFF6B6B
#define C_USER 0x1A3A5C
#define C_WARN 0xF5B942
#define C_WEB 0x4A90D9
#define C_GOOD 0x3FB950

/* ---------- framebuffer ---------- */
static int W, H, BPP, LINE;
static uint8_t *fbmem;
static uint32_t *bb;
static const font_t *FB_BODY, *FB_TITLE, *FB_SMALL;

static void px(int x, int y, uint32_t c) { if ((unsigned)x < (unsigned)W && (unsigned)y < (unsigned)H) bb[y * W + x] = c; }
static void rect(int x, int y, int w, int h, uint32_t c) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > W) w = W - x;
    if (y + h > H) h = H - y;
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) bb[(y + j) * W + x + i] = c;
}
static uint32_t blend(uint32_t a, uint32_t b, int t) { /* t 0..255 hacia b */
    int r = ((a >> 16 & 255) * (255 - t) + (b >> 16 & 255) * t) / 255;
    int g = ((a >> 8 & 255) * (255 - t) + (b >> 8 & 255) * t) / 255;
    int bl = ((a & 255) * (255 - t) + (b & 255) * t) / 255;
    return (uint32_t)(r << 16 | g << 8 | bl);
}
static void disc(int cx, int cy, int r, uint32_t c) {
    for (int y = -r - 1; y <= r + 1; y++)
        for (int x = -r - 1; x <= r + 1; x++) {
            float d = sqrtf((float)(x * x + y * y)) - (float)r;
            if (d < -0.5f) px(cx + x, cy + y, c);
            else if (d < 0.5f && (unsigned)(cx + x) < (unsigned)W && (unsigned)(cy + y) < (unsigned)H)
                px(cx + x, cy + y, blend(bb[(cy + y) * W + cx + x], c, (int)((0.5f - d) * 255)));
        }
}
static void flush(void) {
#ifdef OCTO_SDL
    SDL_UpdateTexture(tex, NULL, bb, W * 4); SDL_RenderClear(ren); SDL_RenderCopy(ren, tex, NULL, NULL); SDL_RenderPresent(ren);
    return;
#endif
    for (int y = 0; y < H; y++) {
        uint8_t *row = fbmem + (size_t)y * LINE;
        uint32_t *src = bb + y * W;
        if (BPP == 32) memcpy(row, src, (size_t)W * 4);
        else if (BPP == 24) for (int x = 0; x < W; x++) { row[x * 3] = src[x] & 255; row[x * 3 + 1] = src[x] >> 8 & 255; row[x * 3 + 2] = src[x] >> 16 & 255; }
        else if (BPP == 16) { uint16_t *r16 = (uint16_t *)row; for (int x = 0; x < W; x++) { uint32_t c = src[x]; r16[x] = (uint16_t)((c >> 8 & 0xF800) | (c >> 5 & 0x07E0) | (c >> 3 & 0x1F)); } }
    }
}

/* ---------- texto (UTF-32 interno, UTF-8 externo) ---------- */
static int glyph_index(const font_t *f, uint32_t cp) {
    if (cp >= 32 && cp < 127) return (int)cp - 32;
    if (cp >= 160 && cp < 256) return 95 + (int)cp - 160;
    for (int i = 191; i < f->n; i++) if (f->cps[i] == cp) return i;
    return '?' - 32;
}
static int draw_cp(const font_t *f, int x, int y, uint32_t cp, uint32_t c) {
    const unsigned char *g = f->bits + glyph_index(f, cp) * f->h * f->bpr;
    for (int r = 0; r < f->h; r++)
        for (int col = 0; col < f->w; col++)
            if (g[r * f->bpr + col / 8] & (0x80 >> (col % 8))) px(x + col, y + r, c);
    return f->w;
}
static size_t utf8_to32(const char *s, uint32_t *o, size_t max) {
    size_t n = 0;
    const unsigned char *p = (const unsigned char *)s;
    while (*p && n + 1 < max) {
        uint32_t c = *p++;
        if (c >= 0xF0 && p[0] && p[1] && p[2]) { c = (c & 7) << 18 | (p[0] & 63u) << 12 | (p[1] & 63u) << 6 | (p[2] & 63u); p += 3; }
        else if (c >= 0xE0 && p[0] && p[1]) { c = (c & 15) << 12 | (p[0] & 63u) << 6 | (p[1] & 63u); p += 2; }
        else if (c >= 0xC0 && p[0]) { c = (c & 31) << 6 | (p[0] & 63u); p += 1; }
        o[n++] = c;
    }
    o[n] = 0;
    return n;
}
static void to_utf8(const uint32_t *s, char *o, size_t max) {
    size_t n = 0;
    for (; *s && n + 4 < max; s++) {
        uint32_t c = *s;
        if (c < 0x80) o[n++] = (char)c;
        else if (c < 0x800) { o[n++] = (char)(0xC0 | c >> 6); o[n++] = (char)(0x80 | (c & 63)); }
        else { o[n++] = (char)(0xE0 | c >> 12); o[n++] = (char)(0x80 | (c >> 6 & 63)); o[n++] = (char)(0x80 | (c & 63)); }
    }
    o[n] = 0;
}
static int text(const font_t *f, int x, int y, const char *s, uint32_t c) {
    uint32_t b[512];
    size_t n = utf8_to32(s, b, 512);
    for (size_t i = 0; i < n; i++) x += draw_cp(f, x, y, b[i], c);
    return x;
}
static int text_w(const font_t *f, const char *s) { uint32_t b[512]; return (int)utf8_to32(s, b, 512) * f->w; }

/* ---------- logo: pulpo dibujado por código ---------- */
static void octopus(int cx, int cy, int s, float grow) {
    for (int k = 0; k < 8; k++) {
        float base = 3.14159f * (0.15f + 0.7f * k / 7.0f);
        int steps = (int)(40 * grow);
        for (int i = 0; i < steps; i++) {
            float t = i / 40.0f;
            float ang = base + 0.9f * sinf(t * 5.0f + k) * t;
            float r = s * (0.55f + 1.15f * t);
            int x = cx + (int)(cosf(ang) * r * 0.95f);
            int y = cy + (int)(sinf(ang) * r * 0.75f) + s / 4;
            int rad = (int)(s * 0.16f * (1.0f - t * 0.8f)) + 1;
            disc(x, y, rad, blend(C_CORAL, C_TEAL, (int)(t * 200)));
        }
    }
    disc(cx, cy - s / 6, (int)(s * 0.62f), C_CORAL);
    disc(cx - s / 4, cy - s / 5, s / 7 + 1, 0xFFFFFF);
    disc(cx + s / 4, cy - s / 5, s / 7 + 1, 0xFFFFFF);
    disc(cx - s / 4 + 1, cy - s / 6, s / 14 + 1, C_BG);
    disc(cx + s / 4 + 1, cy - s / 6, s / 14 + 1, C_BG);
}

/* ---------- estado ---------- */
#define MAXMSG 300
#define MSGLEN 2000   /* la ayuda y el registro pasan de 600 caracteres */
typedef struct { int who; uint32_t t[MSGLEN]; } msg_t; /* who: 0 usuario, 1 octopus, 2 sistema */
static msg_t msgs[MAXMSG];
static int nmsg;
static uint32_t input[256];
static int ilen;
static uint32_t dead;
static int shift, altgr, ctrl, caps;
static int layout = 1; /* 0 us, 1 latam, 2 es */
static const char *layout_names[] = {"us", "latam", "es"};
static char pending[32], act_archivo[600];      /* act_archivo: versión encontrada por "actualizar octopus" */
static int ia_local(char *modelo, size_t n);
static int scroll;
static char hw[64][160];
static int nhw;
static long boot_ms;

/* ---------- canal con la pantalla de inicio (octo-panel) ----------
 * En el escritorio la charla también se escribe en /run/octopus/panel/charla.jsonl (un mensaje JSON por renglón)
 * y lo que la persona escribe en la pantalla de inicio llega como archivos en /run/octopus/panel/entrada:
 * se procesa igual que si lo hubiera tipeado acá (mismos comandos, mismas confirmaciones si/no, mismo broker). */
#define PANEL "/run/octopus/panel"
static long canal_n;
static void canal_add(int who, const char *u8) {
    if (!escritorio()) return;
    if (!canal_n) canal_n = (long)time(0) * 100;  /* crece aunque el asistente se reinicie */
    mkdir(PANEL, 0700);
    struct stat st;
    if (!stat(PANEL "/charla.jsonl", &st) && st.st_size > 131072) rename(PANEL "/charla.jsonl", PANEL "/charla.jsonl.1");
    FILE *f = fopen(PANEL "/charla.jsonl", "a"); if (!f) return;
    fprintf(f, "{\"n\":%ld,\"quien\":%d,\"texto\":\"", ++canal_n, who);
    for (const unsigned char *c = (const unsigned char *)u8; *c; c++) {
        if (*c == '"' || *c == '\\') fprintf(f, "\\%c", *c);
        else if (*c == '\n') fputs("\\n", f);
        else if (*c < 0x20) fprintf(f, "\\u%04x", *c);
        else fputc(*c, f);
    }
    fputs("\"}\n", f); fclose(f);
}
static void add(int who, const char *fmt, ...) {
    char b[MSGLEN * 3];
    va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    if (nmsg == MAXMSG) { memmove(msgs, msgs + 1, sizeof(msg_t) * (MAXMSG - 1)); nmsg--; }
    msgs[nmsg].who = who;
    utf8_to32(b, msgs[nmsg].t, MSGLEN);
    nmsg++;
    scroll = 0;
    canal_add(who, b);
}

static int persist_ok_early(void) { struct stat st; return !stat("/data/octopus", &st); }
static void audit(const char *action, const char *detail) {
    if (persist_ok_early()) { FILE *g = fopen("/data/octopus/registro.log", "a"); if (g) { time_t t = time(0); struct tm tm; localtime_r(&t, &tm); fprintf(g, "%04d-%02d-%02d %02d:%02d:%02d\t%s\t%s\n", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec, action, detail); fflush(g); fsync(fileno(g)); fclose(g); } }
    FILE *f = fopen("/run/octopus/registro.log", "a");
    if (!f) return;
    time_t t = time(0); struct tm tm; localtime_r(&t, &tm);
    fprintf(f, "%04d-%02d-%02d %02d:%02d:%02d\t%s\t%s\n", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec, action, detail);
    fclose(f);
}

static void load_hw(void) {
    FILE *f = fopen("/run/octopus/hardware.txt", "r");
    nhw = 0;
    while (f && nhw < 64 && fgets(hw[nhw], 160, f)) { hw[nhw][strcspn(hw[nhw], "\n")] = 0; nhw++; }
    if (f) fclose(f);
}
static const char *hwget(const char *k) {
    size_t n = strlen(k);
    for (int i = 0; i < nhw; i++) if (!strncmp(hw[i], k, n) && hw[i][n] == '=') return hw[i] + n + 1;
    return "?";
}
static void mem_now(long *total, long *used) {
    char b[128]; long t = 0, a = 0;
    FILE *f = fopen("/proc/meminfo", "r");
    while (f && fgets(b, sizeof b, f)) { sscanf(b, "MemTotal: %ld kB", &t); sscanf(b, "MemAvailable: %ld kB", &a); }
    if (f) fclose(f);
    *total = t; *used = t - a;
}
static long uptime_ms(void) { struct timespec ts; clock_gettime(CLOCK_BOOTTIME, &ts); return ts.tv_sec * 1000 + ts.tv_nsec / 1000000; }

/* ---------- tentáculos (manifiestos en /octopus/tentaculos) ---------- */
typedef struct { char nombre[32], estado[16], desc[96], fase[8]; } tent_t;
static tent_t tents[16];
static int ntent;
static void load_tents(void) {
    DIR *d = opendir("/octopus/tentaculos");
    struct dirent *e;
    ntent = 0;
    while (d && (e = readdir(d)) && ntent < 16) {
        if (!strstr(e->d_name, ".manifest")) continue;
        char p[300], b[160]; snprintf(p, sizeof p, "/octopus/tentaculos/%s", e->d_name);
        FILE *f = fopen(p, "r");
        tent_t *t = &tents[ntent];
        memset(t, 0, sizeof *t);
        while (f && fgets(b, sizeof b, f)) {
            b[strcspn(b, "\n")] = 0;
            if (!strncmp(b, "nombre=", 7)) snprintf(t->nombre, sizeof t->nombre, "%s", b + 7);
            if (!strncmp(b, "estado=", 7)) snprintf(t->estado, sizeof t->estado, "%s", b + 7);
            if (!strncmp(b, "descripcion=", 12)) snprintf(t->desc, sizeof t->desc, "%s", b + 12);
            if (!strncmp(b, "fase=", 5)) snprintf(t->fase, sizeof t->fase, "%s", b + 5);
        }
        if (f) fclose(f);
        if (t->nombre[0]) ntent++;
    }
    if (d) closedir(d);
    for (int i = 0; i < ntent; i++) for (int k = i + 1; k < ntent; k++)
        if (strcmp(tents[i].fase, tents[k].fase) > 0 || (!strcmp(tents[i].fase, tents[k].fase) && strcmp(tents[i].nombre, tents[k].nombre) > 0)) { tent_t x = tents[i]; tents[i] = tents[k]; tents[k] = x; }
}

/* ---------- ejecutar tentáculos sin shell (no hay /bin/sh en OCTOPUS) ---------- */
#include <sys/wait.h>
static const char *run_input;
static const char *run_arg2, *run_arg3;
static int run_capture(const char *path, const char *arg, char *out, size_t n) {
    int pfd[2]; if (pipe(pfd)) return -1;
    pid_t p = fork();
    if (p == 0) {
        if (run_input) { int in = open(run_input, O_RDONLY); if (in >= 0) dup2(in, 0); }
        dup2(pfd[1], 1); dup2(pfd[1], 2); close(pfd[0]);
        execl(path, path, arg, run_arg2, run_arg3, (char *)0); _exit(127);
    }
    close(pfd[1]);
    size_t len = 0; ssize_t r;
    while (out && len + 1 < n && (r = read(pfd[0], out + len, n - len - 1)) > 0) len += (size_t)r;
    if (out) out[len] = 0;
    close(pfd[0]);
    int st = 0; waitpid(p, &st, 0);
    run_input = NULL; run_arg2 = NULL; run_arg3 = NULL;
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}
static void run_async(const char *path, const char *a1, const char *a2) {
    pid_t p = fork();
    if (p == 0) { if (fork() == 0) { int nul = open("/dev/null", O_RDWR); dup2(nul, 0); dup2(nul, 1); dup2(nul, 2); execl(path, path, a1, a2, (char *)0); } _exit(0); }
    if (p > 0) waitpid(p, NULL, 0);
}

/* ---------- configuración e identidad persistente ---------- */
static char cfgk[32][32], cfgv[32][300];
static int ncfg, persist_ok, wiz, notified;
static char persist_info[200];
static const char *cfg(const char *k) { for (int i = 0; i < ncfg; i++) if (!strcmp(cfgk[i], k)) return cfgv[i]; return ""; }
static void cfg_set(const char *k, const char *v) {
    for (int i = 0; i < ncfg; i++) if (!strcmp(cfgk[i], k)) { snprintf(cfgv[i], sizeof cfgv[i], "%s", v); return; }
    if (ncfg < 32) { snprintf(cfgk[ncfg], 32, "%s", k); snprintf(cfgv[ncfg], 300, "%s", v); ncfg++; }
}
static int cfg_read(const char *path) {
    FILE *f = fopen(path, "r"); char l[400]; int n = 0;
    while (f && fgets(l, sizeof l, f)) { l[strcspn(l, "\r\n")] = 0; char *e = strchr(l, '='); if (!e) continue; *e = 0; char *v = e + 1; while (*v == ' ') v++; cfg_set(l, v); n++; }
    if (f) fclose(f);
    return f ? n : -1;
}
static void cfg_save(void) {
    const char *paths[] = {"/run/octopus/config.txt", persist_ok ? "/data/octopus/config.txt" : NULL};
    for (int k = 0; k < 2; k++) {
        if (!paths[k]) continue;
        FILE *f = fopen(paths[k], "w"); if (!f) continue;
        for (int i = 0; i < ncfg; i++) fprintf(f, "%s=%s\n", cfgk[i], cfgv[i]);
        fflush(f); fsync(fileno(f)); fclose(f);
    }
}
static void data_append(const char *file, const char *line) {
    char p[128]; snprintf(p, sizeof p, "%s/%s", persist_ok ? "/data/octopus" : "/run/octopus", file);
    FILE *f = fopen(p, "a"); if (!f) return;
    time_t t = time(0); struct tm tm; localtime_r(&t, &tm);
    fprintf(f, "%04d-%02d-%02d %02d:%02d\t%s\n", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, line);
    fflush(f); fsync(fileno(f)); fclose(f);
}
static void mask_secret(const char *in, char *out, size_t n) {
    snprintf(out, n, "%s", in);
    char *k = strstr(out, "clave");
    if (k) { k = strchr(k, ' '); if (k) snprintf(k, n - (size_t)(k - out), " ••••••••"); }
}
static void load_persist(void) {
    FILE *f = fopen("/run/octopus/persist.txt", "r");
    persist_info[0] = 0;
    if (f) { if (!fgets(persist_info, sizeof persist_info, f)) persist_info[0] = 0; fclose(f); persist_info[strcspn(persist_info, "\n")] = 0; }
    persist_ok = strstr(persist_info, "estado=montado") != NULL;
}

/* ---------- red y drivers (leídos de los tentáculos) ---------- */
static void net_summary(char *out, size_t n) {
    FILE *f = fopen("/run/octopus/red.txt", "r");
    char l[300], best[200] = "";
    while (f && fgets(l, sizeof l, f)) {
        char nm[32] = "", drv[48] = "", mac[20] = "", est[40] = "", ip[20] = "";
        sscanf(l, "%31[^\t]\t%47[^\t]\t%19[^\t]\t%39[^\t]\t%19[^\t]", nm, drv, mac, est, ip);
        if (!strcmp(est, "conectado") || !strcmp(est, "wifi conectado")) { snprintf(best, sizeof best, "%s %s", nm, ip); break; }
        if (!best[0]) snprintf(best, sizeof best, "%s: %s", nm, est);
    }
    if (f) fclose(f);
    if (best[0]) snprintf(out, n, "%s", best);
}
static void cat_file(const char *title, const char *path, const char *empty) {
    char b[4000]; snprintf(b, sizeof b, "%s\n", title);
    FILE *f = fopen(path, "r"); char l[300]; int any = 0;
    while (f && fgets(l, sizeof l, f)) { for (char *c = l; *c; c++) if (*c == '\t') *c = ' '; strncat(b, "  ", sizeof b - strlen(b) - 1); strncat(b, l, sizeof b - strlen(b) - 1); any = 1; }
    if (f) fclose(f);
    if (!any) strncat(b, empty, sizeof b - strlen(b) - 1);
    add(1, "%s", b);
}
static void cmd_red(int test) {
    cat_file("Red (interfaz, driver, MAC, estado, IP, puerta de enlace, DNS):", "/run/octopus/red.txt", "  No hay placas de red con driver activo. Conectá un cable o un celular por USB (anclaje).");
    if (!test) return;
    char out[800] = "";
    run_capture("/octopus/bin/octo-net", "prueba", out, sizeof out);
    add(1, "Prueba de conexión:\n%s", out[0] ? out : "sin resultado");
    audit("red.prueba", "example.com:80");
}

/* ---------- ayudantes de dibujo ---------- */
static void rrect(int x, int y, int w, int h, int r, uint32_t c) {
    if (w <= 0 || h <= 0) return;
    if (r * 2 > h) r = h / 2;
    if (r * 2 > w) r = w / 2;
    if (r < 1) { rect(x, y, w, h, c); return; }
    rect(x + r, y, w - 2 * r, h, c);
    rect(x, y + r, w, h - 2 * r, c);
    disc(x + r, y + r, r, c);
    disc(x + w - r - 1, y + r, r, c);
    disc(x + r, y + h - r - 1, r, c);
    disc(x + w - r - 1, y + h - r - 1, r, c);
}
static void dot(int x, int y, int r, uint32_t c) { disc(x, y, r, c); }
static void bar(int x, int y, int w, int h, float frac, uint32_t fg, uint32_t bgc) {
    if (frac < 0) frac = 0;
    if (frac > 1) frac = 1;
    rrect(x, y, w, h, h / 2, bgc);
    int fw = (int)(w * frac);
    if (fw > 0) { if (fw < h) fw = h; rrect(x, y, fw, h, h / 2, fg); }
}

/* ---------- dibujo ---------- */
static int wrap_lines(const uint32_t *t, int maxc, int starts[], int max) {
    int n = 0, len = 0;
    while (t[len]) len++;
    int pos = 0;
    while (pos < len && n < max) {
        starts[n++] = pos;
        int end = pos, last_space = -1, i = pos;
        while (i < len && i - pos < maxc && t[i] != '\n') { if (t[i] == ' ') last_space = i; i++; }
        if (i < len && t[i] == '\n') end = i + 1;
        else if (i >= len) end = len;
        else end = last_space > pos ? last_space + 1 : i;
        pos = end;
    }
    starts[n] = len;
    return n;
}

static uint32_t who_color(int who) {
    return who == 1 ? C_CORAL : who == 3 ? C_TEAL : who == 4 ? C_WEB : C_MUTED;
}
/* botón estilo barra de tareas; devuelve el x siguiente */
static int taskbtn(int x, int by, int bh, const char *label, uint32_t accent, int active) {
    const font_t *fs = FB_SMALL;
    int w = text_w(fs, label) + 22;
    rrect(x, by + 3, w, bh - 6, 6, active ? C_USER : C_LINE);
    if (active) rect(x + 6, by + bh - 6, w - 12, 2, accent);
    dot(x + 9, by + bh / 2, 3, accent);
    text(fs, x + 17, by + (bh - fs->h) / 2, label, active ? C_TEXT : C_MUTED);
    return x + w + 6;
}

static void draw(void) {
    const font_t *fb = FB_BODY, *ft = FB_TITLE, *fs = FB_SMALL;
    char b[200];
    long tot, used; mem_now(&tot, &used);
    float ramf = tot ? (float)used / tot : 0;
    int ia_on = (cfg("ia_clave")[0] && strcmp(cfg("ia_activa"), "no")) || ia_local(NULL, 0) == 2;
    char net[200] = ""; net_summary(net, sizeof net);
    int net_on = strstr(net, ".") && !strstr(net, ":") && !strstr(net, "sin");
    time_t now = time(0); struct tm tm; localtime_r(&now, &tm);

    rect(0, 0, W, H, C_BG);

    /* ---- barra superior (marca) ---- */
    int top = ft->h + 22;
    rect(0, 0, W, top, C_PANEL);
    rect(0, top, W, 1, C_LINE);
    octopus(26, top / 2 - 1, top / 3, 1.0f);
    int x = text(ft, 50, (top - ft->h) / 2, "OCTOPUS", C_TEXT);
    text(fs, x + 10, top / 2 - fs->h + 1, "OS", C_TEAL);
    text(fs, x + 10, top / 2 + 2, "Fase 0", C_MUTED);
    if (pending[0]) { const char *w = "confirmación pendiente"; text(fs, W - text_w(fs, w) - 16, (top - fs->h) / 2, w, C_WARN); }

    /* ---- barra de tareas (inferior) ---- */
    int tb = fs->h + 16;
    int tby = H - tb;
    rect(0, tby, W, tb, C_PANEL);
    rect(0, tby, W, 1, C_LINE);
    /* botón inicio */
    int bx0 = 8;
    rrect(bx0, tby + 3, text_w(fs, "Inicio") + 34, tb - 6, 6, C_USER);
    octopus(bx0 + 15, tby + tb / 2, (tb - 6) / 3, 1.0f);
    text(fs, bx0 + 28, tby + (tb - fs->h) / 2, "Inicio", C_TEXT);
    int tx = bx0 + text_w(fs, "Inicio") + 34 + 10;
    rect(tx, tby + 6, 1, tb - 12, C_LINE); tx += 8;
    /* lanzadores (atajos F) */
    tx = taskbtn(tx, tby, tb, "F1 Ayuda", C_TEAL, 0);
    tx = taskbtn(tx, tby, tb, "F2 Equipo", C_CORAL, 0);
    tx = taskbtn(tx, tby, tb, "F3 Archivos", C_WEB, 0);
    if (ia_on) tx = taskbtn(tx, tby, tb, "IA activa", C_GOOD, 1);
    /* bandeja del sistema (derecha) */
    int rx = W - 14;
    snprintf(b, sizeof b, "%02d:%02d", tm.tm_hour, tm.tm_min);
    rx -= text_w(fb, b); text(fb, rx, tby + (tb - fb->h) / 2, b, C_TEXT); rx -= 18;
    rx -= 64; bar(rx, tby + tb / 2 - 4, 64, 8, ramf, ramf > 0.85f ? C_WARN : C_TEAL, C_LINE);
    { char r[24]; snprintf(r, sizeof r, "%ld MB", used / 1024); rx -= 6 + text_w(fs, r); text(fs, rx, tby + (tb - fs->h) / 2, r, C_MUTED); }
    rx -= 18; text(fs, rx - text_w(fs, ia_on ? "IA" : "IA off") , tby + (tb - fs->h) / 2, ia_on ? "IA" : "IA off", ia_on ? C_TEAL : C_MUTED); rx -= text_w(fs, ia_on ? "IA" : "IA off"); rx -= 8; dot(rx, tby + tb / 2, 4, ia_on ? C_GOOD : C_LINE);
    rx -= 16; text(fs, rx - text_w(fs, net_on ? "Red" : "Sin red"), tby + (tb - fs->h) / 2, net_on ? "Red" : "Sin red", net_on ? C_TEXT : C_MUTED); rx -= text_w(fs, net_on ? "Red" : "Sin red"); rx -= 8; dot(rx, tby + tb / 2, 4, net_on ? C_GOOD : C_LINE);

    /* ---- panel lateral ---- */
    int side = W >= 820 ? (W * 30 / 100 < 350 ? W * 30 / 100 : 350) : 0;
    int bottom = tby;
    if (side) {
        rect(0, top + 1, side, bottom - top - 1, C_PANEL);
        rect(side, top + 1, 1, bottom - top - 1, C_LINE);
        int pad = 16, y = top + 16, maxc = (side - 2 * pad) / fs->w;
        text(fs, pad, y, "ESTE EQUIPO", C_TEAL); y += fs->h + 8;
        const char *keys[] = {"equipo", "cpu", "pantalla", "teclado"};
        const char *labels[] = {"Equipo", "Procesador", "Pantalla", "Teclado"};
        for (int i = 0; i < 4; i++) {
            char v[200]; snprintf(v, sizeof v, "%s", hwget(keys[i]));
            text(fs, pad, y, labels[i], C_MUTED);
            uint32_t u[200]; int n = (int)utf8_to32(v, u, 200);
            if (n > maxc) { u[maxc - 1] = 0x2026; u[maxc] = 0; }
            to_utf8(u, v, sizeof v);
            y += fs->h + 1; text(fs, pad, y, v, C_TEXT); y += fs->h + 7;
        }
        text(fs, pad, y, "Memoria", C_MUTED);
        snprintf(b, sizeof b, "%ld de %ld MB", used / 1024, tot / 1024);
        text(fs, side - pad - text_w(fs, b), y, b, C_TEXT); y += fs->h + 3;
        bar(pad, y, side - 2 * pad, 7, ramf, ramf > 0.85f ? C_WARN : C_TEAL, C_LINE); y += 7 + 12;
        dot(pad + 3, y + fs->h / 2, 4, net_on ? C_GOOD : C_LINE);
        text(fs, pad + 14, y, "Red", C_MUTED);
        { char v[200]; snprintf(v, sizeof v, "%s", net_on ? net : "sin conexión"); uint32_t u[200]; int n = (int)utf8_to32(v, u, 200); if (n > maxc - 5) { u[maxc - 5] = 0x2026; u[maxc - 4] = 0; } to_utf8(u, v, sizeof v); text(fs, side - pad - text_w(fs, v), y, v, net_on ? C_TEXT : C_MUTED); }
        y += fs->h + 5;
        dot(pad + 3, y + fs->h / 2, 4, ia_on ? C_GOOD : C_LINE);
        text(fs, pad + 14, y, "IA externa", C_MUTED);
        snprintf(b, sizeof b, "%s", ia_on ? (cfg("ia_proveedor")[0] ? cfg("ia_proveedor") : "groq") : "apagada");
        text(fs, side - pad - text_w(fs, b), y, b, ia_on ? C_TEAL : C_MUTED);
        y += fs->h + 16;
        text(fs, pad, y, "TENTÁCULOS", C_TEAL); y += fs->h + 8;
        for (int i = 0; i < ntent && y < bottom - fs->h - 8; i++) {
            int on = !strcmp(tents[i].estado, "activo");
            dot(pad + 3, y + fs->h / 2, 3, on ? C_TEAL : C_LINE);
            text(fs, pad + 14, y, tents[i].nombre, on ? C_TEXT : C_MUTED);
            snprintf(b, sizeof b, on ? "activo" : "fase %s", tents[i].fase);
            text(fs, side - pad - text_w(fs, b), y, b, C_MUTED);
            y += fs->h + 5;
        }
    }

    /* ---- conversación ---- */
    int cx = side + 26, cw = W - side - 52, ih = fb->h + 22;
    int iy = bottom - ih - 14;
    int maxc = cw / fb->w - 2;
    int y = iy - 16;
    int skip = scroll, hidden = 0;
    for (int m = nmsg - 1; m >= 0 && y > top + 10; m--) {
        int st[80];
        int n = wrap_lines(msgs[m].t, msgs[m].who == 0 ? maxc - 6 : maxc, st, 79);
        int tag = msgs[m].who == 1 || msgs[m].who == 3 || msgs[m].who == 4;
        int bh = n * (fb->h + 3) + 16 + (tag ? fs->h + 4 : 0);
        if (skip > 0) { skip--; hidden++; continue; }
        y -= bh + 10;
        if (y < top + 10) { hidden++; break; }
        int bx = cx, bwid = cw;
        uint32_t bg = C_PANEL, fg = C_TEXT;
        if (msgs[m].who == 0) { bwid = 0; for (int i = 0; i < n; i++) { int l = (st[i + 1] - st[i]) * fb->w; if (l > bwid) bwid = l; } bwid += 28; if (bwid > cw) bwid = cw; bx = cx + cw - bwid; bg = C_USER; }
        if (msgs[m].who == 2) { bg = C_BG; fg = C_MUTED; }
        rrect(bx, y, bwid, bh, 10, bg);
        if (tag) rect(bx, y + 8, 3, bh - 16, who_color(msgs[m].who));
        int tx0 = bx + (msgs[m].who == 0 ? 14 : 16);
        for (int i = 0; i < n; i++) {
            int xx = tx0, s0 = st[i], ln = y + 8 + i * (fb->h + 3);
            if (st[i + 1] - s0 >= 2 && msgs[m].t[s0] == '-' && msgs[m].t[s0 + 1] == ' ') { draw_cp(fb, xx + 2, ln, 0x2022, who_color(msgs[m].who == 0 ? -1 : msgs[m].who)); xx += fb->w; s0 += 1; }
            for (int k = s0; k < st[i + 1]; k++) if (msgs[m].t[k] != '\n') xx += draw_cp(fb, xx, ln, msgs[m].t[k], fg);
        }
        if (tag) { char tg[200]; uint32_t tc = who_color(msgs[m].who);
            if (msgs[m].who == 3) snprintf(tg, sizeof tg, "IA externa · %s", cfg("ia_proveedor")[0] ? cfg("ia_proveedor") : "groq");
            else if (msgs[m].who == 4) { char u[200] = ""; FILE *uf = fopen("/run/octopus/web-url.txt", "r"); if (uf) { if (fgets(u, sizeof u, uf)) u[strcspn(u, "\n")] = 0; fclose(uf); } snprintf(tg, sizeof tg, "página web · %s", u[0] ? u : "navegador"); }
            else { snprintf(tg, sizeof tg, "OCTOPUS"); tc = C_MUTED; }
            text(fs, tx0, y + bh - fs->h - 6, tg, tc); }
    }
    if (hidden > 0) draw_cp(fs, cx + cw / 2, top + 4, 0x25B2, C_MUTED);

    /* ---- entrada ---- */
    rrect(cx, iy, cw, ih, 10, C_PANEL);
    rect(cx, iy + ih - 2, cw, 2, pending[0] ? C_WARN : ia_on ? C_TEAL : C_LINE);
    int xx = cx + 14, ty = iy + 11;
    xx += draw_cp(fb, xx, ty, 0x25B8, pending[0] ? C_WARN : C_TEAL) + fb->w / 2;
    int vis = cw / fb->w - 6, startc = ilen > vis ? ilen - vis : 0;
    if (!ilen && !pending[0]) text(fb, xx, ty, ia_on ? "Preguntá o escribí un comando…  (ayuda)" : "Escribí una instrucción…  (ayuda)", C_MUTED);
    if (!ilen && pending[0]) text(fb, xx, ty, "Confirmá con: si    ·    cancelá con: no", C_WARN);
    for (int i = startc; i < ilen; i++) xx += draw_cp(fb, xx, ty, input[i], C_TEXT);
    if (dead) xx += draw_cp(fb, xx + 2, ty, dead, C_WARN);
    if ((now & 1) || ilen) rect(xx + 2, ty, 2, fb->h, C_TEAL);
    flush();
}

/* ---------- comandos de nivel 1 ---------- */
static void fold(const char *in, char *out, size_t max) { /* minúsculas, sin tildes */
    uint32_t u[512]; size_t n = utf8_to32(in, u, 512), k = 0;
    for (size_t i = 0; i < n && k + 1 < max; i++) {
        uint32_t c = u[i];
        if (c >= 'A' && c <= 'Z') c += 32;
        const char *from = "ÁÉÍÓÚÜÑáéíóúüñ", *to = "aeiouunaeiouun";
        uint32_t f[16]; utf8_to32(from, f, 16);
        for (int j = 0; f[j]; j++) if (c == f[j]) c = (uint32_t)to[j];
        if (c == 0xBF || c == 0xA1) continue;
        out[k++] = c < 128 ? (char)c : '?';
    }
    out[k] = 0;
}
static int has(const char *s, const char *w) { return strstr(s, w) != NULL; }
static int has_palabra(const char *s, const char *w) {     /* como has, pero palabra entera: "ram" no está en "programa" */
    size_t l = strlen(w);
    for (const char *p = s; (p = strstr(p, w)); p++)
        if ((p == s || !((p[-1] >= 'a' && p[-1] <= 'z') || p[-1] == '_')) && !((p[l] >= 'a' && p[l] <= 'z') || p[l] == '_')) return 1;
    return 0;
}

static void cmd_hardware(void) {
    char b[4000] = "Esto detectó octo-hal al arrancar:\n";
    for (int i = 0; i < nhw; i++) { strncat(b, hw[i], sizeof b - strlen(b) - 2); strncat(b, "\n", sizeof b - strlen(b) - 1); }
    add(1, "%s", b);
}
static void cmd_files(const char *path) {
    if (strstr(path, "..")) { add(1, "Ruta rechazada: no se permite '..'."); audit("archivos.denegado", path); return; }
    DIR *d = opendir(path);
    if (!d) { add(1, "No puedo abrir %s.", path); return; }
    char b[3000]; snprintf(b, sizeof b, "Contenido de %s:\n", path);
    struct dirent *e; int n = 0;
    while ((e = readdir(d)) && n < 60) {
        if (e->d_name[0] == '.') continue;
        char p[512]; struct stat st; snprintf(p, sizeof p, "%s/%s", strcmp(path, "/") ? path : "", e->d_name);
        int isdir = !stat(p, &st) && S_ISDIR(st.st_mode);
        char line[300]; snprintf(line, sizeof line, isdir ? "  [carpeta] %s\n" : "  %s\n", e->d_name);
        strncat(b, line, sizeof b - strlen(b) - 1); n++;
    }
    closedir(d);
    if (!n) strncat(b, "  (vacío)\n", sizeof b - strlen(b) - 1);
    strncat(b, "Los discos de esta computadora no se montan: OCTOPUS no los modifica.", sizeof b - strlen(b) - 1);
    add(1, "%s", b);
    audit("archivos.listar", path);
}
static void help(void) {
    add(1, "Comandos del nivel 1 (sin IA):\n"
           "  hardware        lo que detecté de esta computadora\n"
           "  memoria         uso de RAM\n"
           "  discos          discos conectados (no se montan)\n"
           "  archivos [ruta] listar una carpeta del sistema OCTOPUS\n"
           "  red             estado de la red · red prueba: probar Internet\n"
           "  drivers         drivers que OCTOPUS activó solo\n"
           "  wifi            redes Wi-Fi · wifi conectar RED clave · wifi olvidar RED\n"
           "  navegador [DIR] Firefox a pantalla completa (Ctrl+Q vuelve a OCTOPUS)\n"
           "  web DIRECCIÓN    abrir una página en texto (ej: web wikipedia.org)\n"
           "  buscar TEXTO    buscar en la web · ir N: seguir el enlace N\n"
           "  resumir         la IA resume la página abierta\n"
           "  escanear        equipos de tu red · puertos IP: puertos de un equipo\n"
           "  resumir riesgos la IA explica los riesgos del último escaneo\n"
           "  ia              IA externa opcional (estado, clave, proveedor)\n"
           "Mantenimiento del equipo (hardware y software):\n"
           "  diagnostico     informe completo: placas y drivers, red, Wi-Fi, sonido, batería, errores\n"
           "  arreglá ALGO    la IA revisa y arregla sola (ej: arreglá el wifi; no se escucha nada)\n"
           "                  mirar es libre; cada cambio te pide permiso y guarda un punto de retorno\n"
           "  linux COMANDO   terminal con permisos (ej: linux lspci -nnk · linux apk add nano) · linux: la lista\n"
           "  cambios         cambios hechos al sistema · deshacer [ID]: volver atrás\n"
           "  ssh             que una IA de otra PC (ej. Claude Desktop) use OCTOPUS · ssh prender|apagar|llave CLAVE\n"
           "  notificar       avisos al celular con ntfy (tema, mail, texto)\n"
           "  recordá X · recuerdos · olvidar · guardar en pendrive\n"
           "  creá un programa que…  la IA lo escribe en Python, lo prueba y te pide permiso para guardarlo\n"
           "  programas · usar NOMBRE DATO · borrar programa NOMBRE   (sin internet; los archivos quedan en Programas)\n"
           "  tentaculos      módulos instalados y planificados\n"
           "  perfil          perfil elegido según los recursos\n"
           "  registro        últimas acciones registradas\n"
           "  teclado us|latam|es\n"
           "  fecha · limpiar · version · apagar · reiniciar");
}

/* en el escritorio la distribución del teclado la maneja labwc */
static void teclado_escritorio(void) { if (escritorio()) run_async("/octopus/bin/octo-teclado", layout_names[layout], NULL); }

/* ---------- programas con varios argumentos (sin shell de por medio) ---------- */
static int run_v(char *const argv[], char *out, size_t n) {
    int pfd[2]; if (pipe(pfd)) return -1;
    pid_t p = fork();
    if (p == 0) { int nul = open("/dev/null", O_RDONLY); dup2(nul, 0); dup2(pfd[1], 1); dup2(pfd[1], 2); close(pfd[0]); execv(argv[0], argv); _exit(127); }
    close(pfd[1]);
    size_t len = 0; ssize_t r;
    while (len + 1 < n && (r = read(pfd[0], out + len, n - len - 1)) > 0) len += (size_t)r;
    out[len] = 0; close(pfd[0]);
    int st = 0; waitpid(p, &st, 0);
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}
/* toma la próxima palabra o "texto entre comillas" de *p */
static void palabra(const char **p, char *o, size_t n) {
    const char *s = *p; size_t k = 0; while (*s == ' ') s++;
    char fin = ' '; if (*s == '"') { fin = '"'; s++; }
    while (*s && *s != fin && k < n - 1) o[k++] = *s++;
    if (*s == fin) s++;
    o[k] = 0; *p = s;
}
static void cmd_wifi(const char *raw) {
    const char *b = "/octopus/bin/octo-wifi";
    if (access(b, X_OK)) { add(1, "Esta imagen no trae Wi-Fi (está en la de 64 bits sobre Alpine)."); return; }
    const char *a = raw + 4; char sub[32], red[128] = "", clave[128] = "", out[3000] = "";
    palabra(&a, sub, sizeof sub); for (char *c = sub; *c; c++) *c = (char)tolower((unsigned char)*c);
    if (!strcmp(sub, "conectar")) {
        palabra(&a, red, sizeof red); palabra(&a, clave, sizeof clave);
        if (!red[0]) { add(1, "Uso: wifi conectar RED clave   (con espacios: wifi conectar \"Mi Casa\" clave)"); return; }
        add(2, "Conectando a %s...", red); draw();
        char *v[] = {(char *)b, "conectar", red, clave[0] ? clave : NULL, NULL};
        run_v(v, out, sizeof out); memset(clave, 0, sizeof clave);
        add(1, "%s", out);
    } else if (!strcmp(sub, "olvidar")) {
        palabra(&a, red, sizeof red); char *v[] = {(char *)b, "olvidar", red, NULL}; run_v(v, out, sizeof out); add(1, "%s", out);
    } else if (!strcmp(sub, "estado")) {
        char *v[] = {(char *)b, "estado", NULL}; run_v(v, out, sizeof out); add(1, "Wi-Fi:\n%s", out);
    } else {
        add(2, "Buscando redes Wi-Fi..."); draw();
        char *v[] = {(char *)b, "redes", NULL}; run_v(v, out, sizeof out);
        add(1, "Redes Wi-Fi:\n%s\nPara conectarte: wifi conectar RED clave", out);
    }
}

/* ---------- navegador gráfico: le prestamos la pantalla y el teclado a Firefox ---------- */
static int tty_fd;
static void type_cp(uint32_t c);
static void canal_estado(void);
static char pend_desde[24];      /* cuándo apareció el pedido actual (mismo formato que los nombres de entrada/) */
static void drain_input(void);
static void cmd_navegador(const char *raw) {
    const char *b = "/octopus/bin/octo-navegador";
    if (access(b, X_OK)) { add(1, "Esta imagen no trae navegador gráfico. Usá: web DIRECCIÓN (navegador de texto)."); return; }
    const char *a = strchr(raw, ' '); char url[600] = "";
    if (a) palabra(&a, url, sizeof url);
    audit("navegador", url[0] ? url : "inicio");
    if (escritorio()) {                            /* en el escritorio Firefox abre en su ventana, sin esperar */
        add(2, "Abriendo Firefox%s%s en una ventana nueva.", url[0] ? " en " : "", url);
        run_async(b, url[0] ? url : NULL, NULL); return;
    }
    add(2, "Abriendo Firefox%s%s. Para volver a OCTOPUS cerralo (Ctrl+Q).", url[0] ? " en " : "", url); draw();
    if (tty_fd >= 0) { ioctl(tty_fd, KDSETMODE, KD_TEXT); ioctl(tty_fd, KDSKBMODE, K_UNICODE); }
    pid_t p = fork();
    if (p == 0) { int nul = open("/dev/null", O_RDWR); dup2(nul, 0); execl(b, b, url[0] ? url : (char *)0, (char *)0); _exit(127); }
    long t0 = uptime_ms(); int st = 0; if (p > 0) waitpid(p, &st, 0);
    if (tty_fd >= 0) { ioctl(tty_fd, KDSETMODE, KD_GRAPHICS); ioctl(tty_fd, KDSKBMODE, K_OFF); }
    drain_input();
    /* cage devuelve distinto de 0 al cerrar con Ctrl+Q: solo es falla si no llegó a abrir */
    add(1, (WIFEXITED(st) && WEXITSTATUS(st) == 0) || uptime_ms() - t0 > 8000 ? "Volviste de Firefox." : "Firefox no pudo abrir (mirá /run/octopus/navegador.log).");
}

/* ---------- puerta SSH: una IA de otra PC usa OCTOPUS por MCP (octo-ssh) ---------- */
static void cmd_ssh(const char *raw) {
    const char *b = "/octopus/bin/octo-ssh";
    if (access(b, X_OK)) { add(1, "Esta imagen no trae la puerta SSH (está en la de 64 bits)."); return; }
    const char *a = raw + 3; while (*a == ' ') a++;
    char sub[64]; fold(a, sub, sizeof sub);
    char out[1500] = "";
    if (!strncmp(sub, "prender", 7) || !strncmp(sub, "encender", 8) || !strncmp(sub, "activar", 7)) {
        int r = run_capture(b, "prender", out, sizeof out);
        add(1, "%s%s", out, r ? "" : "Solo entra quien tenga una llave autorizada, y solo a la puerta MCP: nunca a una consola.\n"
            "Lo delicado te lo pregunto acá antes de hacerlo. Para ver la IP: ssh. Para cerrarla: ssh apagar.");
    }
    else if (!strncmp(sub, "apagar", 6) || !strncmp(sub, "cerrar", 6)) { run_capture(b, "apagar", out, sizeof out); add(1, "SSH %s", out); }
    else if (!strncmp(sub, "vincular", 8) || !strncmp(sub, "olvidar", 7)) { run_capture(b, sub[0] == 'v' ? "vincular" : "olvidar", out, sizeof out); add(1, "%s", out); }
    else if (!strncmp(sub, "llave ", 6)) { const char *k = a + 6; while (*k == ' ') k++; run_arg2 = k; run_capture(b, "llave", out, sizeof out); add(1, "%s", out); }
    else {
        run_capture(b, "estado", out, sizeof out);
        add(1, "Puerta SSH para IA remotas (Claude Desktop y otras):\n%s\n"
               "Cómo: instalá la extensión OCTOPUS en Claude de tu PC y escribí acá: ssh vincular. Después alcanza con prender la puerta.\n"
               "Comandos: ssh prender · ssh apagar · ssh vincular · ssh olvidar (quita todas las PC)", out);
    }
}

/* textos largos (diagnóstico, terminal): en varios mensajes de hasta 1800 caracteres y 60 renglones */
static void add_largo(int who, const char *t) {
    while (*t) {
        size_t n = 0, ult = 0; int ren = 0;
        while (t[n] && n < 1800 && ren < 60) { if (t[n] == '\n') { ren++; ult = n + 1; } n++; }
        if (t[n] && ult) n = ult;
        add(who, "%.*s", (int)n, t); t += n;
    }
}
static char *leer_txt(const char *p) { FILE *f = fopen(p, "r"); if (!f) return NULL; char *b = calloc(1, 4096); size_t n = fread(b, 1, 4095, f); b[n] = 0; fclose(f); return b; }
/* detalle del pedido para la tarjeta de la pantalla de inicio (titulo=, dato=, detalle=) */
static void pedido_panel(const char *txt) {
    mkdir(PANEL, 0700); FILE *f = fopen(PANEL "/pedido.tmp", "w"); if (!f) return;
    fputs(txt, f); fclose(f); rename(PANEL "/pedido.tmp", PANEL "/pedido.txt");
}
/* ---------- IA local (octo-infer + octo-agent) ---------- */
static int ia_local(char *modelo, size_t n) {
    FILE *f = fopen("/run/octopus/ia-local.txt", "r"); char l[700]; int st = 0;
    if (modelo) modelo[0] = 0;
    while (f && fgets(l, sizeof l, f)) {
        l[strcspn(l, "\n")] = 0;
        if (!strcmp(l, "estado=lista")) st = 2; else if (!strcmp(l, "estado=cargando")) st = 1;
        if (modelo && !strncmp(l, "modelo=", 7)) snprintf(modelo, n, "%s", l + 7);
    }
    if (f) fclose(f);
    return st;
}
static void cmd_agente(const char *a1, const char *a2) {
    if (!strcmp(a1, "usar") || !strcmp(a1, "programas") || !strcmp(a1, "borrar") || (!strcmp(a1, "continuar") && !access("/run/octopus/agente/crear.json", F_OK))) add(2, "Un momento…");
    else if (!strcmp(a1, "crear") || !strcmp(a1, "cambiar")) add(2, "Escribiendo el programa y probándolo en la jaula… (puede tardar uno o dos minutos)");
    else add(2, ia_local(NULL, 0) == 2 ? "Pensando con la IA local (sin internet)…" : "Pensando con la IA externa…");
    draw(); nmsg--;
    char out[16000] = ""; run_arg2 = a2;
    int rc = run_capture("/octopus/bin/octo-agent", a1, out, sizeof out);
    size_t L = strlen(out); while (L && out[L-1] == '\n') out[--L] = 0;
    add_largo(1, out[0] ? out : "La IA no respondió.");
    if (rc == 2) { snprintf(pending, sizeof pending, "agente"); char *b = leer_txt("/run/octopus/agente/pedido.txt"); pedido_panel(b ? b : ""); free(b); }
    else pending[0] = 0;
}
/* ---------- terminal con permisos (octo-linux): el dueño escribe "linux COMANDO" ---------- */
#define OCTO_LINUX "/octopus/bin/octo-linux"
static char linux_cmd[320], linux_id[64];
static void cmd_linux(const char *raw) {
    const char *c = raw + 5; while (*c == ' ') c++;
    char out[16000] = "";
    if (!*c) { run_capture(OCTO_LINUX, "comandos", out, sizeof out); add_largo(1, out[0] ? out : "Esta imagen no trae el tentáculo octo-linux."); return; }
    run_arg2 = c; int rg = run_capture(OCTO_LINUX, "riesgo", out, sizeof out);
    char *m = strchr(out, '\t'); m = m ? m + 1 : out;
    if (rg == 0) { run_arg2 = c; add(2, "$ %s", c); draw(); nmsg--; int r = run_capture(OCTO_LINUX, "ver", out, sizeof out); size_t L = strlen(out); while (L && out[L-1] == '\n') out[--L] = 0; static char tl[16400]; snprintf(tl, sizeof tl, "$ %s\n%s%s", c, out, r ? "\n(terminó con error)" : ""); add_largo(1, tl); return; }
    if (rg == 2) {
        snprintf(linux_cmd, sizeof linux_cmd, "%s", c); snprintf(pending, sizeof pending, "linux");
        char *d = strstr(out, "deshacer\t"); char det[600]; snprintf(det, sizeof det, "%.*s", (int)strcspn(m, "\n"), m);
        add(1, "Ese comando cambia el sistema:\n  %s\n%s.\nVolver atrás: %s¿Lo hago? (si/no)", c, det, d ? d + 9 : "no hace falta\n");
        char ped[800]; snprintf(ped, sizeof ped, "titulo=Terminal: cambiar\ndato=%s\ndetalle=Lo pediste vos. Antes guardo un punto de retorno. Para volver atrás: %s\n", c, d ? d + 9 : "no hace falta");
        pedido_panel(ped); audit("linux.pide", c); return;
    }
    add(1, "%s", rg == 3 ? m : "No pude revisar ese comando (¿falta octo-linux en esta imagen?).");
}
static void cmd_deshacer(const char *arg) {
    char out[4000] = ""; run_arg2 = arg[0] ? arg : "ultimo"; run_arg3 = "--ver";
    if (run_capture(OCTO_LINUX, "deshacer", out, sizeof out)) { add(1, "%s", out[0] ? out : "No hay nada para deshacer."); return; }
    char id[64] = "", cm[320] = "", de[320] = ""; sscanf(out, "%63[^\t]\t%319[^\t]\t%319[^\n]", id, cm, de);
    snprintf(linux_id, sizeof linux_id, "%s", id); snprintf(pending, sizeof pending, "deshacer");
    add(1, "Deshacer el cambio %s:\n  hecho: %s\n  para volver: %s\n¿Lo hago? (si/no)", id, cm, de);
    char ped[900]; snprintf(ped, sizeof ped, "titulo=Deshacer un cambio\ndato=%s\ndetalle=Vuelve a como estaba antes de: %s\n", de, cm); pedido_panel(ped);
}
static void cmd_ia_status(void) {
    const char *k = cfg("ia_clave");
    add(1, "IA externa (opcional, necesita Internet):\n  proveedor: %s\n  modelo: %s\n  clave: %s\n  estado: %s\nQué recibe la IA: tu mensaje, las últimas frases de la charla, un resumen del hardware y tus recuerdos. Nunca archivos ni registros sin pedirte permiso.\nComandos: ia clave X · ia proveedor groq|openrouter · ia modelo X · ia apagar · ia encender\nPara no tipear la clave: creá en un pendrive (o en la partición OCTODATA) un archivo octopus.txt con la línea  ia_clave=TU_CLAVE  y reiniciá.",
        cfg("ia_proveedor")[0] ? cfg("ia_proveedor") : "groq", cfg("ia_modelo")[0] ? cfg("ia_modelo") : "(predeterminado)",
        k[0] ? "configurada" : "no configurada", !k[0] ? "sin clave" : !strcmp(cfg("ia_activa"), "no") ? "apagada" : "activa");
}
static void ask_ai(const char *question) {
    add(2, "Consultando IA externa…");
    draw();
    nmsg--;
    FILE *f = fopen("/run/octopus/ia_entrada.txt", "w");
    if (!f) return;
    fprintf(f, "@@system\nSos OCTOPUS, un sistema operativo experimental, liviano y modular creado por Nicolás Bergese, que corre desde un pendrive. "
               "Respondé en español rioplatense, claro y breve (máximo 10 líneas), en texto plano sin markdown. "
               "En esta charla solo hablás: no ejecutás nada, no escaneás, no creás archivos ni trabajás en segundo plano. Nunca digas que hiciste, estás haciendo o vas a hacer algo, "
               "ni inventes resultados, archivos o demoras; si no está en los datos de abajo, decí que no lo hiciste y qué comando lo hace. "
               "Para revisar las redes Wi-Fi y su seguridad: «informe wifi». Si te piden arreglar, instalar o configurar algo del equipo, decí que lo pidan así: "
               "«arreglá ...» (ej. arreglá el wifi): ahí la IA de OCTOPUS mira el equipo con la terminal y propone cambios que el dueño aprueba. "
               "Para crear un programa: «creá un programa que...». Otros comandos: ayuda, diagnostico, linux COMANDO, cambios, deshacer, hardware, memoria, red, wifi, navegador, recordá, notificar.\n"
               "Computadora actual: ");
    for (int i = 0; i < nhw; i++) fprintf(f, "%s; ", hw[i]);
    { char es[3000] = ""; run_capture("/octopus/bin/octo-wifi", "estado", es, sizeof es); long t, u; mem_now(&t, &u); time_t ya = time(0); struct tm lt; localtime_r(&ya, &lt); char fe[40]; strftime(fe, sizeof fe, "%d/%m/%Y %H:%M", &lt);
      fprintf(f, "\nEstado ahora: versión %s; fecha y hora %s; RAM en uso %ld de %ld MB; ", VERSION, fe, u / 1024, t / 1024);
      struct ifaddrs *ia, *i; if (!getifaddrs(&ia)) { for (i = ia; i; i = i->ifa_next) if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET && strcmp(i->ifa_name, "lo")) { char ip[32]; inet_ntop(AF_INET, &((struct sockaddr_in *)i->ifa_addr)->sin_addr, ip, sizeof ip); fprintf(f, "IP de %s %s; ", i->ifa_name, ip); } freeifaddrs(ia); }
      for (char *c = es; *c; c++) if (*c == '\n') *c = ';';
      fprintf(f, "Wi-Fi: %s\nSi preguntan por estos datos, contestalos vos directamente; no mandes a la terminal.", es); }
    char mp[128]; snprintf(mp, sizeof mp, "%s/memoria.txt", persist_ok ? "/data/octopus" : "/run/octopus");
    FILE *m = fopen(mp, "r"); char l[400];
    if (m) { fprintf(f, "\nRecuerdos guardados por el usuario: "); while (fgets(l, sizeof l, m)) { l[strcspn(l, "\n")] = 0; fprintf(f, "%s. ", strchr(l, '\t') ? strchr(l, '\t') + 1 : l); } fclose(m); }
    fprintf(f, "\n");
    int start = nmsg - 9 < 0 ? 0 : nmsg - 9;
    for (int i = start; i < nmsg - 1; i++) {
        if (msgs[i].who != 0 && msgs[i].who != 3) continue;
        char u8[MSGLEN * 3]; to_utf8(msgs[i].t, u8, sizeof u8);
        if (strstr(u8, "clave")) continue;
        fprintf(f, "@@%s\n%s\n", msgs[i].who == 0 ? "user" : "assistant", u8);
    }
    fprintf(f, "@@user\n%s\n", question);
    fclose(f);
    static char out[12000];
    run_input = "/run/octopus/ia_entrada.txt";
    int rc = run_capture("/octopus/bin/octo-cloud", "ask", out, sizeof out);
    for (char *p = out; (p = strstr(p, "**")); ) memmove(p, p + 2, strlen(p + 2) + 1);
    size_t L = strlen(out); while (L && (out[L - 1] == '\n' || out[L - 1] == ' ')) out[--L] = 0;
    if (rc == 0) { add(3, "%s", out); data_append("historial.txt", "IA respondió"); }
    else add(1, "%s\nSigo funcionando con los comandos del nivel 1.", out[0] ? out : "No pude consultar la IA.");
    audit(rc == 0 ? "ia.consulta" : "ia.error", cfg("ia_proveedor")[0] ? cfg("ia_proveedor") : "groq");
}
static void wizard_next(void) {
    if (wiz == 1) add(1, "Primer uso (1/3) · ¿Qué teclado tiene esta computadora? Escribí: us, latam o es.");
    else if (wiz == 2) {
        if (persist_ok) { wiz = 3; wizard_next(); return; }
        if (strstr(persist_info, "sin_particion")) {
            char d[32] = "", lm[32] = ""; char *p = strstr(persist_info, "disco="); if (p) sscanf(p, "disco=%31s", d); p = strstr(persist_info, "libre_mb="); if (p) sscanf(p, "libre_mb=%31s", lm);
            add(1, "Primer uso (2/3) · Para recordar tu configuración, historial y memoria entre arranques, puedo crear una partición OCTODATA en el espacio libre de este pendrive (%s, unos %s MB).\nSolo escribe en el pendrive de OCTOPUS, nunca en el disco de la computadora. Si el pendrive tenía datos viejos en ese espacio, se pierden.\n¿La creo? (si/no)", d, lm);
            snprintf(pending, sizeof pending, "crear_datos");
        } else { add(1, "Primer uso (2/3) · No arranqué desde un pendrive (o no lo encuentro), así que esta sesión no se guarda."); wiz = 3; wizard_next(); }
    } else if (wiz == 3) {
        if (cfg("ia_clave")[0]) add(1, "Primer uso (3/3) · Ya tengo una clave de IA configurada. Escribí cualquier pregunta y la respondo con la IA externa. Comando ia para ver el estado.");
        else add(1, "Primer uso (3/3) · IA externa opcional y gratuita (Groq). Para no tipear la clave larga: en tu PC, creá en un pendrive un archivo llamado octopus.txt con esta línea:\n  ia_clave=TU_CLAVE\nConectalo y reiniciá OCTOPUS: la importo solo. También podés escribir: ia clave TU_CLAVE");
        cfg_set("primer_uso", "hecho"); cfg_save(); wiz = 0;
    }
}

static void cmd_web(const char *target, int search) {
    add(2, search ? "Buscando en la web…" : "Abriendo la página…");
    draw(); nmsg--;
    char out[60000] = "";
    run_arg2 = target;
    int rc = run_capture("/octopus/bin/octo-web", search ? "buscar" : "get", out, sizeof out);
    char title[256] = ""; FILE *tf = fopen("/run/octopus/web-title.txt", "r");
    if (tf) { if (fgets(title, sizeof title, tf)) title[strcspn(title, "\n")] = 0; fclose(tf); }
    char url[300] = ""; FILE *uf = fopen("/run/octopus/web-url.txt", "r");
    if (uf) { if (fgets(url, sizeof url, uf)) url[strcspn(url, "\n")] = 0; fclose(uf); }
    size_t L = strlen(out); while (L > 2 && out[L-1] == '\n' && out[L-2] == '\n') out[--L] = 0;
    if (rc == 0 && out[0]) add(4, "%s%s%s%s", title[0] ? "\xC2\xBB " : "", title, title[0] ? "\n" : "", out);
    else add(1, "%s", out[0] ? out : "No pude abrir la página.");
    if (url[0]) { char b[400]; snprintf(b, sizeof b, "web %s", url); audit("web", url); }
    data_append("historial.txt", search ? "búsqueda web" : "abrió una página");
}
static int web_follow(int n) {
    FILE *f = fopen("/run/octopus/web-links.txt", "r"); char l[2600]; int num; char url[2560];
    while (f && fgets(l, sizeof l, f)) if (sscanf(l, "%d\t%2559s", &num, url) == 2 && num == n) { fclose(f); cmd_web(url, 0); return 0; }
    if (f) fclose(f);
    return -1;
}

/* ---------- permisos pedidos por IA conectadas por MCP (octo-mcp) ---------- */
#define MCP_PEND "/run/octopus/mcp/pendientes"
/* muestra el programa del pedido pendiente, de a 12 renglones por mensaje (max = 0: todo) */
static void mcp_ver_codigo(int max) {
    char p[96]; if (!strcmp(pending, "agente")) snprintf(p, sizeof p, access("/run/octopus/agente/todo.txt", F_OK) ? "/run/octopus/agente/programa.py" : "/run/octopus/agente/todo.txt"); else snprintf(p, sizeof p, MCP_PEND "/%s.codigo", pending + 4);
    FILE *f = fopen(p, "r"); if (!f) { add(1, "Ese pedido no trae programa o ya venció."); return; }
    char r[200], blq[1500]; size_t lb = 0; int nl = 0;
    while (fgets(r, sizeof r, f)) {
        if (max && nl >= max) break;
        nl++;
        lb += snprintf(blq + lb, sizeof blq - lb, "%4d  %s%s", nl, r, strchr(r, '\n') ? "" : "\n");
        if (nl % 12 == 0 || lb > sizeof blq - 250) { add(2, "%s", blq); lb = 0; blq[0] = 0; }
    }
    if (lb) add(2, "%s", blq);
    fclose(f);
}
static void mcp_revisar(void) {
    if (!strncmp(pending, "mcp:", 4)) {            /* un permiso que ya venció no puede seguir esperando: se comía el mensaje siguiente (así se perdió una clave) */
        char v[96]; snprintf(v, sizeof v, MCP_PEND "/%s.pedido", pending + 4);
        if (access(v, F_OK)) { add(2, "El pedido de la IA conectada venció sin respuesta. No se hizo nada."); audit("mcp.vencido", pending + 4); pending[0] = 0; }
    }
    if (pending[0]) return;
    DIR *d = opendir(MCP_PEND); struct dirent *e; char id[24] = "";
    while (d && (e = readdir(d))) { char *x = strstr(e->d_name, ".pedido"); if (x && !x[7] && x - e->d_name < 24) { snprintf(id, sizeof id, "%.*s", (int)(x - e->d_name), e->d_name); break; } }
    if (d) closedir(d);
    if (!id[0]) return;
    char p[96]; snprintf(p, sizeof p, MCP_PEND "/%s.pedido", id);
    FILE *f = fopen(p, "r"); char l[700], cli[64] = "?", tit[64] = "?", dat[400] = "", sha[80] = "", ren[16] = "", byt[16] = "";
    while (f && fgets(l, sizeof l, f)) {
        l[strcspn(l, "\n")] = 0;
        if (!strncmp(l, "cliente=", 8)) snprintf(cli, sizeof cli, "%s", l + 8);
        else if (!strncmp(l, "titulo=", 7)) snprintf(tit, sizeof tit, "%s", l + 7);
        else if (!strncmp(l, "dato=", 5)) snprintf(dat, sizeof dat, "%s", l + 5);
        else if (!strncmp(l, "sha256=", 7)) snprintf(sha, sizeof sha, "%s", l + 7);
        else if (!strncmp(l, "renglones=", 10)) snprintf(ren, sizeof ren, "%s", l + 10);
        else if (!strncmp(l, "bytes=", 6)) snprintf(byt, sizeof byt, "%s", l + 6);
    }
    if (f) fclose(f); else return;
    snprintf(pending, sizeof pending, "mcp:%s", id);
    if (sha[0]) {                                  /* programa que la IA quiere guardar: el dueño lo puede ver entero */
        add(2, "Programa que quiere guardar: %s renglones, %s bytes, huella %.16s.", ren, byt, sha);
        mcp_ver_codigo(12);
        add(2, "Escribí \"ver codigo\" para verlo entero antes de decidir.");
    }
    add(1, "La IA \"%s\" (conectada por MCP) pide: %s%s%s\n¿Lo permito? (si/no)", cli, tit, dat[0] ? " → " : "", dat);
}
static void mcp_contestar(int si) {
    const char *id = pending + 4; char p[96];
    snprintf(p, sizeof p, MCP_PEND "/%s.pedido", id);
    if (access(p, F_OK)) add(1, "Ese pedido ya venció; la IA no hizo nada.");
    else {
        snprintf(p, sizeof p, MCP_PEND "/%s.%s", id, si ? "si" : "no");
        FILE *f = fopen(p, "w"); if (f) fclose(f);
        add(1, si ? "Permitido. La IA lo va a hacer y queda registrado." : "Rechazado. La IA no lo va a hacer.");
    }
    audit(si ? "mcp.permitido" : "mcp.denegado", id);
    pending[0] = 0;
}

/* "creá una calculadora de IVA", "haceme un programa que…", "programame…", "modificá el programa X…" */
static void handle(const char *raw);
static int pide_programa(const char *s) {
    const char *cortesia[] = {"por favor ", "che ", "octopus ", "quiero que ", "necesito que ", "me ", "podes ", "podrias ", NULL};
    for (int i = 0; cortesia[i]; i++) if (!strncmp(s, cortesia[i], strlen(cortesia[i]))) { s += strlen(cortesia[i]); i = -1; }
    const char *verbo[] = {"crea", "hace", "haga", "arma", "escrib", "genera", "programa", "desarrolla", "modifica", "mejora", "cambia", "corregi", "corrige", "arregla", "quiero un", "necesito un", NULL};
    const char *cosa[] = {"programa", "herramienta", "calculadora", "script", "python", "tentaculo", "conversor", "generador", "planilla", "excel", NULL};
    int v = 0, c = 0; const char *sp = strchr(s, ' '); if (!sp) return 0;
    for (int i = 0; verbo[i]; i++) if (!strncmp(s, verbo[i], strlen(verbo[i]))) v = 1;
    for (int i = 0; cosa[i]; i++) if (has(sp, cosa[i])) c = 1;
    return v && (c || !strncmp(s, "programame ", 11));
}
static void handle_orden(const char *raw) {
    char s[600]; fold(raw, s, sizeof s);
    char shown[600]; mask_secret(raw, shown, sizeof shown);
    add(0, "%s", shown);
    audit("instruccion", shown);
    data_append("historial.txt", shown);
    if (wiz == 1) {
        for (int i = 0; i < 3; i++) if (!strcmp(s, layout_names[i])) { layout = i; cfg_set("teclado", layout_names[i]); cfg_save(); teclado_escritorio(); add(1, "Teclado: %s.", layout_names[i]); wiz = 2; wizard_next(); return; }
    }
    if (!strcmp(pending, "crear_datos") && (!strcmp(s, "si") || !strcmp(s, "s") || !strcmp(s, "no") || !strcmp(s, "n"))) {
        pending[0] = 0;
        if (!strcmp(s, "si") || !strcmp(s, "s")) {
            add(2, "Creando la partición OCTODATA…"); draw();
            char out[600] = ""; int rc = run_capture("/octopus/bin/octo-persist", "crear", out, sizeof out);
            load_persist();
            add(1, "%s%s", out, rc == 0 ? "Desde ahora recuerdo tu configuración, historial y memoria." : "Sigo sin guardar datos.");
            if (persist_ok) { cfg_read("/run/octopus/importado.txt"); cfg_save(); }
            audit("persistencia.crear", rc == 0 ? "ok" : "error");
        } else add(1, "Listo, esta sesión no se guarda. Podés crearla después con: guardar en pendrive");
        if (wiz == 2) { wiz = 3; wizard_next(); }
        return;
    }
    if (!strcmp(pending, "actualizar")) {
        char *f = act_archivo; pending[0] = 0; canal_estado();
        if (strcmp(s, "si") && strcmp(s, "s")) { add(1, "No actualicé nada."); return; }
        add(2, "Actualizando… puede tardar varios minutos. No apagues ni saques el pendrive."); draw(); nmsg--;
        char o[1500] = ""; run_arg2 = f; int r = run_capture("/octopus/bin/octo-actualizar", "aplicar", o, sizeof o); audit("actualizar", r ? "falló" : f);
        add(1, "%s%s", o, r ? "" : "Para usarla, escribí: reiniciar"); return;
    }
    if (!strcmp(pending, "olvidar")) {
        pending[0] = 0;
        if (!strcmp(s, "si") || !strcmp(s, "s")) {
            const char *files[] = {"config.txt", "historial.txt", "memoria.txt", NULL};
            for (int i = 0; files[i]; i++) { char p[128]; snprintf(p, sizeof p, "%s/%s", persist_ok ? "/data/octopus" : "/run/octopus", files[i]); unlink(p); }
            ncfg = 0; audit("olvidar", "config, historial y memoria borrados");
            add(1, "Borré configuración, clave, historial y recuerdos. El registro de acciones se conserva.");
        } else add(1, "Cancelado.");
        return;
    }
    if (!strncmp(pending, "mcp:", 4) && (!strcmp(s, "ver codigo") || !strcmp(s, "codigo"))) { mcp_ver_codigo(0); add(1, "¿Lo permito? (si/no)"); return; }
    if (!strncmp(pending, "mcp:", 4)) {            /* solo un sí o un no contestan; cualquier otra cosa no decide por el dueño */
        int si = !strcmp(s, "si") || !strcmp(s, "s"), no = !strcmp(s, "no") || !strcmp(s, "n") || !strncmp(s, "cancel", 6);
        if (si || no) mcp_contestar(si); else add(1, "Primero contestame el permiso que está esperando: si o no. Después repetime esto.");
        return;
    }
    if (!strcmp(pending, "agente") && !access("/run/octopus/agente/crear.json", F_OK)) {      /* programa recién escrito: sí, no, verlo o pedir un cambio */
        if (!strcmp(s, "ver codigo") || !strcmp(s, "codigo")) { mcp_ver_codigo(0); add(1, "¿Lo guardo? (si/no) · o decime qué le cambio"); return; }
        if (strcmp(s, "si") && strcmp(s, "s") && strcmp(s, "no") && strcmp(s, "n") && strncmp(s, "cancel", 6)) { pending[0] = 0; canal_estado(); cmd_agente("cambiar", raw); return; }
    }
    if (!strcmp(pending, "agente")) { pending[0] = 0; canal_estado(); cmd_agente("continuar", (!strcmp(s, "si") || !strcmp(s, "s")) ? "si" : !strncmp(s, "uno por uno", 11) ? "uno" : "no"); return; }
    if (!strcmp(pending, "linux") || !strcmp(pending, "deshacer")) {
        int dl = pending[0] == 'd'; pending[0] = 0; canal_estado();
        if (strcmp(s, "si") && strcmp(s, "s")) { add(1, "Cancelado. No cambié nada."); audit(dl ? "deshacer.cancelado" : "linux.cancelado", dl ? linux_id : linux_cmd); return; }
        add(2, dl ? "Deshaciendo…" : "Guardando punto de retorno y aplicando…"); draw(); nmsg--;
        char out[16000] = ""; run_arg2 = dl ? linux_id : linux_cmd; run_capture(OCTO_LINUX, dl ? "deshacer" : "aplicar", out, sizeof out);
        size_t L = strlen(out); while (L && out[L-1] == '\n') out[--L] = 0;
        add_largo(1, out[0] ? out : "Sin respuesta de octo-linux."); return;
    }
    if (pending[0] && strcmp(pending, "crear_datos")) {
        if (!strcmp(s, "si") || !strcmp(s, "s")) {
            audit("confirmado", pending);
            draw();
            if (!strcmp(pending, "apagar")) exit(10);
            if (!strcmp(pending, "reiniciar")) exit(11);
        }
        add(1, "Cancelado.");
        pending[0] = 0;
        return;
    }
    long tot, used; mem_now(&tot, &used);
    if (!s[0]) return;
    {   /* trabajos, recetas y errores: sin IA */
        const char *d[] = {"seguí", "segui", "seguir", "trabajo", "recetas", "olvidar receta", "errores", "olvidar errores", "olvida el trabajo", "olvidá el trabajo", NULL};
        for (int i = 0; d[i]; i++) if (!strncmp(s, d[i], strlen(d[i])) && strlen(s) < 40) { cmd_agente("decir", raw); return; }
        if ((has(s, "impresora") || has(s, "bluetooth") || has(s, "office")) && !has(s, "?")) { cmd_agente("decir", raw); return; }      /* recetas de fábrica: andan sin IA */
    }
    /* Python en criollo: crear, usar, listar y borrar programas */
    if (!strncmp(s, "usar ", 5)) { const char *a = raw; while (*a == ' ') a++; a += 5; while (*a == ' ') a++; cmd_agente("usar", a); return; }
    if (!strcmp(s, "programas") || !strcmp(s, "mis programas") || !strcmp(s, "ver programas")) { cmd_agente("programas", NULL); return; }
    if (!strncmp(s, "borrar programa ", 16)) { cmd_agente("borrar", s + 16); return; }
    if (!strcmp(s, "actualizar") || !strcmp(s, "actualizate") || ((!strncmp(s, "actualiz", 8) || !strncmp(s, "instalar", 8)) && (has(s, "octopus") || has(s, "sistema") || has(s, "version")))) {
        char *f = act_archivo; f[0] = 0; run_capture("/octopus/bin/octo-actualizar", "buscar", f, sizeof act_archivo); f[strcspn(f, "\n")] = 0;
        if (!f[0]) { add(1, "No encontré ninguna versión para instalar. Bajala con el navegador de OCTOPUS, o copiala desde tu PC a la unidad OCTODATA (los archivos octopus-…parte1.bin y parte2.bin, sin unirlos), y escribí de nuevo: actualizar octopus"); return; }
        const char *n = strrchr(f, '/'); snprintf(pending, sizeof pending, "actualizar");
        add(1, "Encontré %s. Tenés la %s.\nCambio solo el sistema: tus datos, llaves, Wi-Fi y programas quedan igual, y la versión de ahora queda guardada por si hay que volver.\n¿La instalo? (si/no)", n ? n + 1 : f, VERSION); return;
    }
    if ((has(s, "guard") || has(s, "grab")) && (has(s, "pendrive") || has(s, " usb") || has(s, "todo")) && !has(s, "nota") && !has(s, "archivo") && !has(s, "programa")) { handle("persistencia"); return; }
    if (pide_programa(s)) { cmd_agente("crear", raw); return; }
    if ((has(s, "wifi") || has(s, "wi-fi")) && (has(s, "scan") || has(s, "informe") || has(s, "vulnerab") || has(s, "segur") || has(s, "analiz"))) {      /* escaneo real, no charla */
        add(2, "Mirando las redes Wi-Fi… (unos segundos)"); draw(); nmsg--;
        static char o[12000]; o[0] = 0; run_capture("/octopus/bin/octo-wifi", "informe", o, sizeof o); add_largo(1, o[0] ? o : "No pude mirar las redes Wi-Fi."); return;
    }
    {
        int palabras = 0; for (const char *c = s; *c; c++) if (*c != ' ' && (c == s || c[-1] == ' ')) palabras++;
        const char *pref[] = {"web ", "ir ", "abrir ", "buscar ", "recorda", "notificar", "ia ", "teclado", "puertos ", "archivos", "ls ", "ssh", "wifi", "navegador", "linux", "deshacer", NULL};
        int cmd = 0; for (int i = 0; pref[i]; i++) if (!strncmp(s, pref[i], strlen(pref[i]))) cmd = 1;
        /* pedidos de mantenimiento: con IA externa también van al agente (que usa la terminal con permisos) */
        const char *arreglo[] = {"arregl", "repar", "revis", "diagnostica", "instal", "desinstal", "configur", "conect", "no anda", "no funciona", "no me anda",
            "no se escucha", "no se ve", "no detecta", "no reconoce", "no carga", "no tengo", "no hay", "falla", "driver", "controlador", "firmware", "actualiz",
            "optimiz", "mantenimiento", "brillo", "volumen", "sonido", "audio", "touchpad", "bateria", "pantalla", "paquete", "modulo",
            "barra", "reloj", "zona horaria", "en hora", "hora del", "la hora a", "fondo", "el tema", "un tema", "tema ", "la letra", "letras", "mas grande", "mas chic", "color", "oscur", "escritorio", NULL};
        int fix = 0; for (int i = 0; arreglo[i]; i++) if (has(s, arreglo[i])) fix = 1;
        if (!cmd && ((ia_local(NULL, 0) == 2 && palabras >= 4) || (fix && palabras >= 2 && cfg("ia_clave")[0] && strcmp(cfg("ia_activa"), "no")))) { cmd_agente("orden", raw); return; }
    }
    if (!strcmp(s, "linux") || !strncmp(s, "linux ", 6)) cmd_linux(raw);
    else if (!strcmp(s, "cambios")) { char out[8000] = ""; run_capture(OCTO_LINUX, "cambios", out, sizeof out); add_largo(1, out[0] ? out : "Esta imagen no trae octo-linux."); }
    else if (!strcmp(s, "deshacer") || !strncmp(s, "deshacer ", 9)) { const char *a = raw + 8; while (*a == ' ') a++; cmd_deshacer(a); }
    else if ((has(s, "arregl") || has(s, "repar")) && !(cfg("ia_clave")[0] && strcmp(cfg("ia_activa"), "no")) && ia_local(NULL, 0) != 2)
        add(1, "Para arreglar sola, OCTOPUS necesita una IA: la local (en equipos grandes) o una externa gratis (ia clave TU_CLAVE, de console.groq.com).\n"
               "Sin IA igual podés: diagnostico (te dice qué falla) y linux COMANDO (terminal con permisos).");
    else if (!strcmp(s, "ssh") || !strncmp(s, "ssh ", 4)) cmd_ssh(raw);
    else if (!strcmp(s, "wifi") || !strncmp(s, "wifi ", 5)) cmd_wifi(raw);
    else if (!strcmp(s, "navegador") || !strncmp(s, "navegador ", 10) || !strcmp(s, "firefox")) cmd_navegador(raw);
    else if (has(s, "ayuda") || !strcmp(s, "?") || has(s, "help") || has(s, "que podes")) help();
    else if (!strncmp(s, "hola", 4) || has(s, "buen")) add(1, "Hola. Soy OCTOPUS en su primer nacimiento: todavía no tengo IA, pero ya sé arrancar, reconocer esta computadora y registrar lo que hago. Escribí ayuda.");
    else if (has(s, "hardware") || has(s, "equipo") || has(s, "computadora") || has(s, "procesador") || has(s, "cpu")) cmd_hardware();
    else if (has(s, "memoria") || has_palabra(s, "ram")) add(1, "RAM: %ld MB en uso de %ld MB (%ld%%).", used / 1024, tot / 1024, tot ? used * 100 / tot : 0);
    else if (has(s, "disco")) { char b[2000] = "Discos detectados (solo lectura de datos del sistema, no se montan):\n"; for (int i = 0; i < nhw; i++) if (!strncmp(hw[i], "disco=", 6)) { strncat(b, "  ", sizeof b - strlen(b) - 1); strncat(b, hw[i] + 6, sizeof b - strlen(b) - 2); strncat(b, "\n", sizeof b - strlen(b) - 1); } add(1, "%s", b); }
    else if (!strncmp(s, "archivos", 8) || !strncmp(s, "ls", 2)) { const char *p = strchr(raw, ' '); cmd_files(p && p[1] ? p + 1 : "/"); }
    else if (!strncmp(s, "red", 3) || has_palabra(s, "ip") || has(s, "internet") || has(s, "conexion")) cmd_red(has(s, "prueba") || has(s, "internet"));
    else if (has(s, "driver") || has(s, "controlador")) cat_file("Drivers cargados automáticamente por el tentáculo drivers (dispositivo, módulo, resultado):", "/run/octopus/drivers.txt", "  Ningún driver adicional fue necesario.");
    else if (has(s, "tentacul") || has(s, "modulo")) { char b[2000] = "Tentáculos:\n"; for (int i = 0; i < ntent; i++) { char l[200]; snprintf(l, sizeof l, "  %s %-10s %s (%s)\n", !strcmp(tents[i].estado, "activo") ? "•" : "·", tents[i].nombre, tents[i].desc, !strcmp(tents[i].estado, "activo") ? "activo" : tents[i].fase); strncat(b, l, sizeof b - strlen(b) - 1); } add(1, "%s", b); }
    else if (has(s, "perfil") || has(s, "nivel")) add(1, "Perfil: %s · nivel de IA posible: %s.\nNivel 1 = sin modelo (este). Nivel 2 = modelo local pequeño (desde 4 GB). Nivel 3 = modelo local avanzado (desde 8 GB).\nCPU de 64 bits: %s · SSE2: %s.", hwget("perfil"), hwget("nivel_ia"), hwget("cpu_64bits"), hwget("sse2"));
    else if (has(s, "registro") || has(s, "historial")) {
        FILE *f = fopen("/run/octopus/registro.log", "r"); char lines[12][300]; int n = 0; char l[300];
        while (f && fgets(l, sizeof l, f)) { memcpy(lines[n % 12], l, sizeof l); n++; }
        if (f) fclose(f);
        char b[4000] = "Últimas acciones registradas:\n";
        for (int i = n > 12 ? n - 12 : 0; i < n; i++) strncat(b, lines[i % 12], sizeof b - strlen(b) - 1);
        add(1, "%s", b);
    }
    else if (!strncmp(s, "teclado", 7)) { for (int i = 0; i < 3; i++) if (has(s + 7, layout_names[i])) { layout = i; cfg_set("teclado", layout_names[i]); cfg_save(); teclado_escritorio(); add(1, "Teclado: %s.", layout_names[i]); audit("config.teclado", layout_names[i]); return; } add(1, "Opciones: teclado us, teclado latam, teclado es."); }
    else if (has(s, "fecha") || has(s, "hora")) { time_t t = time(0); struct tm tm; localtime_r(&t, &tm); add(1, "Reloj del equipo: %02d/%02d/%04d %02d:%02d (sin red no puedo verificarlo).", tm.tm_mday, tm.tm_mon + 1, tm.tm_year + 1900, tm.tm_hour, tm.tm_min); }
    else if (has(s, "limpiar")) { nmsg = 0; canal_add(-1, ""); }
    else if (has(s, "version") || has(s, "estado")) add(1, "OCTOPUS OS %s · interfaz lista a los %ld ms del arranque · RAM en uso %ld MB.", VERSION, boot_ms, used / 1024);
    else if (has(s, "apagar")) { snprintf(pending, sizeof pending, "apagar"); add(1, "Acción de riesgo: apagar la computadora. ¿Confirmás? (si/no)"); }
    else if (has(s, "reiniciar")) { snprintf(pending, sizeof pending, "reiniciar"); add(1, "Acción de riesgo: reiniciar la computadora. ¿Confirmás? (si/no)"); }
    else if (!strcmp(s, "ia local")) { char out[1500] = ""; run_capture("/octopus/bin/octo-infer", "estado", out, sizeof out); add(1, "IA local (sin internet):\n%s", out[0] ? out : "estado=apagada\nmotivo=esta imagen no trae el motor de IA local"); }
    else if (!strcmp(s, "ia") || !strncmp(s, "ia ", 3)) {
        const char *a = raw + 2; while (*a == ' ') a++;
        char sub[600]; fold(a, sub, sizeof sub);
        if (!strncmp(sub, "clave ", 6)) { const char *v = a + 6; while (*v == ' ') v++; { const char *pr = !strncmp(v, "sk-or-", 6) ? "openrouter" : !strncmp(v, "gsk_", 4) ? "groq" : NULL, *an = cfg("ia_proveedor"); if (pr && strcmp(pr, an[0] ? an : "groq")) { cfg_set("ia_proveedor", pr); cfg_set("ia_modelo", ""); } } cfg_set("ia_clave", v); cfg_save(); add(1, "Clave guardada%s. Probá preguntarme algo.", persist_ok ? " en el pendrive" : " solo para esta sesión"); audit("ia.clave", "configurada"); }
        else if (!strncmp(sub, "proveedor ", 10)) { cfg_set("ia_proveedor", sub + 10); cfg_save(); add(1, "Proveedor: %s.", sub + 10); }
        else if (!strncmp(sub, "modelo ", 7)) {
            char m[128]; const char *r = a + 7; while (*r == ' ') r++;
            size_t l = strcspn(r, " "); snprintf(m, sizeof m, "%.*s", (int)(l < 127 ? l : 127), r); r += l; while (*r == ' ') r++;
            cfg_set("ia_modelo", m); cfg_save(); add(1, "Modelo: %s.", m);
            if (*r) { char resto[600]; snprintf(resto, sizeof resto, "%s", r); handle(resto); }      /* dos órdenes pegadas juntas */
        }
        else if (!strcmp(sub, "apagar")) { cfg_set("ia_activa", "no"); cfg_save(); add(1, "IA externa apagada. Solo comandos del nivel 1."); }
        else if (!strcmp(sub, "encender")) { cfg_set("ia_activa", "si"); cfg_save(); add(1, "IA externa encendida."); }
        else cmd_ia_status();
    }
    else if (!strncmp(s, "notificar", 9)) {
        const char *a = raw + 9; while (*a == ' ') a++;
        char sub[600]; fold(a, sub, sizeof sub);
        if (!strncmp(sub, "tema ", 5)) { cfg_set("ntfy_tema", a + 5); cfg_save(); add(1, "Tema de ntfy: %s. Instalá la app ntfy en el celular y suscribite a ese tema. Usá un nombre difícil de adivinar: cualquiera que lo sepa puede leer los avisos.", a + 5); }
        else if (!strncmp(sub, "mail ", 5)) { cfg_set("ntfy_mail", a + 5); cfg_save(); add(1, "También pediré a ntfy que reenvíe los avisos a %s (sujeto a los límites de ntfy).", a + 5); }
        else { char out[400] = ""; run_arg2 = a[0] ? a : "Prueba de aviso desde OCTOPUS"; run_capture("/octopus/bin/octo-cloud", "notificar", out, sizeof out); add(1, "%s", out); audit("notificar", run_arg2 ? "" : ""); }
    }
    else if (!strncmp(s, "recorda ", 8) || !strncmp(s, "recordar ", 9)) { const char *a = strchr(raw, ' ') + 1; data_append("memoria.txt", a); add(1, "Lo recuerdo%s: %s", persist_ok ? " (guardado en el pendrive)" : " durante esta sesión", a); audit("memoria.guardar", "recuerdo"); }
    else if (has(s, "diagnostico")) {
        static char dg[20000]; dg[0] = 0; add(2, "Revisando el equipo…"); draw(); nmsg--;
        if (!run_capture(OCTO_LINUX, "diagnostico", dg, sizeof dg) && dg[0]) { size_t L = strlen(dg); while (L && dg[L-1] == '\n') dg[--L] = 0; add_largo(1, dg); }
        char b[3000]; snprintf(b, sizeof b, "Pendrive:\n  persistencia: %s\n", persist_info[0] ? persist_info : "sin datos");
        FILE *f = fopen("/run/octopus/importado.txt", "r"); char l[400]; int n = 0;
        while (f && fgets(l, sizeof l, f)) { n++; char *e = strchr(l, '='); if (e) { e[1] = 0; strncat(b, "  importado: ", sizeof b - strlen(b) - 1); strncat(b, l, sizeof b - strlen(b) - 1); strncat(b, "…\n", sizeof b - strlen(b) - 1); } }
        if (f) fclose(f);
        if (!n) strncat(b, "  importado: nada\n", sizeof b - strlen(b) - 1);
        DIR *d = opendir("/sys/block"); struct dirent *e;
        while (d && (e = readdir(d))) { if (e->d_name[0] == '.') continue; char p2[64], lk[300]; snprintf(p2, sizeof p2, "/sys/block/%s", e->d_name); ssize_t k = readlink(p2, lk, sizeof lk - 1); if (k > 0) { lk[k] = 0; char ln[120]; snprintf(ln, sizeof ln, "  disco %s %s\n", e->d_name, strstr(lk, "/usb") ? "(USB)" : ""); strncat(b, ln, sizeof b - strlen(b) - 1); } }
        if (d) closedir(d);
        FILE *g = fopen("/run/octopus/persist.log", "r"); char ll[12][200]; int c = 0;
        while (g && fgets(ll[c % 12], 200, g)) { if (!strstr(ll[c % 12], "usb count")) c++; }
        if (g) fclose(g);
        for (int i = c > 12 ? c - 12 : 0; i < c; i++) { strncat(b, "  ", sizeof b - strlen(b) - 1); strncat(b, ll[i % 12], sizeof b - strlen(b) - 1); }
        add(1, "%s", b);
    }
    else if (has(s, "recuerdos")) cat_file("Lo que me pediste recordar:", persist_ok ? "/data/octopus/memoria.txt" : "/run/octopus/memoria.txt", "  Nada todavía. Usá: recordá ALGO");
    else if (!strcmp(s, "olvidar")) { snprintf(pending, sizeof pending, "olvidar"); add(1, "Voy a borrar configuración, clave de IA, historial y recuerdos guardados. ¿Confirmás? (si/no)"); }
    else if (has(s, "guardar en pendrive") || has(s, "persistencia")) { load_persist(); if (persist_ok) add(1, "Ya guardo todo en el pendrive (%s).", persist_info); else { wiz = 0; int w = wiz; wiz = 2; wizard_next(); wiz = w; } }
    else if (!strncmp(s, "web ", 4) || !strncmp(s, "ir a ", 5) || !strncmp(s, "abrir ", 6)) { const char *u = strchr(raw, ' ') + 1; if (!strncmp(u, "a ", 2)) u += 2; cmd_web(u, 0); }
    else if (!strncmp(s, "buscar ", 7)) cmd_web(strchr(raw, ' ') + 1, 1);
    else if (!strncmp(s, "ir ", 3) && isdigit((unsigned char)s[3])) { if (web_follow(atoi(s + 3))) add(1, "No hay un enlace con ese número. Abrí una página primero."); }
    else if (has(s, "resumir") || has(s, "resumi ") || !strcmp(s, "resumi")) {
        FILE *f = fopen("/run/octopus/web-text.txt", "r");
        if (!f) { add(1, "Primero abrí una página con: web DIRECCIÓN"); }
        else if (!cfg("ia_clave")[0]) { add(1, "Para resumir necesito la IA. Configurá la clave con: ia clave TU_CLAVE"); fclose(f); }
        else { static char body[8000]; size_t n = fread(body, 1, sizeof body - 1, f); body[n] = 0; fclose(f); char q[8300]; snprintf(q, sizeof q, "Resumí en 5 líneas, en español, el contenido de esta página web:\n%s", body); ask_ai(q); }
    }
    else if (has(s, "escanear") || has(s, "red local") || (has(s, "equipos") && has(s, "red"))) {
        add(2, "Escaneando tu red local… (unos segundos)"); draw(); nmsg--;
        char out[8000] = ""; run_capture("/octopus/bin/octo-scan", "red", out, sizeof out);
        add(1, "%s\n(Auditoría solo de tu red. Para ver puertos de un equipo: puertos IP)", out[0] ? out : "No pude escanear.");
        audit("scan.red", "");
    }
    else if (!strncmp(s, "puertos ", 8)) {
        const char *ip = raw + 8; while (*ip == ' ') ip++;
        add(2, "Revisando puertos de %s…", ip); draw(); nmsg--;
        char out[6000] = ""; run_arg2 = ip; run_capture("/octopus/bin/octo-scan", "puertos", out, sizeof out);
        add(1, "%s", out[0] ? out : "No pude escanear.");
        audit("scan.puertos", ip);
    }
    else if (has(s, "resumir riesgos") || has(s, "explicar riesgos") || (has(s, "riesgos") && has(s, "explica"))) {
        FILE *f = fopen("/run/octopus/scan.txt", "r");
        if (!f) { add(1, "Primero hacé un escaneo: escanear  o  puertos IP"); }
        else if (!cfg("ia_clave")[0]) { add(1, "Para explicar los riesgos necesito la IA. Configurá: ia clave TU_CLAVE"); fclose(f); }
        else { static char d[4000]; size_t n = fread(d, 1, sizeof d - 1, f); d[n] = 0; fclose(f); char q[4300]; snprintf(q, sizeof q, "Sos un auditor de seguridad. Estos son puertos/equipos de MI PROPIA red. Explicá en español, por cada puerto o equipo, qué riesgo implica y cómo lo cierro o lo aseguro, en pasos concretos. Si te falta un dato, decime qué comando de OCTOPUS usar. Resultado del escaneo:\n%s", d); ask_ai(q); }
    }
    else if (ia_local(NULL, 0) == 2) cmd_agente("orden", raw);
    else if (ia_local(NULL, 0) == 1 && !(cfg("ia_clave")[0] && strcmp(cfg("ia_activa"), "no"))) add(1, "La IA local todavía está cargando el modelo. Probá en un momento (estado: ia local).");
    else if (cfg("ia_clave")[0] && strcmp(cfg("ia_activa"), "no")) ask_ai(raw);
    else add(1, "Todavía no entiendo eso. En el nivel 1 OCTOPUS no tiene IA: solo reconoce comandos. Escribí ayuda para ver la lista, o ia para conectar una IA externa.");
}

/* ---------- teclado ---------- */
typedef struct { uint16_t k; uint32_t n, s, a; } km_t;
static const km_t km_us[] = {
    {KEY_GRAVE,'`','~',0},{KEY_1,'1','!',0},{KEY_2,'2','@',0},{KEY_3,'3','#',0},{KEY_4,'4','$',0},{KEY_5,'5','%',0},{KEY_6,'6','^',0},{KEY_7,'7','&',0},{KEY_8,'8','*',0},{KEY_9,'9','(',0},{KEY_0,'0',')',0},
    {KEY_MINUS,'-','_',0},{KEY_EQUAL,'=','+',0},{KEY_LEFTBRACE,'[','{',0},{KEY_RIGHTBRACE,']','}',0},{KEY_SEMICOLON,';',':',0},{KEY_APOSTROPHE,'\'','"',0},{KEY_BACKSLASH,'\\','|',0},
    {KEY_COMMA,',','<',0},{KEY_DOT,'.','>',0},{KEY_SLASH,'/','?',0},{KEY_102ND,'\\','|',0},{0,0,0,0}};
#define DEAD_ACUTE 0x1B4
#define DEAD_DIAER 0x1A8
#define DEAD_GRAVE 0x160
static const km_t km_latam[] = {
    {KEY_GRAVE,'|',0xB0,0xAC},{KEY_1,'1','!',0},{KEY_2,'2','"','@'},{KEY_3,'3','#',0xB7},{KEY_4,'4','$','~'},{KEY_5,'5','%',0},{KEY_6,'6','&',0xAC},{KEY_7,'7','/',0},{KEY_8,'8','(',0},{KEY_9,'9',')',0},{KEY_0,'0','=',0},
    {KEY_MINUS,'\'','?','\\'},{KEY_EQUAL,0xBF,0xA1,0},{KEY_LEFTBRACE,DEAD_ACUTE,DEAD_DIAER,0},{KEY_RIGHTBRACE,'+','*','~'},{KEY_SEMICOLON,0xF1,0xD1,0},{KEY_APOSTROPHE,'{','[','^'},{KEY_BACKSLASH,'}',']','`'},
    {KEY_COMMA,',',';',0},{KEY_DOT,'.',':',0},{KEY_SLASH,'-','_',0},{KEY_102ND,'<','>',0},{KEY_Q,'q','Q','@'},{0,0,0,0}};
static const km_t km_es[] = {
    {KEY_GRAVE,0xBA,0xAA,'\\'},{KEY_1,'1','!','|'},{KEY_2,'2','"','@'},{KEY_3,'3',0xB7,'#'},{KEY_4,'4','$','~'},{KEY_5,'5','%',0},{KEY_6,'6','&',0xAC},{KEY_7,'7','/',0},{KEY_8,'8','(',0},{KEY_9,'9',')',0},{KEY_0,'0','=',0},
    {KEY_MINUS,'\'','?',0},{KEY_EQUAL,0xA1,0xBF,0},{KEY_LEFTBRACE,DEAD_GRAVE,'^','['},{KEY_RIGHTBRACE,'+','*',']'},{KEY_SEMICOLON,0xF1,0xD1,0},{KEY_APOSTROPHE,DEAD_ACUTE,DEAD_DIAER,'{'},{KEY_BACKSLASH,0xE7,0xC7,'}'},
    {KEY_COMMA,',',';',0},{KEY_DOT,'.',':',0},{KEY_SLASH,'-','_',0},{KEY_102ND,'<','>',0},{0,0,0,0}};
static const km_t *layouts[] = {km_us, km_latam, km_es};
static const char letters[] = "qwertyuiopasdfghjklzxcvbnm";
static const uint16_t letter_keys[] = {KEY_Q,KEY_W,KEY_E,KEY_R,KEY_T,KEY_Y,KEY_U,KEY_I,KEY_O,KEY_P,KEY_A,KEY_S,KEY_D,KEY_F,KEY_G,KEY_H,KEY_J,KEY_K,KEY_L,KEY_Z,KEY_X,KEY_C,KEY_V,KEY_B,KEY_N,KEY_M};

static uint32_t compose(uint32_t d, uint32_t c) {
    const char *base = "aeiouAEIOU";
    const uint32_t acute[] = {0xE1,0xE9,0xED,0xF3,0xFA,0xC1,0xC9,0xCD,0xD3,0xDA};
    const uint32_t diaer[] = {0xE4,0xEB,0xEF,0xF6,0xFC,0xC4,0xCB,0xCF,0xD6,0xDC};
    const uint32_t grave[] = {0xE0,0xE8,0xEC,0xF2,0xF9,0xC0,0xC8,0xCC,0xD2,0xD9};
    for (int i = 0; i < 10; i++) if (c == (uint32_t)base[i]) return d == DEAD_ACUTE ? acute[i] : d == DEAD_DIAER ? diaer[i] : grave[i];
    return 0;
}

static void type_cp(uint32_t c);
/* una clave de IA que llega (del celular, de un pendrive o pegada) nunca contesta una pregunta pendiente ni llega a la IA: se guarda y la pregunta sigue esperando */
static void handle(const char *raw) {
    char s[600]; fold(raw, s, sizeof s);
    if (strncmp(s, "ia clave ", 9) || !pending[0]) { handle_orden(raw); return; }
    char p[sizeof pending]; memcpy(p, pending, sizeof p); pending[0] = 0; handle_orden(raw); if (!pending[0]) memcpy(pending, p, sizeof p);
}
/* mientras se procesa una orden la pantalla de inicio muestra "pensando" */
static void procesar(const char *u8) {
    int c = escritorio(); if (c) { FILE *f = fopen(PANEL "/ocupado", "w"); if (f) fclose(f); }
    handle(u8);
    if (c) unlink(PANEL "/ocupado");
}
/* órdenes que llegan desde la pantalla de inicio (octo-panel las deja de a una, en orden) */
static int canal_leer(void) {
    if (!escritorio()) return 0;
    DIR *d = opendir(PANEL "/entrada"); if (!d) return 0;
    char nom[8][64]; int k = 0; struct dirent *e;
    while ((e = readdir(d)) && k < 8) {
        size_t L = strlen(e->d_name);
        if (L > 4 && L < 64 && !strcmp(e->d_name + L - 4, ".msg")) snprintf(nom[k++], 64, "%s", e->d_name);
    }
    closedir(d);
    for (int i = 1; i < k; i++) for (int j = i; j > 0 && strcmp(nom[j - 1], nom[j]) > 0; j--) { char t[64]; memcpy(t, nom[j], 64); memcpy(nom[j], nom[j - 1], 64); memcpy(nom[j - 1], t, 64); }
    for (int i = 0; i < k; i++) {
        char p[128], t[800] = ""; snprintf(p, sizeof p, PANEL "/entrada/%s", nom[i]);
        int fd = open(p, O_RDONLY | O_NOFOLLOW); ssize_t n = fd >= 0 ? read(fd, t, sizeof t - 1) : -1;
        if (fd >= 0) close(fd);
        unlink(p);
        if (n <= 0) continue;
        t[n] = 0;
        for (char *c = t; *c; c++) if ((unsigned char)*c < 0x20) *c = ' ';
        char *a = t; while (*a == ' ') a++;
        size_t L = strlen(a); while (L && a[L - 1] == ' ') a[--L] = 0;
        /* un si/no que llegó antes de que apareciera el pedido actual (clics de más mientras se hacía el anterior) no vale */
        int sino = !strcmp(a, "si") || !strcmp(a, "s") || !strcmp(a, "no") || !strcmp(a, "n");
        if (sino && pending[0] && strncmp(nom[i], pend_desde, 17) < 0) { add(2, "Ignoré un «%s» que llegó antes de esta pregunta. Contestá de nuevo.", a); continue; }
        if (*a) { procesar(a); canal_estado(); }
    }
    return k;
}
/* qué confirmación espera el asistente (si/no): la pantalla de inicio muestra los botones */
static void canal_estado(void) {
    static char antes[40] = "\1";                  /* la página borra "espera" al contestar: no se reescribe hasta que cambie */
    if (!escritorio() || !strcmp(antes, pending)) return;
    snprintf(antes, sizeof antes, "%s", pending);
    if (pending[0]) { struct timeval tv; gettimeofday(&tv, NULL); snprintf(pend_desde, sizeof pend_desde, "%011ld%06ld", (long)tv.tv_sec, (long)tv.tv_usec); }
    mkdir(PANEL, 0700);
    FILE *f = fopen(PANEL "/espera.tmp", "w"); if (!f) return;
    fprintf(f, "%s\n", pending); fclose(f); rename(PANEL "/espera.tmp", PANEL "/espera");
}
static void key(int code) {
    if (code == KEY_LEFTSHIFT || code == KEY_RIGHTSHIFT) return;
    if (ctrl && code == KEY_L) { nmsg = 0; canal_add(-1, ""); return; }
    if (code == KEY_F1) { help(); return; }
    if (code == KEY_F2) { cmd_hardware(); return; }
    if (code == KEY_F3) { cmd_files("/"); return; }
    if (code == KEY_PAGEUP) { if (scroll < nmsg - 1) scroll++; return; }
    if (code == KEY_PAGEDOWN) { if (scroll > 0) scroll--; return; }
    if (code == KEY_CAPSLOCK) { caps = !caps; return; }
    if (code == KEY_BACKSPACE) { if (dead) dead = 0; else if (ilen) ilen--; return; }
    if (code == KEY_ESC) { ilen = 0; dead = 0; return; }
    if (code == KEY_ENTER || code == KEY_KPENTER) {
        input[ilen] = 0;
        char u8[800]; to_utf8(input, u8, sizeof u8);
        ilen = 0; dead = 0;
        procesar(u8);
        return;
    }
    uint32_t c = 0;
    for (int i = 0; i < 26; i++) if (letter_keys[i] == code) { c = (uint32_t)letters[i]; if (shift ^ caps) c -= 32; }
    if (code == KEY_SPACE) c = ' ';
    for (const km_t *m = layouts[layout]; m->k; m++) if (m->k == code) { uint32_t v = altgr ? m->a : shift ? m->s : m->n; if (v) c = v; else if (altgr) c = 0; }
    if (!c) return;
    type_cp(c);
}
static void type_cp(uint32_t c) {
    if (c == DEAD_ACUTE || c == DEAD_DIAER || c == DEAD_GRAVE) { dead = c; return; }
    if (dead) {
        uint32_t r = compose(dead, c);
        uint32_t standalone = dead == DEAD_ACUTE ? 0xB4 : dead == DEAD_DIAER ? 0xA8 : '`';
        dead = 0;
        if (r) c = r;
        else if (ilen < 250) input[ilen++] = standalone;
    }
    if (ilen < 250) input[ilen++] = c;
}

static int kfd[32], nk;
static void scan_input(void) {
    for (int i = 0; i < nk; i++) close(kfd[i]);
    nk = 0;
    for (int i = 0; i < 32 && nk < 32; i++) {
        char p[32]; snprintf(p, sizeof p, "/dev/input/event%d", i);
        int fd = open(p, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        unsigned long bits[KEY_MAX / (8 * sizeof(long)) + 1] = {0};
        ioctl(fd, EVIOCGBIT(EV_KEY, sizeof bits), bits);
        if (bits[KEY_A / (8 * sizeof(long))] & (1UL << (KEY_A % (8 * sizeof(long))))) kfd[nk++] = fd; else close(fd);
    }
}

static int tty_fd = -1;
/* lo que se tipeó en Firefox no tiene que aparecer en OCTOPUS */
static void drain_input(void) { struct input_event ev; for (int i = 0; i < nk; i++) while (read(kfd[i], &ev, sizeof ev) > 0) {} }
static void restore_tty(void) { if (tty_fd >= 0) { ioctl(tty_fd, KDSETMODE, KD_TEXT); ioctl(tty_fd, KDSKBMODE, K_UNICODE); } }

static void birth(void) {
    for (int f = 0; f <= 24; f++) {
        rect(0, 0, W, H, C_BG);
        int s = H / 9;
        octopus(W / 2, H / 2 - s / 2, s, f / 24.0f);
        if (f > 10) {
            const char *t = "OCTOPUS OS";
            text(FB_TITLE, (W - text_w(FB_TITLE, t)) / 2, H / 2 + s * 2, t, blend(C_BG, C_TEXT, (f - 10) * 255 / 14));
            const char *u = "primer nacimiento · fase 0";
            text(FB_BODY, (W - text_w(FB_BODY, u)) / 2, H / 2 + s * 2 + FB_TITLE->h + 10, u, blend(C_BG, C_TEAL, (f - 10) * 255 / 14));
        }
        flush();
        msleep(45);
    }
    msleep(700);
}

#ifdef OCTO_SDL
static void sdl_tam(int w, int h) {
    W = w; H = h; free(bb); bb = calloc((size_t)W * H, 4);
    if (tex) SDL_DestroyTexture(tex);
    tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, W, H);
    FB_SMALL = W >= 1200 ? &font_m : &font_s; FB_BODY = W >= 1000 ? &font_m : &font_s; FB_TITLE = W >= 800 ? &font_l : &font_m;
}
/* 1 = hay que redibujar */
static volatile sig_atomic_t mostrar_pedido;
static void al_mostrar(int s) { (void)s; mostrar_pedido = 1; }
static int sdl_evento(SDL_Event *e) {
    if (e->type == SDL_QUIT) exit(0);              /* solo al apagar (SIGTERM): cerrar la ventana no la termina */
    if (e->type == SDL_WINDOWEVENT && e->window.event == SDL_WINDOWEVENT_CLOSE) { SDL_HideWindow(win); return 0; }
    if (e->type == SDL_WINDOWEVENT && (e->window.event == SDL_WINDOWEVENT_SIZE_CHANGED || e->window.event == SDL_WINDOWEVENT_EXPOSED)) {
        int w, h; SDL_GetRendererOutputSize(ren, &w, &h); if (w != W || h != H) sdl_tam(w, h); return 1;
    }
    if (e->type == SDL_MOUSEWHEEL) { if (e->wheel.y > 0 && scroll < nmsg - 1) scroll++; if (e->wheel.y < 0 && scroll > 0) scroll--; return 1; }
    if (e->type == SDL_TEXTINPUT) {
        const unsigned char *u = (const unsigned char *)e->text.text;
        while (*u) {                               /* UTF-8 -> código */
            uint32_t c = *u; int n = c < 0x80 ? 0 : c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3;
            c &= n ? (0x3F >> n) : 0x7F; u++;
            for (int i = 0; i < n && (*u & 0xC0) == 0x80; i++, u++) c = c << 6 | (*u & 0x3F);
            type_cp(c);
        }
        return 1;
    }
    if (e->type == SDL_KEYDOWN) {
        SDL_Keycode k = e->key.keysym.sym; int code = 0;
        ctrl = (e->key.keysym.mod & KMOD_CTRL) != 0;
        if (k == SDLK_RETURN || k == SDLK_KP_ENTER) code = KEY_ENTER; else if (k == SDLK_BACKSPACE) code = KEY_BACKSPACE;
        else if (k == SDLK_ESCAPE) code = KEY_ESC; else if (k == SDLK_F1) code = KEY_F1; else if (k == SDLK_F2) code = KEY_F2;
        else if (k == SDLK_F3) code = KEY_F3; else if (k == SDLK_PAGEUP) code = KEY_PAGEUP; else if (k == SDLK_PAGEDOWN) code = KEY_PAGEDOWN;
        else if (ctrl && k == SDLK_l) code = KEY_L;
        if (code) { key(code); return 1; }
    }
    return 0;
}
#endif

int main(void) {
#ifdef OCTO_SDL
    /* cerrar la ventana la oculta: el asistente sigue atendiendo la pantalla de inicio y los permisos de las IA.
     * octo-escritorio la vuelve a mostrar con SIGUSR1 (menú Inicio > Asistente). OCTO_OCULTO=1: arranca oculta. */
    SDL_SetHint(SDL_HINT_QUIT_ON_LAST_WINDOW_CLOSE, "0");
    signal(SIGUSR1, al_mostrar);
    if (SDL_Init(SDL_INIT_VIDEO)) { fprintf(stderr, "octo-shell: %s\n", SDL_GetError()); return 2; }
    win = SDL_CreateWindow("OCTOPUS", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, 1000, 640,
                           SDL_WINDOW_RESIZABLE | (getenv("OCTO_OCULTO") && getenv("OCTO_OCULTO")[0] ? SDL_WINDOW_HIDDEN : 0));
    ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE) : NULL;
    if (!ren) { fprintf(stderr, "octo-shell: %s\n", SDL_GetError()); return 2; }
    { int w, h; SDL_GetRendererOutputSize(ren, &w, &h); sdl_tam(w, h); }
    SDL_StartTextInput();
    BPP = 32;
#else
    int fd = open("/dev/fb0", O_RDWR);
    if (fd < 0) { fprintf(stderr, "octo-shell: no hay /dev/fb0\n"); return 2; }
    struct fb_var_screeninfo vi; struct fb_fix_screeninfo fi;
    ioctl(fd, FBIOGET_VSCREENINFO, &vi); ioctl(fd, FBIOGET_FSCREENINFO, &fi);
    W = (int)vi.xres; H = (int)vi.yres; BPP = (int)vi.bits_per_pixel; LINE = (int)fi.line_length;
    if (BPP != 16 && BPP != 24 && BPP != 32) { fprintf(stderr, "octo-shell: %d bpp no soportado\n", BPP); return 2; }
    fbmem = mmap(0, (size_t)LINE * H, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    bb = malloc((size_t)W * H * 4);
    if (fbmem == MAP_FAILED || !bb) return 3;
    FB_SMALL = W >= 1200 ? &font_m : &font_s;
    FB_BODY = W >= 1000 ? &font_m : &font_s;
    FB_TITLE = W >= 800 ? &font_l : &font_m;
    tty_fd = open("/dev/tty1", O_RDWR | O_CLOEXEC);
    if (tty_fd >= 0) { ioctl(tty_fd, KDSETMODE, KD_GRAPHICS); ioctl(tty_fd, KDSKBMODE, K_OFF); }
    atexit(restore_tty);
    scan_input();
#endif

    load_hw(); load_tents();
    load_persist();
    run_async("/octopus/bin/octo-infer", "iniciar", NULL);
    if (persist_ok) cfg_read("/data/octopus/config.txt");
    int imported = cfg_read("/run/octopus/importado.txt");
    for (int i = 0; i < 3; i++) if (!strcmp(cfg("teclado"), layout_names[i])) layout = i;
    cfg_save();
#ifndef OCTO_SDL
    birth();
#endif
    boot_ms = uptime_ms();
    add(2, "OCTOPUS arrancó en %ld ms. Todo corre en RAM; el disco de esta computadora no se toca.", boot_ms);
    add(1, "Hola. Soy OCTOPUS. Todavía no tengo inteligencia artificial: este es el nivel 1. Reconocí esta computadora (%s, %s MB de RAM) y elegí el perfil «%s». Escribí ayuda para empezar.", hwget("cpu"), hwget("ram_mb"), hwget("perfil"));
    if (!access("/octopus/bin/octo-infer", X_OK)) add(2, "Cargando la IA local en segundo plano. Cuando esté lista, hablame normal y voy a planificar y actuar (escribí: ia local para ver el estado).");
    if (!nk && !escritorio()) add(2, "No encontré teclado. Conectá uno por USB: lo busco cada pocos segundos.");
    if (persist_ok) add(2, "Identidad cargada desde el pendrive (partición OCTODATA).");
    if (imported > 0) add(1, "Importé %d valores de octopus.txt%s. Por seguridad, borrá ese archivo del pendrive desde tu PC.", imported, cfg("ia_clave")[0] ? " (incluida la clave de IA)" : "");
    if (cfg("ia_clave")[0] && strcmp(cfg("ia_activa"), "no")) add(1, "IA externa conectada (%s). Preguntame lo que quieras; las respuestas de la IA aparecen con borde verde. Sin Internet sigo con los comandos.", cfg("ia_proveedor")[0] ? cfg("ia_proveedor") : "groq");
    if (strcmp(cfg("primer_uso"), "hecho")) { wiz = cfg("teclado")[0] ? 2 : 1; wizard_next(); }
    audit("arranque", VERSION);
    draw();

    long tot, used; mem_now(&tot, &used);
    int s = open("/dev/ttyS0", O_WRONLY | O_NONBLOCK | O_NOCTTY);
    if (s >= 0) { dprintf(s, "OCTOPUS_READY uptime_ms=%ld mem_used_kb=%ld mem_total_kb=%ld fb=%dx%dx%d keyboards=%d\n", boot_ms, used, tot, W, H, BPP, nk); close(s); }
    FILE *rf = fopen("/run/octopus/ready", "w");
    if (rf) { fprintf(rf, "uptime_ms=%ld mem_used_kb=%ld\n", boot_ms, used); fclose(rf); }

    int ticks = 0;
    for (;;) {
        int dirty = 0;
#ifdef OCTO_SDL
        SDL_Event e; int r = SDL_WaitEventTimeout(&e, 250);
        if (r) { dirty |= sdl_evento(&e); while (SDL_PollEvent(&e)) dirty |= sdl_evento(&e); }
        if (mostrar_pedido) { mostrar_pedido = 0; SDL_ShowWindow(win); SDL_RaiseWindow(win); dirty = 1; }
        if (!r) { static int sub; if (++sub % 4) r = -1; }   /* el reloj de abajo sigue contando de a 1 s */
        if (0) {
            struct pollfd pf[1]; int i = 0;
#else
        struct pollfd pf[32];
        for (int i = 0; i < nk; i++) { pf[i].fd = kfd[i]; pf[i].events = POLLIN; }
        int r = poll(pf, (nfds_t)nk, 1000);
        if (r > 0) for (int i = 0; i < nk; i++) {
#endif
            if (!(pf[i].revents & POLLIN)) continue;
            struct input_event ev;
            while (read(pf[i].fd, &ev, sizeof ev) == sizeof ev) {
                if (ev.type != EV_KEY) continue;
                if (ev.code == KEY_LEFTSHIFT || ev.code == KEY_RIGHTSHIFT) shift = ev.value != 0;
                else if (ev.code == KEY_RIGHTALT) altgr = ev.value != 0;
                else if (ev.code == KEY_LEFTCTRL || ev.code == KEY_RIGHTCTRL) ctrl = ev.value != 0;
                else if (ev.value) { key(ev.code); dirty = 1; }
            }
        }
        if (r == 0 && ++ticks % 5 == 0) {
            int before = nk; if (!escritorio()) scan_input();
            if (nk != before || ticks == 5) { run_capture("/octopus/bin/octo-hal", NULL, NULL, 0); load_hw(); }
            if (nk > before) add(2, "Teclado detectado.");
            dirty = 1;
        }
        if (r == 0 && ticks % 30 == 0) dirty = 1; /* reloj y RAM */
        { char antes = pending[0]; mcp_revisar(); if (pending[0] != antes) dirty = 1; }
        if (canal_leer()) dirty = 1;
        canal_estado();
        if (r == 0 && !notified && cfg("ntfy_tema")[0] && ticks % 3 == 0) {
            char v[200] = ""; net_summary(v, sizeof v);
            if (strstr(v, ".") && !strstr(v, ":")) { char m[300]; snprintf(m, sizeof m, "OCTOPUS encendido en %s y conectado (%s).", hwget("equipo"), v); run_async("/octopus/bin/octo-cloud", "notificar", m); notified = 1; audit("notificar", "arranque"); }
        }
        if (dirty) draw();
    }
}
