/* octo-come: pantalla de avance del instalador. OCTO se come los paquetes del sistema a medida que se copian de verdad.
 * Lee por la entrada, un renglón por vez:  AV PASO PORCENTAJE MB MB_TOTAL   (sale de los contadores del disco, ver octo-instalar)
 *                                          FIN bien|mal
 * Cada 1% copiado es un paquete: si el disco se frena, OCTO espera con el paquete delante. La panza muestra el total de la instalación.
 * Sale con 0 al terminar; con 1 si no pudo abrir la ventana (octo-instalar-gui sigue con la barra común).
 * Uso: octo-come DIBUJOS.dat < avance      Compilar: gcc -O2 octo-come.c -lSDL2 -lm      Autor: Nicolás Bergese. Mascota: aporte 26. */
#include <SDL.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
typedef struct { char n[24]; SDL_Texture *t; int w, h; } dib_t;
static dib_t D[128]; static int nd; static SDL_Renderer *R;
static dib_t *dib(const char *n) { for (int i = 0; i < nd; i++) if (!strcmp(D[i].n, n)) return D + i; return NULL; }
static dib_t *dibn(const char *b, int i, const char *f) { char n[40]; snprintf(n, sizeof n, "%s%d%s", b, i, f); return dib(n); }
static int pegar(dib_t *d, float x, float y) { if (!d) return 0; SDL_FRect r = {x, y, (float)d->w, (float)d->h}; SDL_RenderCopyF(R, d->t, NULL, &r); return d->w; }
static float numero(const char *pre, int v, float x, float y) { char t[16]; snprintf(t, sizeof t, "%d", v); for (char *c = t; *c; c++) { char n[8]; snprintf(n, sizeof n, "%s%c", pre, *c); x += (float)pegar(dib(n), x, y); } return x; }
static int cargar(const char *f) {
    size_t n = 0; char *b = SDL_LoadFile(f, &n); Uint32 k; if (!b || n < 12 || memcmp(b, "OCTOCOME", 8)) return -1;
    memcpy(&k, b + 8, 4); if (k > 128 || n < 12 + (size_t)k * 36) return -1;
    SDL_BlendMode pm = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD, SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD);
    for (Uint32 i = 0; i < k; i++) {
        char *c = b + 12 + i * 36; Uint32 w, h, p; memcpy(D[i].n, c, 23); memcpy(&w, c + 24, 4); memcpy(&h, c + 28, 4); memcpy(&p, c + 32, 4); if ((size_t)p + (size_t)w * h * 4 > n) return -1;
        D[i].w = (int)w; D[i].h = (int)h; D[i].t = SDL_CreateTexture(R, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, (int)w, (int)h); if (!D[i].t) return -1;
        SDL_UpdateTexture(D[i].t, NULL, b + p, (int)w * 4);
        if (SDL_SetTextureBlendMode(D[i].t, pm)) {      /* el dibujador por software no tiene mezcla premultiplicada: se deshace */
            Uint8 *q = (Uint8 *)b + p; for (size_t j = 0; j < (size_t)w * h; j++, q += 4) if (q[3]) for (int z = 0; z < 3; z++) { int v = q[z] * 255 / q[3]; q[z] = (Uint8)(v > 255 ? 255 : v); }
            SDL_UpdateTexture(D[i].t, NULL, b + p, (int)w * 4); SDL_SetTextureBlendMode(D[i].t, SDL_BLENDMODE_BLEND);
        }
    }
    nd = (int)k; SDL_free(b); return 0;
}
/* OCTO se adapta (función 27): se achata para entrar en una máquina chica y se agranda en una potente; y el brazo que agarra se tiñe un poco con lo que va comiendo */
static float SX = 1, SY = 1; static const float KK = 1.25f;
static float ex(float x) { return 915 + (x - 915) * SX; }
static float ey(float y) { float piso = 130 + 336 * KK; return piso - (piso - y) * SY; }
static const Uint8 COLOR[12][3] = {{232,180,90},{69,216,232},{240,138,75},{138,164,184},{91,155,213},{168,147,255},{66,214,160},{240,109,120},{232,180,90},{69,216,232},{246,196,86},{138,164,184}};      /* los de CAJAS en armar-dibujos.py */
int main(int argc, char **argv) {
    int probar = argc == 3 && !strcmp(argv[1], "--probar"); if (probar) argv++;      /* solo dice si puede: se llama antes de empezar a copiar */
    if (argc < 2 || SDL_Init(SDL_INIT_VIDEO)) return 1;
    SDL_Window *v = SDL_CreateWindow("Instalando OCTOPUS", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 720, SDL_WINDOW_RESIZABLE);
    R = v ? SDL_CreateRenderer(v, -1, SDL_RENDERER_SOFTWARE) : NULL; if (!R || cargar(argv[1])) return 1;
    if (probar) return 0;
    SDL_RenderSetLogicalSize(R, 1280, 720); SDL_ShowCursor(SDL_DISABLE); fcntl(0, F_SETFL, O_NONBLOCK);
    static const int PESO[6] = {0, 8, 57, 25, 10, 0}; const float OX = 640, OY = 130, K = 1.25f, BX = OX + 226 * K; float BY = OY + 196 * K;      /* boca: abajo del ojo */
    long ram = sysconf(_SC_PHYS_PAGES) / 256 * (sysconf(_SC_PAGESIZE) / 4096); if (getenv("OCTO_RAM_PRUEBA")) ram = atol(getenv("OCTO_RAM_PRUEBA"));
    if (ram < 5000) { SX = 1.14f; SY = .82f; } else if (ram >= 12000) { SX = 1.05f; SY = 1.07f; }
    BY = ey(BY); float tr = 92, tg = 42, tb = 68;      /* color del brazo: el de su piel, apenas teñido con lo que come */
    int paso = 1, pct = 0, mb = 0, tot = 0, comidos = 0, caja = 0, fin = 0; Uint32 t_fin = 0, t0 = 0, masca = 0; float corr = 0; char buf[4096]; size_t nb = 0;
    for (;;) {
        SDL_Event e; while (SDL_PollEvent(&e)) {}               /* no se cierra ni con Alt+F4: hay un disco a medio copiar */
        ssize_t k = read(0, buf + nb, sizeof buf - 1 - nb); if (k == 0 && !fin) return 0;
        if (k > 0) {
            nb += (size_t)k; buf[nb] = 0; char *l = buf, *s;
            while ((s = strchr(l, '\n'))) { *s = 0; int a, b, c, d;
                if (sscanf(l, "AV %d %d %d %d", &a, &b, &c, &d) == 4 && a >= 1 && a <= 4) { if (a != paso) { paso = a; comidos = 0; } pct = b < 0 ? 0 : b > 100 ? 100 : b; mb = c; tot = d; }
                else if (!strncmp(l, "FIN ", 4)) { if (strcmp(l + 4, "bien")) return 0; fin = 1; paso = 5; pct = 100; t_fin = SDL_GetTicks(); }
                l = s + 1; }
            nb = strlen(l); memmove(buf, l, nb + 1); if (nb > 4000) nb = 0;
        }
        Uint32 t = SDL_GetTicks(); if (fin && t - t_fin > 3500) return 0;
        /* un paquete por cada 1% copiado; si se junta más de uno, los traga más rápido */
        int deben = paso == 2 ? pct - comidos : 0; float dur = deben > 3 ? 220 : 620, a = 0; if (deben > 8) { comidos = pct - 8; }
        if (!t0 && deben > 0) t0 = t;
        if (t0) { a = (float)(t - t0) / dur; if (a >= 1) { a = 0; t0 = 0; comidos++; caja++; corr = 118; masca = t; } }
        if (corr > 0) { corr -= deben > 3 ? 40 : 14; if (corr < 0) corr = 0; }
        int total = 0; for (int i = 1; i < paso && i < 5; i++) total += PESO[i]; total += paso < 5 ? PESO[paso] * pct / 100 : 0; if (paso == 5) total = 100;

        SDL_SetRenderDrawColor(R, 11, 21, 32, 255); SDL_RenderClear(R);
        pegar(dibn("titulo", paso, ""), 56, 44); pegar(dibn("detalle", paso, ""), 58, 104);
        if (paso < 5) { float x = numero("g", pct, 56, 150); pegar(dib("gpor"), x + 6, 150); if (tot > 1) { x = numero("c", mb, 60, 252) + 7; x += (float)pegar(dib("cde"), x, 252) + 7; x = numero("c", tot, x, 252) + 7; pegar(dib("cmb"), x, 252); } }
        /* cinta con los paquetes que faltan */
        if (paso <= 2) {
            SDL_Rect cl = {0, 300, 600, 300}; SDL_RenderSetClipRect(R, &cl); pegar(dib("cinta"), -40 - fmodf(corr, 40), 512);
            for (int i = t0 ? 1 : 0; i < 6; i++) { if (paso == 2 && pct >= 100 && !t0) break; pegar(dibn("caja", (caja + i) % 12, ""), 470 - 118.0f * (float)i - corr, 430); }
            SDL_RenderSetClipRect(R, NULL);
        }
        /* OCTO: engorda un poquito con lo que lleva comido */
        float g = 1 + 0.07f * (float)total / 100, w = 440 * K * g, h = 390 * K, ox = OX - (w - 440 * K) / 2, bal = 3 * sinf((float)t / 420); w *= SX; ox = 915 - 220 * K * g * SX; SDL_FRect r = {ox, ey(OY) + bal, w, h * SY};
        { const Uint8 *q = COLOR[caja % 12]; float v = t0 || masca ? .10f : .02f; tr += (92 + (q[0] - 92) * .2f - tr) * v; tg += (42 + (q[1] - 42) * .2f - tg) * v; tb += (68 + (q[2] - 68) * .2f - tb) * v; }
        SDL_RenderCopyF(R, paso == 5 ? dib("listo")->t : dibn("tent", (int)(t / 130) % 8, "")->t, NULL, &r);
        const char *boca = "cuerpo_cerrada"; if (t0) boca = a > 0.45f ? "cuerpo_abierta" : "cuerpo_media"; else if (masca && t - masca < 500) boca = (t / 110) % 2 ? "cuerpo_mastica" : "cuerpo_cerrada"; else if (paso == 3) boca = (t / 260) % 2 ? "cuerpo_mastica" : "cuerpo_cerrada";
        if (paso < 5) SDL_RenderCopyF(R, dib(boca)->t, NULL, &r);
        /* el tentáculo que trabaja: va del cuerpo al paquete y lo lleva a la boca */
        float hx = ex(OX + 160 * K), hy = ey(OY + 272 * K) + bal, px = 0, py = 0, cx = 0, cy = 0;
        if (t0) { float u = a < 0.4f ? a / 0.4f : 1, z = a < 0.4f ? 0 : (a - 0.4f) / 0.6f; z = z * z * (3 - 2 * z); float ax = 522, ay = 442, rx = OX + 90 * K, ry = OY + 300 * K; u = u * u * (3 - 2 * u);
            px = a < 0.4f ? rx + (ax - rx) * u : ax + (BX - 30 - ax) * z; py = a < 0.4f ? ry + (ay - ry) * u : ay + (BY - ay) * z - 90 * sinf(3.1416f * z);
            dib_t *c = dibn("caja", caja % 12, ""); float q = a < 0.7f ? 1 : 1 - (a - 0.7f) / 0.3f * 0.85f; if (a < 0.4f) pegar(c, 470, 430); else { SDL_FRect d = {px - (float)c->w * q / 2, py - 12 * q, (float)c->w * q, (float)c->h * q}; SDL_RenderCopyF(R, c->t, NULL, &d); }
            cx = (hx + px) / 2 - 30; cy = (hy > py ? hy : py) + 50; }
        SDL_Texture *pt = dib("punto")->t;
        for (int k = 0; t0 && k < 3; k++) for (int i = 0; i <= 60; i++) { float u = (float)i / 60, m = 1 - u, x = m * m * hx + 2 * m * u * cx + u * u * px, y = m * m * hy + 2 * m * u * cy + u * u * py, d = 23 - 8 * u;      /* contorno, piel y brillo */
            if (k == 0) d += 5;
            if (k == 2) { d *= .22f; x -= 3; y -= 4; }
            SDL_SetTextureColorMod(pt, k == 0 ? 14 : k == 1 ? (Uint8)tr : 140, k == 0 ? 8 : k == 1 ? (Uint8)tg : 82, k == 0 ? 18 : k == 1 ? (Uint8)tb : 112); SDL_FRect q = {x - d / 2, y - d / 2, d, d}; SDL_RenderCopyF(R, pt, NULL, &q); }
        /* los cuatro pasos y el aviso */
        for (int i = 1; i <= 4; i++) { float x = 60 + 150.0f * (float)(i - 1); SDL_FRect b = {x, 640, 134, 6}; SDL_SetRenderDrawColor(R, 32, 55, 71, 255); SDL_RenderFillRectF(R, &b); b.w *= i < paso ? 1 : i == paso ? (float)pct / 100 : 0; SDL_SetRenderDrawColor(R, 69, 216, 232, 255); SDL_RenderFillRectF(R, &b);
            pegar(dibn("paso", i, i <= paso ? "_si" : ""), x, 652); }
        if (paso < 5) pegar(dib("aviso"), 960, 648);
        SDL_RenderPresent(R); SDL_Delay(t0 || corr > 0 ? 40 : 90);
    }
}
