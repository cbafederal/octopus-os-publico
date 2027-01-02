/* octo-logo: la pantalla de carga de OCTOPUS. Dibuja directo en /dev/fb0, desde que prende el kernel hasta que aparece el escritorio, sin nada de texto.
 *   octo-logo mostrar [DATOS]   el pulpo dormido, el nombre y una luz que recorre una línea. SIGUSR1: abre los ojos. SIGTERM: se va y deja la imagen puesta (la siguiente sigue igual)
 *   octo-logo texto             devuelve la consola de texto (rescate, instalador sin ventanas)
 * Lo que haya en /dev/.octo-aviso se escribe abajo («la última vez se apagó de golpe…»). Si cambia la pantalla (entra el controlador de video de verdad), se vuelve a dibujar.
 * Solo escribe con pwrite: si el fb viejo desaparece da error y se abre el nuevo, no se cae. */
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/kd.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define AVISO "/dev/.octo-aviso"
static unsigned char *dat; static int L, H, ex, ey, ew, eh, nl, al; static const unsigned char *dib, *ojos, *letras;
static volatile sig_atomic_t despertar, salir; static void s_usr(int s) { (void)s; despertar = 1; } static void s_term(int s) { (void)s; salir = 1; }
static int fb = -1, W, A, bpp, paso; static struct fb_var_screeninfo v; static struct fb_fix_screeninfo fx; static unsigned char *buf;      /* buf: 3 bytes por punto */
static const unsigned char F[3] = {5, 7, 15};

static void modo(int m) { int t = open("/dev/tty0", O_RDWR | O_NOCTTY); if (t < 0) t = open("/dev/console", O_RDWR | O_NOCTTY); if (t >= 0) { ioctl(t, KDSETMODE, m); close(t); } }
static int leer(const char *p) {
    int f = open(p, O_RDONLY | O_CLOEXEC); struct stat st; if (f < 0 || fstat(f, &st) || st.st_size < 20 || !(dat = malloc((size_t)st.st_size))) return 0;
    size_t n = 0; ssize_t k; while (n < (size_t)st.st_size && (k = read(f, dat + n, (size_t)st.st_size - n)) > 0) n += (size_t)k;
    close(f); uint16_t c[8]; if (memcmp(dat, "OLOG", 4)) return 0; memcpy(c, dat + 4, 16); L = c[0]; H = c[1]; ex = c[2]; ey = c[3]; ew = c[4]; eh = c[5]; nl = c[6]; al = c[7];
    dib = dat + 20; ojos = dib + L * H * 3; letras = ojos + ew * eh * 3; return letras < dat + n;
}
static int abrir(void) {
    if (fb >= 0) close(fb);
    fb = open("/dev/fb0", O_RDWR | O_CLOEXEC); if (fb < 0) return 0;
    if (ioctl(fb, FBIOGET_VSCREENINFO, &v) || ioctl(fb, FBIOGET_FSCREENINFO, &fx)) return 0;
    /* con «quiet» el kernel no enciende la pantalla del fb hasta que alguien escribe texto, y acá nadie escribe: sin esto, por UEFI quedaba la imagen de la BIOS congelada */
    struct fb_var_screeninfo u = v; u.activate = FB_ACTIVATE_NOW | FB_ACTIVATE_FORCE; ioctl(fb, FBIOPUT_VSCREENINFO, &u); ioctl(fb, FBIOBLANK, FB_BLANK_UNBLANK); ioctl(fb, FBIOGET_VSCREENINFO, &v);
    W = (int)v.xres; A = (int)v.yres; bpp = (int)v.bits_per_pixel / 8; paso = (int)fx.line_length; if (bpp < 2 || W < 320 || A < 200 || W > 16384 || A > 16384) return 0;
    free(buf); return (buf = malloc((size_t)W * (size_t)A * 3)) != NULL;
}
static int mandar(int x, int y, int w, int h) {
    static unsigned char *r; static int cab; if (x < 0) { w += x; x = 0; } if (y < 0) { h += y; y = 0; } if (x + w > W) w = W - x; if (y + h > A) h = A - y; if (w <= 0 || h <= 0) return 1;
    int todo = w * bpp == paso && x == 0, n = w * bpp; (void)todo; if (n > cab) { free(r); r = malloc((size_t)n); cab = n; if (!r) { cab = 0; return 0; } }
    for (int j = y; j < y + h; j++) {
        const unsigned char *o = buf + ((size_t)j * (size_t)W + (size_t)x) * 3; unsigned char *q = r;
        for (int i = 0; i < w; i++, o += 3) { uint32_t c = ((uint32_t)o[0] >> (8 - v.red.length) << v.red.offset) | ((uint32_t)o[1] >> (8 - v.green.length) << v.green.offset) | ((uint32_t)o[2] >> (8 - v.blue.length) << v.blue.offset); for (int b = 0; b < bpp; b++) *q++ = (unsigned char)(c >> (8 * b)); }
        if (pwrite(fb, r, (size_t)n, ((off_t)j + v.yoffset) * paso + ((off_t)x + v.xoffset) * bpp) != n) return 0;
    }
    return 1;
}
/* achica o agranda promediando: sin escalones */
static void escalar(const unsigned char *o, int ow, int oh, int dx, int dy, int dw, int dh) {
    for (int j = 0; j < dh; j++) { int y = dy + j; if (y < 0 || y >= A) continue; double y0 = (double)j * oh / dh, y1 = (double)(j + 1) * oh / dh; if (y1 - y0 < 1) { double m = (y0 + y1) / 2; y0 = m - .5; y1 = m + .5; }
        for (int i = 0; i < dw; i++) { int x = dx + i; if (x < 0 || x >= W) continue; double x0 = (double)i * ow / dw, x1 = (double)(i + 1) * ow / dw, s[3] = {0}, t = 0; if (x1 - x0 < 1) { double m = (x0 + x1) / 2; x0 = m - .5; x1 = m + .5; }
            for (int q = (int)(y0 < 0 ? -1 : y0); q < y1; q++) { double a = (q + 1 < y1 ? q + 1 : y1) - (q > y0 ? q : y0); int Y = q < 0 ? 0 : q >= oh ? oh - 1 : q; if (a <= 0) continue;
                for (int p = (int)(x0 < 0 ? -1 : x0); p < x1; p++) { double b = (p + 1 < x1 ? p + 1 : x1) - (p > x0 ? p : x0); int X = p < 0 ? 0 : p >= ow ? ow - 1 : p; if (b <= 0) continue; const unsigned char *c = o + (Y * ow + X) * 3; for (int k = 0; k < 3; k++) s[k] += c[k] * a * b; t += a * b; } }
            unsigned char *d = buf + ((size_t)y * (size_t)W + (size_t)x) * 3; for (int k = 0; k < 3; k++) d[k] = (unsigned char)(s[k] / t + .5); } }
}
static int px, py, pw, ph, ly, lx, lw, lg, ay;      /* dibujo, línea y avisos */
static void limpiar(int y, int h) { for (int j = y < 0 ? 0 : y; j < y + h && j < A; j++) for (int i = 0; i < W; i++) memcpy(buf + ((size_t)j * (size_t)W + (size_t)i) * 3, F, 3); }
static int poner_ojos(void) { int x = ex * pw / L, y = ey * ph / H, w = ew * pw / L, h = eh * ph / H; escalar(ojos, ew, eh, px + x, py + y, w, h); return mandar(px + x, py + y, w, h); }
static const unsigned char *letra(unsigned c) { const unsigned char *p = letras, *q = NULL; for (int i = 0; i < nl; i++) { unsigned k = p[0] | (unsigned)p[1] << 8; if (k == c) return p; if (k == '?') q = p; p += 4 + p[3] * al; } return q; }
static unsigned sacar(const unsigned char **s) { unsigned c = *(*s)++; if (c >= 0xe0 && (*s)[0] && (*s)[1]) { c = (c & 15) << 12 | ((*s)[0] & 63u) << 6 | ((*s)[1] & 63u); *s += 2; } else if (c >= 0xc0 && **s) c = (c & 31) << 6 | (*(*s)++ & 63u); return c; }
static int avisar(const char *t) {
    int an = 0; for (const unsigned char *s = (const unsigned char *)t; *s;) { const unsigned char *g = letra(sacar(&s)); if (g) an += g[2]; }
    limpiar(ay, al); int x = (W - an) / 2;
    for (const unsigned char *s = (const unsigned char *)t; *s;) { const unsigned char *g = letra(sacar(&s)); if (!g) continue;
        for (int j = 0; j < al; j++) for (int i = 0; i < g[3]; i++) { int X = x + i - 3, Y = ay + j; if (X < 0 || X >= W || Y >= A) continue; unsigned char *d = buf + ((size_t)Y * (size_t)W + (size_t)X) * 3; static const int C[3] = {168, 180, 206}; for (int k = 0; k < 3; k++) d[k] = (unsigned char)(d[k] + (C[k] - d[k]) * g[4 + j * g[3] + i] / 255); }
        x += g[2]; }
    return mandar(0, ay, W, al);
}
static int todo(const char *av) {
    ph = A * 66 / 100; pw = ph * L / H; if (pw > W * 9 / 10) { pw = W * 9 / 10; ph = pw * H / L; } px = (W - pw) / 2; py = (A - ph) * 38 / 100;
    lg = A / 360 < 2 ? 2 : A / 360; lw = pw * 30 / 100; lx = (W - lw) / 2; ly = py + ph + A / 40; ay = ly + A / 24; limpiar(0, A); escalar(dib, L, H, px, py, pw, ph); return mandar(0, 0, W, A) && avisar(av);
}
/* la luz va y viene sobre la línea. El momento sale del reloj: si el programa se reemplaza, sigue desde el mismo lugar */
static int linea(double t) {
    double f = t / 1.9; f -= (long)f; f = f * f * (3 - 2 * f); double c = -.35 + 1.7 * f;
    for (int i = 0; i < lw; i++) { double d = ((double)i / lw - c) / .22, b = d * d < 1 ? (1 - d * d) * (1 - d * d) : 0, e = i < lg * 3 ? (double)i / (lg * 3) : lw - 1 - i < lg * 3 ? (double)(lw - 1 - i) / (lg * 3) : 1;
        int C[3] = {(int)(F[0] + (26 + 157 * b) * e), (int)(F[1] + (30 + 125 * b) * e), (int)(F[2] + (48 + 192 * b) * e)}; for (int j = 0; j < lg && ly + j < A; j++) { unsigned char *q = buf + ((size_t)(ly + j) * (size_t)W + (size_t)(lx + i)) * 3; for (int k = 0; k < 3; k++) q[k] = (unsigned char)(C[k] > 255 ? 255 : C[k]); } }
    return mandar(lx, ly, lw, lg);
}
int main(int argc, char **argv) {
    if (argc > 1 && !strcmp(argv[1], "texto")) { modo(KD_TEXT); return 0; }
    if (argc < 2 || strcmp(argv[1], "mostrar") || !leer(argc > 2 ? argv[2] : "/usr/share/octopus/logo.dat")) return 2;
    signal(SIGUSR1, s_usr); signal(SIGTERM, s_term); signal(SIGINT, SIG_IGN); signal(SIGHUP, SIG_IGN); signal(SIGPIPE, SIG_IGN);
    char av[200] = "", id[16] = ""; int listo = 0, abiertos = 0; dev_t dv = 0; ino_t in = 0;
    for (unsigned k = 0; !salir && k < 9000; k++) {                                  /* 5 minutos como mucho */
        struct timespec t, p = {0, 33000000};
        if (!listo || k % 10 == 0) {
            struct stat s; struct fb_fix_screeninfo g; struct fb_var_screeninfo u;
            if (listo && (stat("/dev/fb0", &s) || s.st_ino != in || s.st_dev != dv || ioctl(fb, FBIOGET_FSCREENINFO, &g) || memcmp(g.id, id, 16) || ioctl(fb, FBIOGET_VSCREENINFO, &u) || u.xres != v.xres || u.yres != v.yres || u.yoffset != v.yoffset || g.line_length != fx.line_length)) listo = 0;
            if (!listo && abrir() && !fstat(fb, &s)) { in = s.st_ino; dv = s.st_dev; memcpy(id, fx.id, 16); modo(KD_GRAPHICS); listo = todo(av); abiertos = 0; }
            char n[200] = ""; int f = open(AVISO, O_RDONLY | O_CLOEXEC); if (f >= 0) { ssize_t z = read(f, n, sizeof n - 1); n[z > 0 ? z : 0] = 0; n[strcspn(n, "\n")] = 0; close(f); } if (strcmp(n, av)) { strcpy(av, n); if (listo) listo = avisar(av); }
        }
        if (listo && despertar && !abiertos) { abiertos = 1; listo = poner_ojos(); }
        clock_gettime(CLOCK_MONOTONIC, &t); if (listo) { if (!linea((double)t.tv_sec + (double)t.tv_nsec / 1e9)) listo = 0; }
        nanosleep(&p, NULL);
    }
    return 0;
}
