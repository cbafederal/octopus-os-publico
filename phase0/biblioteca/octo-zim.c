/* octo-zim: busca y lee en una biblioteca guardada (archivos ZIM de Kiwix), sin internet y sin instalar nada. El mismo programa va en la ISO, en Windows y en el celular (lo compila armar.sh).
 *   octo-zim info ARCHIVO                              cuántos artículos tiene, título, idioma y fecha
 *   octo-zim buscar CUANTOS LETRAS PREGUNTA ARCHIVO…    los mejores artículos con lo que responde a la pregunta, un JSON por renglón
 *   octo-zim leer LETRAS RUTA ARCHIVO                   un artículo entero, en texto
 *   octo-zim indice ARCHIVO                            arma ARCHIVO.indice, para buscar rápido en los muy grandes (los de los brazos)
 *   octo-zim indice-adentro ARCHIVO · rutas LETRAS PREGUNTA ARCHIVO PUNTAJE<TAB>RUTA…      para buscar en el texto con octo-dentro
 * ARCHIVO puede estar partido (.zimaa, .zimab…): se nombra el primero.
 * Sin argumentos los lee de la entrada, uno por renglón (en Windows los acentos no pasan bien por la línea de comandos).
 * No usa el índice de Kiwix: recorre los títulos (y el texto, en los archivos chicos). En una Wikipedia "top" tarda menos de un segundo y no gasta RAM.
 * Todo lo que lee se comprueba contra el tamaño del archivo: uno dañado da error, no se cae. Autor: Nicolás Bergese. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zstd.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
typedef const unsigned char *B;
static B M; static uint64_t L; static const char *ARCH;
static uint32_t nart, nclu; static uint64_t purl, pclu, pmime;
static int html_mime[64], nmime;
static void chau(const char *t) { fprintf(stderr, "octo-zim: %s\n", t); exit(1); }
static uint64_t le(uint64_t p, int n) { uint64_t v = 0; if (p > L || L - p < (uint64_t)n) chau("el archivo está dañado"); for (int i = n; i--;) v = v << 8 | M[p + i]; return v; }
static int abrir(const char *f) {
#ifdef _WIN32
    if (M) UnmapViewOfFile((void *)M);
    M = NULL;
    wchar_t w[2048]; if (!MultiByteToWideChar(CP_UTF8, 0, f, -1, w, 2048)) return 0;
    HANDLE h = CreateFileW(w, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); LARGE_INTEGER t; if (h == INVALID_HANDLE_VALUE) return 0;
    GetFileSizeEx(h, &t); L = (uint64_t)t.QuadPart; HANDLE m = CreateFileMappingW(h, NULL, PAGE_READONLY, 0, 0, NULL); CloseHandle(h); if (!m) return 0; M = MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0); CloseHandle(m); if (!M) return 0;
#else
    if (M) munmap((void *)M, L);
    M = NULL;
    size_t lf = strlen(f); struct stat s; int d;
    if (lf > 6 && !strcmp(f + lf - 6, ".zimaa")) {                        /* partido en tramos (FAT32 no guarda más de 4 GB): se ven como uno solo */
        char q[2048]; if (lf >= sizeof q) return 0;
        strcpy(q, f); L = 0; int np = 0; uint64_t t[200];
        for (; np < 200; np++) { q[lf - 2] = (char)('a' + np / 26); q[lf - 1] = (char)('a' + np % 26); if (stat(q, &s)) break; if (np && t[np - 1] % 4096) return 0; t[np] = (uint64_t)s.st_size; L += t[np]; }
        unsigned char *base = np ? mmap(NULL, L, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0) : MAP_FAILED; if (base == MAP_FAILED) return 0;
        uint64_t o = 0; for (int i = 0; i < np; i++) { q[lf - 2] = (char)('a' + i / 26); q[lf - 1] = (char)('a' + i % 26); d = open(q, O_RDONLY | O_CLOEXEC); void *p = d < 0 ? MAP_FAILED : mmap(base + o, t[i], PROT_READ, MAP_SHARED | MAP_FIXED, d, 0); if (d >= 0) close(d); if (p == MAP_FAILED) { munmap(base, L); return 0; } o += t[i]; }
        M = base;
    } else {
    d = open(f, O_RDONLY | O_CLOEXEC); if (d < 0) return 0; if (fstat(d, &s) || s.st_size < 80) { close(d); return 0; } L = (uint64_t)s.st_size; void *p = mmap(NULL, L, PROT_READ, MAP_SHARED, d, 0); close(d); if (p == MAP_FAILED) return 0; M = p; }
#endif
    ARCH = f; if (L < 80 || le(0, 4) != 72173914) return 0;
    nart = (uint32_t)le(24, 4); nclu = (uint32_t)le(28, 4); purl = le(32, 8); pclu = le(48, 8); pmime = le(56, 8);
    if (purl > L || (L - purl) / 8 < nart || pclu > L || (L - pclu) / 8 < nclu) return 0;
    nmime = 0; for (uint64_t p = pmime; p < L && M[p] && nmime < 64;) { B f2 = memchr(M + p, 0, L - p); if (!f2) return 0; html_mime[nmime++] = !strncmp((const char *)M + p, "text/html", 9); p = (uint64_t)(f2 - M) + 1; }
    return 1;
}
typedef struct { int mime; char ns; uint32_t clu, blob; const char *url, *tit; } Art;
static const char *cad(uint64_t p, uint64_t *fin) { if (p >= L) chau("el archivo está dañado"); B f = memchr(M + p, 0, L - p); if (!f) chau("el archivo está dañado"); *fin = (uint64_t)(f - M) + 1; return (const char *)M + p; }
static Art leer(uint32_t i) { Art a = {0}; uint64_t p = le(purl + 8ull * i, 8), q; a.mime = (int)le(p, 2); a.ns = (char)le(p + 3, 1); a.clu = (uint32_t)le(p + 8, 4); if (a.mime != 0xffff) a.blob = (uint32_t)le(p + 12, 4); a.url = cad(p + (a.mime == 0xffff ? 12 : 16), &q); a.tit = cad(q, &q); if (!*a.tit) a.tit = a.url; return a; }
static uint32_t destino(uint32_t i) { for (int k = 0; k < 8; k++) { Art a = leer(i); if (a.mime != 0xffff) return i; if (a.clu >= nart) break; i = a.clu; } return nart; }

/* ---------- contenido: un grupo descomprimido a la vez ---------- */
static unsigned char *G; static size_t Gn; static uint32_t Gc = 0xffffffff; static int Gx;
static int grupo(uint32_t c) {
    if (c == Gc) return 1;
    if (c >= nclu) return 0;
    uint64_t a = le(pclu + 8ull * c, 8), z = L; if (a >= L) return 0;
    if (c + 1 < nclu) { uint64_t s = le(pclu + 8ull * (c + 1), 8); if (s > a && s <= L) z = s; }
    int t = M[a]; Gx = t & 0x10 ? 8 : 4; t &= 15; B d = M + a + 1; size_t n = (size_t)(z - a - 1); free(G); G = NULL; Gn = 0; Gc = 0xffffffff;
    if (t == 0 || t == 1) { G = malloc(n ? n : 1); if (!G) return 0; memcpy(G, d, n); Gn = n; }
    else if (t == 5) {
        ZSTD_DCtx *x = ZSTD_createDCtx(); size_t cap = n * 4 + 65536; G = malloc(cap); ZSTD_inBuffer in = {d, n, 0}; size_t r = 1;
        while (x && G && r) { if (Gn == cap) { if (cap > 512u << 20) break; cap *= 2; unsigned char *g2 = realloc(G, cap); if (!g2) break; G = g2; } ZSTD_outBuffer o = {G, cap, Gn}; size_t antes = in.pos; r = ZSTD_decompressStream(x, &o, &in); if (ZSTD_isError(r) || (o.pos == Gn && in.pos == antes)) { if (ZSTD_isError(r)) Gn = 0; else Gn = o.pos; break; } Gn = o.pos; }
        ZSTD_freeDCtx(x); if (!Gn) return 0; }
    else return 0;                                                        /* xz: los archivos de antes de 2021 */
    Gc = c; return 1;
}
static B blob(uint32_t c, uint32_t b, size_t *n) {
    if (!grupo(c)) return NULL;
    uint64_t o[2]; for (int k = 0; k < 2; k++) { uint64_t p = ((uint64_t)b + k) * Gx, v = 0; if (p + Gx > Gn) return NULL; for (int i = Gx; i--;) v = v << 8 | G[p + i]; o[k] = v; }
    if (o[0] > o[1] || o[1] > Gn) return NULL;
    *n = (size_t)(o[1] - o[0]); return G + o[0];
}

/* ---------- texto ---------- */
typedef struct { char *t; size_t n, c; } Txt;
static void pon(Txt *x, const char *s, size_t n) { if (x->n + n + 1 > x->c) { x->c = (x->n + n + 1) * 2; x->t = realloc(x->t, x->c); if (!x->t) chau("no hay memoria"); } memcpy(x->t + x->n, s, n); x->n += n; x->t[x->n] = 0; }
static void utf(Txt *x, unsigned v) { char b[4]; int n = 0; if (v < 0x80) b[n++] = (char)v; else if (v < 0x800) { b[n++] = (char)(0xC0 | v >> 6); b[n++] = (char)(0x80 | (v & 63)); } else if (v < 0x10000) { b[n++] = (char)(0xE0 | v >> 12); b[n++] = (char)(0x80 | (v >> 6 & 63)); b[n++] = (char)(0x80 | (v & 63)); } else if (v < 0x110000) { b[n++] = (char)(0xF0 | v >> 18); b[n++] = (char)(0x80 | (v >> 12 & 63)); b[n++] = (char)(0x80 | (v >> 6 & 63)); b[n++] = (char)(0x80 | (v & 63)); } pon(x, b, (size_t)n); }
static int es(B h, size_t n, const char *t) { size_t l = strlen(t); if (n < l) return 0; for (size_t i = 0; i < l; i++) if ((h[i] | 32) != (unsigned char)t[i]) return 0; return n == l || !((h[l] | 32) >= 'a' && (h[l] | 32) <= 'z') ; }
static Txt limpiar(B h, size_t n) {                                       /* HTML → párrafos separados por un renglón. Afuera: tablas, guiones, estilos, notas al pie */
    Txt x = {0}; pon(&x, "", 0); static const char *FUERA[] = {"script", "style", "table", "head", "sup", "nav", "figure", NULL}; int pre = 0;
    for (size_t i = 0; i < n;) {
        if (h[i] == '<') {
            if (n - i > 3 && !memcmp(h + i, "<!--", 4)) { size_t j = i + 4; while (j + 2 < n && memcmp(h + j, "-->", 3)) j++; i = j + 3; continue; }
            size_t j = i + 1; int cierra = j < n && h[j] == '/'; if (cierra) j++; B q = h + j; size_t r = n - j; int salto = 0;
            for (int k = 0; !cierra && FUERA[k]; k++) if (es(q, r, FUERA[k])) { int hondo = 0; size_t l = strlen(FUERA[k]); for (; i < n; i++) if (h[i] == '<') { if (es(h + i + 1, n - i - 1, FUERA[k])) hondo++; else if (i + 1 < n && h[i + 1] == '/' && es(h + i + 2, n - i - 2, FUERA[k]) && !--hondo) { i += 2 + l; break; } } salto = 1; break; }
            if (!salto) { if (es(q, r, "pre")) pre = !cierra; if (es(q, r, "p") || es(q, r, "br") || es(q, r, "li") || es(q, r, "div") || es(q, r, "h") || es(q, r, "pre") || es(q, r, "dt") || es(q, r, "dd") || (r > 1 && (q[0] | 32) == 'h' && q[1] >= '1' && q[1] <= '6')) pon(&x, "\n", 1); }
            while (i < n && h[i] != '>') i++;
            i++; continue; }
        if (h[i] == '&') { size_t j = i + 1; while (j < n && j < i + 12 && h[j] != ';') j++; if (j < n && h[j] == ';') { const char *e = (const char *)h + i + 1; size_t l = j - i - 1; unsigned v = 0;
                static const struct { const char *n; unsigned v; } E[] = {{"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", 39}, {"nbsp", ' '}, {"aacute", 225}, {"eacute", 233}, {"iacute", 237}, {"oacute", 243}, {"uacute", 250}, {"ntilde", 241}, {"ndash", 8211}, {"mdash", 8212}, {"laquo", 171}, {"raquo", 187}, {"hellip", 8230}, {NULL, 0}};
                if (l > 1 && e[0] == '#') v = (unsigned)strtoul(e[1] == 'x' || e[1] == 'X' ? e + 2 : e + 1, NULL, e[1] == 'x' || e[1] == 'X' ? 16 : 10); else for (int k = 0; E[k].n; k++) if (strlen(E[k].n) == l && !memcmp(E[k].n, e, l)) v = E[k].v;
                if (v == 160) v = ' ';
                if (v) { utf(&x, v); i = j + 1; continue; } } }
        char c = (char)h[i++]; if (c == '\r' || c == '\t') c = ' '; if (c == '\n' && !pre) c = ' '; if ((unsigned char)c < 32 && c != '\n') continue; if (c == ' ' && pre) c = 1; pon(&x, &c, 1);
    }
    size_t o = 0; for (size_t i = 0; i < x.n; i++) {                      /* un solo espacio y nunca más de un renglón vacío; los de adentro de un código (marcados con 1) quedan */
        char c = x.t[i]; if (c == ' ' && (!o || x.t[o - 1] == ' ' || x.t[o - 1] == '\n')) continue;
        if (c == '\n') { while (o && x.t[o - 1] == ' ') o--; if (!o || (o > 1 && x.t[o - 1] == '\n' && x.t[o - 2] == '\n')) continue; }
        x.t[o++] = c == 1 ? ' ' : c; }
    while (o && (x.t[o - 1] == ' ' || x.t[o - 1] == '\n')) o--;
    x.n = o; x.t[o] = 0; return x;
}

/* ---------- palabras: sin acentos ni mayúsculas ---------- */
#define MAXP 12
static char Q[MAXP][40]; static size_t Ql[MAXP]; static int nq;
static int letra(const unsigned char *s, size_t n, size_t *av) {          /* la próxima letra ya llana, 0 si es un separador, -1 si es un acento suelto */
    unsigned c = s[0]; *av = 1; if (c < 128) return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ? (int)c : c >= 'A' && c <= 'Z' ? (int)c + 32 : 0;
    if (c == 0xC3 && n > 1) { *av = 2; static const char T[] = "aaaaaaaceeeeiiiidnooooo\0ouuuuytsaaaaaaaceeeeiiiidnooooo\0ouuuuyty"; return s[1] >= 0x80 && s[1] < 0xC0 ? T[s[1] - 0x80] : 0; }
    if (c == 0xCC && n > 1) { *av = 2; return -1; }
    *av = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1; if (*av > n) *av = n;
    return c >= 0xE2 ? 0 : 'x';
}
static size_t palabra(const char **s, const char *f, char *o, size_t max) { size_t n = 0, av; while (*s < f) { int c = letra((const unsigned char *)*s, (size_t)(f - *s), &av); if (c == 0 && n) break; *s += av; if (c > 0 && n < max - 1) o[n++] = (char)c; } o[n] = 0; return n; }
static int igual(const char *a, size_t la, int i) {                       /* 2: la misma; 1: la misma en plural o femenino (volcan/volcanes, argentino/argentina) */
    size_t lq = Ql[i], k = 0; if (la == lq && !memcmp(a, Q[i], la)) return 2; if (la < 5 || lq < 5) return 0; while (k < la && k < lq && a[k] == Q[i][k]) k++; size_t m = la < lq ? la : lq; return k >= m - (la == lq) && (la > lq ? la - lq : lq - la) <= 2 && k >= 4;
}
static void preparar(const char *p) {
    static const char *VACIAS = " a al algo ante asi con contame como cual cuales cuando cuanto cuanta cuantos cuantas cuentame de decime del desde donde dime el ella en entre era es esa ese eso esta este esto existe explica explicame fue fueron ha hay hace hacer hago la las le lo los me mi mas muy no nos o para pero por porque puedo que quien quienes quiero saber se ser si sido significa sin sirve sobre son su sus tiene tienen todo tu un una uno unos usa uso usar vos y ya informacion hablame busca buscar the of how to is what in ";
    const char *f = p + strlen(p); char w[40], v[44]; nq = 0; int vuelta = 0;
    for (; vuelta < 2 && !nq; vuelta++) for (const char *s = p; s < f && nq < MAXP;) { size_t l = palabra(&s, f, w, sizeof w); if (!l) break; snprintf(v, sizeof v, " %s ", w); if (!vuelta && (l < 2 || strstr(VACIAS, v))) continue; int ya = 0; for (int i = 0; i < nq; i++) ya |= !strcmp(Q[i], w); if (!ya) { strcpy(Q[nq], w); Ql[nq++] = l; } }
}

/* ---------- buscar ---------- */
typedef struct { uint32_t art; float p; uint16_t mas; uint8_t npal, nen; } Can;
typedef struct { uint32_t art; float p; char arch; } Res;
static int por_puntaje(const void *a, const void *b) { float x = ((const Can *)a)->p, y = ((const Can *)b)->p; return x < y ? 1 : x > y ? -1 : ((const Can *)a)->npal - ((const Can *)b)->npal; }
static double IDF[MAXP], SUMA;
static void pesos(const uint32_t *df, double n) { SUMA = 0; for (int i = 0; i < nq; i++) { IDF[i] = log(1 + n / (1.0 + df[i])); if (!df[i]) IDF[i] *= .6; SUMA += IDF[i]; } if (SUMA <= 0) SUMA = 1; }
static size_t titulos(Can **sal) {                                       /* todos los títulos, también los que llevan a otro artículo («Einstein» → «Albert Einstein») */
    size_t n = 0, cap = 4096; Can *C = malloc(cap * sizeof *C); uint32_t df[MAXP] = {0}; if (!C) chau("no hay memoria");
    for (uint32_t i = 0; i < nart; i++) {
        Art a = leer(i); if ((a.ns != 'C' && a.ns != 'A') || (a.mime != 0xffff && !(a.mime < nmime && html_mime[a.mime]))) continue;
        const char *s = a.tit, *f = s + strlen(s); char w[40]; size_t l; Can c = {i, 0, 0, 0, 0};
        while (s < f && (l = palabra(&s, f, w, sizeof w))) { char v[44]; snprintf(v, sizeof v, " %s ", w); if (c.npal < 200 && !strstr(" de la el los las del y en a the of ", v)) c.npal++; for (int k = 0; k < nq; k++) if (!(c.mas >> k & 1) && igual(w, l, k)) { c.mas |= (uint16_t)(1u << k); c.nen++; break; } }
        if (!c.mas) continue;
        for (int k = 0; k < nq; k++) df[k] += c.mas >> k & 1;
        if (n == cap) { cap *= 2; C = realloc(C, cap * sizeof *C); if (!C) chau("no hay memoria"); }
        C[n++] = c;
    }
    pesos(df, nart); for (size_t i = 0; i < n; i++) { double q = 0; for (int k = 0; k < nq; k++) if (C[i].mas >> k & 1) q += IDF[k]; int np = C[i].npal ? C[i].npal : 1; C[i].p = (float)(.62 * q / SUMA + .38 * (C[i].nen > np ? 1 : (double)C[i].nen / np)); }
    qsort(C, n, sizeof *C, por_puntaje); *sal = C; return n;
}
/* ---------- índice de títulos (ARCHIVO.indice): en una Wikipedia entera, en un pendrive, recorrer todos los títulos tarda demasiado ----------
 * "OCTOIND1", tamaño del ZIM, artículos y anotaciones; después dónde empieza cada casillero (uno por grupo de palabras) y las anotaciones: artículo (4), palabras del título (1), control (1) */
#define CAS (1u << 20)
#define CAB 32
static uint32_t huella(const char *s, size_t n) { uint32_t h = 2166136261u; for (size_t i = 0; i < n; i++) h = (h ^ (unsigned char)s[i]) * 16777619u; h ^= h >> 15; h *= 0x2c1b3c6du; return h ^ h >> 13; }
static int vacia_t(const char *w) { char v[44]; snprintf(v, sizeof v, " %s ", w); return strstr(" de la el los las del y en a the of ", v) != NULL; }
static int indexar(const char *f) {
    if (!abrir(f)) chau("no es una biblioteca que pueda leer");
    uint32_t *ini = calloc(CAS + 1, 4), *van = malloc(CAS * 4ul); unsigned char *R = NULL; if (!ini || !van) chau("no hay memoria");
    for (int vuelta = 0; vuelta < 2; vuelta++) {
        for (uint32_t i = 0; i < nart; i++) {
            Art a = leer(i); if ((a.ns != 'C' && a.ns != 'A') || (a.mime != 0xffff && !(a.mime < nmime && html_mime[a.mime]))) continue;
            const char *s = a.tit, *fi = s + strlen(s); char w[40]; size_t l; uint32_t H[24]; int nh = 0, np = 0;
            while (s < fi && (l = palabra(&s, fi, w, sizeof w))) { if (vacia_t(w)) continue; if (np < 200) np++; uint32_t h = huella(w, l); int ya = 0; for (int k = 0; k < nh; k++) ya |= H[k] == h; if (!ya && nh < 24) H[nh++] = h; }
            for (int k = 0; k < nh; k++) { uint32_t c = H[k] & (CAS - 1); if (!vuelta) { ini[c + 1]++; continue; } unsigned char *r = R + 6ul * van[c]++; memcpy(r, &i, 4); r[4] = (unsigned char)np; r[5] = (unsigned char)(H[k] >> 24); }
        }
        if (!vuelta) { for (uint32_t c = 0; c < CAS; c++) ini[c + 1] += ini[c]; memcpy(van, ini, CAS * 4ul); R = malloc(6ul * ini[CAS] + 1); if (!R) chau("no hay memoria"); }
    }
    char p[2100], q[2110]; snprintf(p, sizeof p, "%s.indice", f); snprintf(q, sizeof q, "%s.n", p); FILE *o = fopen(q, "wb"); if (!o) chau("no pude escribir el índice"); unsigned char cab[CAB] = "OCTOIND1"; memcpy(cab + 8, &L, 8); memcpy(cab + 16, &nart, 4); memcpy(cab + 20, &ini[CAS], 4);
    int mal = fwrite(cab, 1, CAB, o) != CAB || fwrite(ini, 4, CAS + 1, o) != CAS + 1 || fwrite(R, 6, ini[CAS], o) != ini[CAS]; mal |= fclose(o) != 0; if (mal || rename(q, p)) { remove(q); chau("no pude guardar el índice"); }
    printf("titulos=%u anotaciones=%u\n", nart, ini[CAS]); return 0;
}
static int por_art(const void *a, const void *b) { uint32_t x = ((const Can *)a)->art, y = ((const Can *)b)->art; return x < y ? -1 : x > y; }
static int con_indice(const char *f, Can **sal, size_t *cuantos) {       /* 1 si había índice y sirve */
    char p[2100]; snprintf(p, sizeof p, "%s.indice", f); FILE *i = fopen(p, "rb"); if (!i) return 0;
    unsigned char cab[CAB]; uint64_t l; uint32_t na, tot; if (fread(cab, 1, CAB, i) != CAB || memcmp(cab, "OCTOIND1", 8)) { fclose(i); return 0; } memcpy(&l, cab + 8, 8); memcpy(&na, cab + 16, 4); memcpy(&tot, cab + 20, 4); if (l != L || na != nart) { fclose(i); return 0; }
    size_t n = 0, cap = 4096; Can *C = malloc(cap * sizeof *C); uint32_t df[MAXP] = {0}; if (!C) chau("no hay memoria");
    static const char *MAS[] = {"", "s", "es", "a", "o", "as", "os", "e", NULL};
    for (int k = 0; k < nq; k++) { uint32_t H[40]; int nh = 0; for (int q = 0; q < 3; q++) for (int m = 0; MAS[m]; m++) {     /* la palabra y sus parecidas (plural, femenino), las mismas que acepta igual() */
            char w[44]; if ((size_t)q >= Ql[k]) continue; snprintf(w, sizeof w, "%.*s%s", (int)(Ql[k] - (size_t)q), Q[k], MAS[m]); size_t lw = strlen(w); if (!igual(w, lw, k)) continue; uint32_t h = huella(w, lw); int ya = 0; for (int j = 0; j < nh; j++) ya |= H[j] == h; if (!ya && nh < 40) H[nh++] = h; }
        for (int j = 0; j < nh; j++) { uint32_t c = H[j] & (CAS - 1), r[2]; if (fseeko(i, (off_t)CAB + 4ll * c, SEEK_SET) || fread(r, 4, 2, i) != 2 || r[1] < r[0] || r[1] > tot) continue;
            uint32_t m = r[1] - r[0]; unsigned char *b = malloc(6ul * m + 1); if (!b) chau("no hay memoria"); if (fseeko(i, (off_t)CAB + 4ll * (CAS + 1) + 6ll * r[0], SEEK_SET) || fread(b, 6, m, i) != m) { free(b); continue; }
            for (uint32_t x = 0; x < m; x++) if (b[6 * x + 5] == H[j] >> 24) { if (n == cap) { cap *= 2; C = realloc(C, cap * sizeof *C); if (!C) chau("no hay memoria"); } Can y = {0, 0, (uint16_t)(1u << k), b[6 * x + 4], 1}; memcpy(&y.art, b + 6 * x, 4); if (y.art < nart) C[n++] = y; }
            free(b); } }
    fclose(i); qsort(C, n, sizeof *C, por_art); size_t o = 0; for (size_t x = 0; x < n; x++) { if (o && C[o - 1].art == C[x].art) C[o - 1].mas |= C[x].mas; else C[o++] = C[x]; }
    n = o; for (size_t x = 0; x < n; x++) { C[x].nen = 0; for (int k = 0; k < nq; k++) if (C[x].mas >> k & 1) { df[k]++; C[x].nen++; } }
    pesos(df, nart); for (size_t x = 0; x < n; x++) { double q = 0; for (int k = 0; k < nq; k++) if (C[x].mas >> k & 1) q += IDF[k]; int np = C[x].npal ? C[x].npal : 1; C[x].p = (float)(.62 * q / SUMA + .38 * (C[x].nen > np ? 1 : (double)C[x].nen / np)); }
    qsort(C, n, sizeof *C, por_puntaje); *sal = C; *cuantos = n; return 1;
}
static void contar(const char *s, size_t n, uint8_t *tf) { const char *f = s + n; char w[40]; size_t l; while (s < f && (l = palabra(&s, f, w, sizeof w))) for (int k = 0; k < nq; k++) if (igual(w, l, k)) { if (tf[k] < 250) tf[k]++; break; } }
static size_t cuerpos(Can **sal) {                                       /* archivos chicos (documentación): además del título se mira el texto entero */
    uint8_t (*T)[MAXP] = calloc(nart, MAXP); uint16_t *len = calloc(nart, 2); Can *C = malloc((nart + 1) * sizeof *C); uint32_t df[MAXP] = {0}; size_t n = 0; double tot = 0; uint32_t cuantos = 0; if (!T || !len || !C) chau("no hay memoria");
    for (uint32_t c = 0; c < nclu; c++) for (uint32_t i = 0; i < nart; i++) { Art a = leer(i); if (a.mime == 0xffff || a.clu != c || (a.ns != 'C' && a.ns != 'A') || a.mime >= nmime || !html_mime[a.mime]) continue; size_t m; B b = blob(c, a.blob, &m); if (!b) continue; Txt x = limpiar(b, m); contar(x.t, x.n, T[i]); len[i] = (uint16_t)(x.n / 6 > 65535 ? 65535 : x.n / 6 + 1); free(x.t); tot += len[i]; cuantos++; for (int k = 0; k < nq; k++) df[k] += T[i][k] > 0; }
    double med = cuantos ? tot / cuantos : 1; pesos(df, cuantos);
    for (uint32_t i = 0; i < nart; i++) { if (!len[i]) continue; double q = 0; for (int k = 0; k < nq; k++) if (T[i][k]) q += IDF[k] * T[i][k] * 2.2 / (T[i][k] + 1.2 * (.4 + .6 * len[i] / med)); if (q > 0) { Can x = {i, (float)(q / (SUMA * 2.2)), 0, 0, 0}; C[n++] = x; } }
    qsort(C, n, sizeof *C, por_puntaje); free(T); free(len); *sal = C; return n;
}
static uint32_t hallar(char ns, const char *url);
static void json(const char *s, size_t n) { putchar('"'); for (size_t i = 0; i < n; i++) { unsigned char c = (unsigned char)s[i]; if (c == '"' || c == '\\') { putchar('\\'); putchar(c); } else if (c == '\n') fputs("\\n", stdout); else if (c < 32) putchar(' '); else putchar(c); } putchar('"'); }
static size_t cortar(const char *t, size_t n, size_t max) { if (n <= max) return n; size_t k = max; while (k && (t[k] & 0xC0) == 0x80) k--; for (size_t j = k; j > k * 2 / 3; j--) if ((t[j - 1] == '.' || t[j - 1] == '\n') && (j == n || t[j] == ' ' || t[j] == '\n')) return j; return k; }
/* de un artículo largo: el primer párrafo y los que más tienen que ver con la pregunta, en su orden */
static Txt elegir(const char *t, size_t n, size_t max) {
    Txt x = {0}; pon(&x, "", 0); if (n <= max) { pon(&x, t, n); return x; }
    enum { MP = 4000 }; static struct { size_t a, n; float p; char si; } P[MP]; int np = 0; for (size_t i = 0; i < n && np < MP;) { size_t j = i; while (j < n && t[j] != '\n') j++; if (j - i > 30) { uint8_t tf[MAXP] = {0}; contar(t + i, j - i, tf); double q = 0; for (int k = 0; k < nq; k++) q += tf[k] ? IDF[k] * (1 + .15 * (tf[k] - 1)) : 0; P[np].a = i; P[np].n = j - i; P[np].p = (float)(q / sqrt(1 + (double)(j - i) / 700)); P[np].si = 0; np++; } i = j + 1; }
    size_t van = 0; if (np) { P[0].si = 1; van = P[0].n; } while (van < max) { int m = -1; for (int i = 0; i < np; i++) if (!P[i].si && P[i].p > 0 && (m < 0 || P[i].p > P[m].p)) m = i; if (m < 0) break; if (van + P[m].n > max && van > max / 3) { P[m].p = 0; continue; } P[m].si = 1; van += P[m].n; }
    for (int i = 0; i < np; i++) if (P[i].si && x.n < max) { if (x.n) pon(&x, "\n", 1); pon(&x, t + P[i].a, cortar(t + P[i].a, P[i].n, max - x.n)); }
    return x;
}
static int buscar(int cuantos, size_t max, const char *preg, char **f, int nf) {
    preparar(preg); if (!nq) return 0;
    for (int k = 0; k < nf; k++) {
        if (!abrir(f[k])) { fprintf(stderr, "octo-zim: no pude abrir %s\n", f[k]); continue; } Gc = 0xffffffff;
        Can *C, *D = NULL; size_t nt, nd = 0; if (!con_indice(f[k], &C, &nt)) nt = titulos(&C); int chico = L < 48u << 20; if (chico) nd = cuerpos(&D);
        struct { uint32_t a; float p; } S[24]; int ns = 0;
        for (int v = 0; v < 2; v++) { Can *X = v ? D : C; size_t nx = v ? nd : nt; int puestos = 0; for (size_t i = 0; i < nx && puestos < 12; i++) { uint32_t a = destino(X[i].art); if (a >= nart) continue; float p = X[i].p; int ya = 0; for (int j = 0; j < ns; j++) if (S[j].a == a) { S[j].p = chico ? S[j].p + p * .5f : S[j].p; ya = 1; } if (ya) continue; if (ns < 24) { S[ns].a = a; S[ns++].p = chico ? p * .7f : p; } puestos++; } }
        for (int i = 0; i < ns; i++) for (int j = i + 1; j < ns; j++) if (S[j].p > S[i].p) { uint32_t a = S[i].a; float p = S[i].p; S[i].a = S[j].a; S[i].p = S[j].p; S[j].a = a; S[j].p = p; }
        int sal = 0; for (int i = 0; i < ns && sal < cuantos; i++) { Art a = leer(S[i].a); size_t m; if (a.mime >= nmime || !html_mime[a.mime]) continue; B b = blob(a.clu, a.blob, &m); if (!b) continue; Txt x = limpiar(b, m), y = elegir(x.t, x.n, max); if (y.n > 40) { printf("{\"archivo\":"); json(f[k], strlen(f[k])); printf(",\"titulo\":"); json(a.tit, strlen(a.tit)); printf(",\"ruta\":"); json(a.url, strlen(a.url)); printf(",\"puntaje\":%.3f,\"texto\":", S[i].p); json(y.t, y.n); puts("}"); sal++; } free(x.t); free(y.t); }
        free(C); free(D);
    }
    return 0;
}
/* los artículos que encontró octo-dentro, con el mismo formato que "buscar": PREGUNTA ARCHIVO y renglones "puntaje<TAB>ruta" */
static int rutas(size_t max, const char *preg, const char *f, char **r, int n) {
    preparar(preg); for (int k = 0; k < nq; k++) IDF[k] = 1;
    if (!abrir(f)) chau("no es una biblioteca que pueda leer");
    for (int k = 0; k < n; k++) { char *t = strchr(r[k], '\t'); if (!t) continue; const char *u = t + 1; if ((u[0] == 'C' || u[0] == 'A') && u[1] == '/') u += 2; uint32_t i = hallar('C', u); if (i >= nart) i = hallar('A', u); if (i < nart) i = destino(i); if (i >= nart) continue;
        Art a = leer(i); size_t m; if (a.mime >= nmime || !html_mime[a.mime]) continue; B b = blob(a.clu, a.blob, &m); if (!b) continue; Txt x = limpiar(b, m), y = elegir(x.t, x.n, max); if (y.n > 40) { printf("{\"archivo\":"); json(f, strlen(f)); printf(",\"titulo\":"); json(a.tit, strlen(a.tit)); printf(",\"ruta\":"); json(a.url, strlen(a.url)); printf(",\"puntaje\":%.3f,\"texto\":", atoi(r[k]) / 100.0); json(y.t, y.n); puts("}"); } free(x.t); free(y.t); }
    return 0;
}
/* dónde está el índice de palabras de Kiwix: "archivo<TAB>byte". Solo si está sin comprimir y entero en un tramo */
#ifdef _WIN32
static int adentro(const char *f) { (void)f; return 1; }
#else
static int adentro(const char *f) {
    if (!abrir(f)) return 1;
    uint32_t i = hallar('X', "fulltext/xapian"); if (i >= nart) i = hallar('Z', "/fulltextIndex/xapian"); if (i >= nart) return 1; Art a = leer(i); if (a.mime == 0xffff || a.clu >= nclu) return 1;
    uint64_t p = le(pclu + 8ull * a.clu, 8); int t = M[p]; if ((t & 15) > 1) return 1; int w = t & 0x10 ? 8 : 4; uint64_t o = p + 1 + le(p + 1 + (uint64_t)a.blob * w, w), z = p + 1 + le(p + 1 + ((uint64_t)a.blob + 1) * w, w);
    size_t lf = strlen(f); char q[2048]; snprintf(q, sizeof q, "%s", f);
    if (lf > 6 && !strcmp(f + lf - 6, ".zimaa")) { struct stat s; uint64_t v = 0; for (int k = 0; k < 200; k++) { q[lf - 2] = (char)('a' + k / 26); q[lf - 1] = (char)('a' + k % 26); if (stat(q, &s)) return 1; if (o < v + (uint64_t)s.st_size) { if (z > v + (uint64_t)s.st_size) return 1; o -= v; break; } v += (uint64_t)s.st_size; } }
    printf("%s\t%llu\n", q, (unsigned long long)o); return 0;
}
#endif
static uint32_t hallar(char ns, const char *url) { uint32_t a = 0, b = nart; while (a < b) { uint32_t m = a + (b - a) / 2; Art x = leer(m); int c = x.ns != ns ? (unsigned char)x.ns - (unsigned char)ns : strcmp(x.url, url); if (!c) return m; if (c < 0) a = m + 1; else b = m; } return nart; }
static void meta(const char *k) { uint32_t i = hallar('M', k); if (i >= nart) return; Art a = leer(i); size_t n; B b = blob(a.clu, a.blob, &n); if (b && n < 500) { printf("%s=", k); fwrite(b, 1, n, stdout); putchar('\n'); } }
int main(int c, char **v) {
    char *A[70]; static char E[65536]; int n = 0;
#ifdef _WIN32
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    if (c > 1) for (int i = 1; i < c && n < 70; i++) A[n++] = v[i];
    else { size_t l = fread(E, 1, sizeof E - 1, stdin); E[l] = 0; for (char *p = E; *p && n < 70;) { char *f = p + strcspn(p, "\r\n"); if (f > p) A[n++] = p; while (*f == '\r' || *f == '\n') *f++ = 0; p = f; } }
    if (n == 2 && !strcmp(A[0], "info")) { if (!abrir(A[1])) chau("no es una biblioteca que pueda leer"); uint32_t h = 0; for (uint32_t i = 0; i < nart; i++) { Art a = leer(i); h += a.mime < nmime && html_mime[a.mime] && (a.ns == 'C' || a.ns == 'A'); } printf("articulos=%u\n", h); meta("Title"); meta("Language"); meta("Date"); meta("Name"); return 0; }
    if (n == 2 && !strcmp(A[0], "indice")) return indexar(A[1]);
    if (n == 2 && !strcmp(A[0], "indice-adentro")) return adentro(A[1]);
    if (n >= 5 && !strcmp(A[0], "rutas")) return rutas((size_t)(atol(A[1]) > 100 ? atol(A[1]) : 900), A[2], A[3], A + 4, n - 4);
    if (n >= 5 && !strcmp(A[0], "buscar")) return buscar(atoi(A[1]) > 0 && atoi(A[1]) < 13 ? atoi(A[1]) : 3, (size_t)(atol(A[2]) > 100 ? atol(A[2]) : 900), A[3], A + 4, n - 4);
    if (n == 4 && !strcmp(A[0], "leer")) { if (!abrir(A[3])) chau("no es una biblioteca que pueda leer"); uint32_t i = hallar('C', A[2]); if (i >= nart) i = hallar('A', A[2]); if (i < nart) i = destino(i); if (i >= nart) chau("no está ese artículo"); Art a = leer(i); size_t m; B b = a.mime < nmime && html_mime[a.mime] ? blob(a.clu, a.blob, &m) : NULL; if (!b) chau("no lo pude leer"); Txt x = limpiar(b, m); size_t k = cortar(x.t, x.n, (size_t)atol(A[1])); fwrite(x.t, 1, k, stdout); putchar('\n'); return 0; }
    fprintf(stderr, "octo-zim info ARCHIVO | buscar CUANTOS LETRAS PREGUNTA ARCHIVO… | leer LETRAS RUTA ARCHIVO\n"); return 2;
}
