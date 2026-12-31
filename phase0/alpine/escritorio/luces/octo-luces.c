/* octo-luces: cuando OCTOPUS se repara, se nota con luz. Se enciende su ícono en la barra, sale un tentáculo fino de luz hasta lo que se rompió, lo prende y se retira.
 * Una corrida = una reparación: no queda nada en memoria. Lee /run/octopus/luz («ok|no TAB lugar»), que escribe octo-cuida. Los clics pasan a través.
 * También: «abrir» (tocaste un ícono: va rápido hasta ahí), «guarda» (guardado comprobado: la punta se cierra) y «no» (llega, tantea dos veces, se pone ámbar, vuelve y deja una marca).
 * Con una ventana en uso solo late el ícono; en pantalla completa, nada. En equipos livianos dibuja menos cuadros, solo la zona del tentáculo y sin el borde.
 * Autor: Nicolás Bergese. */
#include <fcntl.h>
#include <gtk/gtk.h>
#include <gtk-layer-shell.h>
#include <math.h>
#include <string.h>
#include <sys/file.h>
#define N 240
static double W, H, X0, Y0, px[N], py[N], nx[N], ny[N], dx, dy, ix, iy; static gint64 t0 = -1; static int corto, mal, liviana, guarda; static double vel = 1, dura = 4.6; static GtkWidget *v;
static double su(double t) { t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); }
static void halo(cairo_t *c, double x, double y, double r, double R, double G, double B, double a) {
    if (a <= .004) return;
    cairo_pattern_t *p = cairo_pattern_create_radial(x, y, 0, x, y, r); cairo_pattern_add_color_stop_rgba(p, 0, R, G, B, a); cairo_pattern_add_color_stop_rgba(p, .45, R, G, B, a * .38); cairo_pattern_add_color_stop_rgba(p, 1, R, G, B, 0);
    cairo_set_source(c, p); cairo_arc(c, x, y, r, 0, 2 * G_PI); cairo_fill(c); cairo_pattern_destroy(p);
}
static void camino(void) {                                         /* curva suave del ícono a la pieza, ondulada como un brazo */
    double ax = dx - ix, ay = dy - iy, l = hypot(ax, ay), k = MIN(70, l * .16);
    for (int i = 0; i < N; i++) { double u = i / (N - 1.0), o = (fabs(ay) > fabs(ax) ? 1.25 + .55 * sin(u * G_PI * 3.2) : sin(u * G_PI * 2.6)) * k * sin(u * G_PI);      /* hacia arriba se abre a la derecha: no tapa los íconos */ px[i] = ix + ax * u + (l > 1 ? -ay / l : 0) * o; py[i] = iy + ay * u + (l > 1 ? ax / l : 0) * o; if (fabs(ay) < 60) py[i] -= sin(u * G_PI) * MIN(90, l * .2); }
    for (int i = 0; i < N; i++) { int a = i ? i - 1 : 0, b = i < N - 1 ? i + 1 : i; double tx = px[b] - px[a], ty = py[b] - py[a], m = hypot(tx, ty); nx[i] = m ? -ty / m : 0; ny[i] = m ? tx / m : 0; }
}
static gboolean pintar(GtkWidget *w, cairo_t *c, gpointer x) {
    (void)w; (void)x; cairo_set_operator(c, CAIRO_OPERATOR_SOURCE); cairo_set_source_rgba(c, 0, 0, 0, 0); cairo_paint(c); cairo_set_operator(c, CAIRO_OPERATOR_OVER);
    if (t0 < 0) t0 = g_get_monotonic_time();
    double t = (g_get_monotonic_time() - t0) / 1e6 * vel, viv = su(t / .4) * (1 - su((t - (corto ? 2.2 : mal ? 5 : 3.7)) / .8)), A[3] = {.37, .80, 1}, V[3] = {.69, .51, 1};
    if (mal) { double q = corto ? 1 : su((t - 2.7) / .4), M[3] = {1, .69, .25}; for (int k = 0; k < 3; k++) { A[k] += (M[k] - A[k]) * q; V[k] += (M[k] - V[k]) * q; } }      /* ámbar recién cuando se sabe que no pudo */
    cairo_translate(c, -X0, -Y0);
    if (!liviana && !corto && vel == 1) for (int k = 0; k < 4; k++) {          /* el borde respira apenas */
        double a = (.10 + .05 * sin(t * 2.4 + k * 1.57)) * viv, g = 60; cairo_pattern_t *p = k == 0 ? cairo_pattern_create_linear(0, 0, 0, g) : k == 1 ? cairo_pattern_create_linear(W, 0, W - g, 0) : k == 2 ? cairo_pattern_create_linear(0, H, 0, H - g) : cairo_pattern_create_linear(0, 0, g, 0);
        cairo_pattern_add_color_stop_rgba(p, 0, A[0], A[1], A[2], a); cairo_pattern_add_color_stop_rgba(p, .4, A[0], A[1], A[2], a * .3); cairo_pattern_add_color_stop_rgba(p, 1, A[0], A[1], A[2], 0); cairo_set_source(c, p);
        if (k == 0) cairo_rectangle(c, 0, 0, W, g); else if (k == 1) cairo_rectangle(c, W - g, 0, g, H); else if (k == 2) cairo_rectangle(c, 0, H - g, W, g); else cairo_rectangle(c, 0, 0, g, H);
        cairo_fill(c); cairo_pattern_destroy(p);
    }
    halo(c, ix, iy, 46, A[0], A[1], A[2], .62 * viv * (.8 + .2 * sin(t * 5)));
    if (!corto) {
        int a = (int)(su((t - 2.7) / 1.1) * (N - 1)), b = (int)(su((t - .25) / 1.3) * (N - 1));
        if (mal) { a = 0; double g = t > 1.6 && t < 2.8 ? .09 * fabs(sin((t - 1.6) / 1.2 * 2 * G_PI)) : 0; b = (int)((su((t - .25) / 1.3) - g) * (1 - su((t - 3.2) / 1.9)) * (N - 1)); }      /* tantea dos veces y vuelve despacio */
        cairo_set_line_cap(c, CAIRO_LINE_CAP_ROUND);
        for (int capa = liviana ? 1 : 0; capa < 3; capa++) for (int i = a; i + 3 <= b; i += 3) {
            double u = i / (double)N, s = sin(u * 15 - t * 9), pul = .42 + .58 * (s > 0 ? s * s * s : 0), an = 4.2 * (1 - u) + 1.1, on = 2.4 * sin(i * .06 - t * 4) * sin(G_PI * u), o2 = 2.4 * sin((i + 3) * .06 - t * 4) * sin(G_PI * (i + 3) / N);
            cairo_set_line_width(c, capa == 0 ? an * 5 : capa == 1 ? an * 2.5 : an); cairo_set_source_rgba(c, A[0] * (1 - u) + V[0] * u, A[1] * (1 - u) + V[1] * u, A[2], pul * (capa == 0 ? .07 : capa == 1 ? .17 : .92));
            cairo_move_to(c, px[i] + nx[i] * on, py[i] + ny[i] * on); cairo_line_to(c, px[i + 3] + nx[i + 3] * o2, py[i + 3] + ny[i + 3] * o2); cairo_stroke(c);
        }
        for (int i = a; i < b; i += 9) { double u = i / (double)N, s = sin(u * 15 - t * 9 + .5), d = 7 * (1 - u) + 3; cairo_set_source_rgba(c, .75, .93, 1, .35 + .6 * (s > 0 ? s * s : 0)); cairo_arc(c, px[i] + nx[i] * d, py[i] + ny[i] * d, 2.1 * (1 - u) + .8, 0, 2 * G_PI); cairo_fill(c); }      /* ventosas */
        if (mal) halo(c, dx, dy, 50, A[0], A[1], A[2], .75 * su((t - 1.35) / .4) * (1 - su((t - 6.2) / 1.2)));      /* la marca queda un rato después de irse */
        else halo(c, dx, dy, 64, .5, .72, 1, .7 * su((t - 1.35) / .4) * (1 - su((t - 3) / .9)));
        double r = (t - 1.7) / 1.1; if (!mal && r > 0 && r < 1) { cairo_set_line_width(c, guarda ? 3.5 : 2.5); cairo_set_source_rgba(c, A[0], A[1], A[2], guarda ? .85 * su(r * 3) * (1 - su((r - .8) / .2)) : .55 * (1 - r)); cairo_arc(c, dx, dy, guarda ? 62 - 46 * su(r) : 16 + r * 70, 0, 2 * G_PI); cairo_stroke(c); }
    }
    return TRUE;
}
static gboolean cuadro(gpointer x) { (void)x; if (t0 >= 0 && (g_get_monotonic_time() - t0) / 1e6 * vel > dura) { gtk_main_quit(); return FALSE; } gtk_widget_queue_draw(v); return TRUE; }
static void sin_clics(GtkWidget *w, gpointer x) { (void)x; cairo_region_t *r = cairo_region_create(); gdk_window_input_shape_combine_region(gtk_widget_get_window(w), r, 0, 0); cairo_region_destroy(r); }
static char *leer(const char *p) { char *b = NULL; g_file_get_contents(p, &b, NULL, NULL); return g_strstrip(b ? b : g_strdup("")); }
int main(int argc, char **argv) {
    char *p = g_build_filename(g_getenv("XDG_RUNTIME_DIR") ? g_getenv("XDG_RUNTIME_DIR") : "/run/persona", "luces.pid", NULL); int f = open(p, O_RDWR | O_CREAT | O_CLOEXEC, 0600);     char *l = argc > 1 && strchr(argv[1], ':') ? g_strdelimit(g_strdup(argv[1]), ":", '\t') : leer("/run/octopus/luz"), **q = g_strsplit(l, "\t", 3); if (!q[0] || !q[0][0]) return 0;      /* octo-luces ok:wifi, para verla */
    int ab = !strcmp(q[0], "abrir"); guarda = !strcmp(q[0], "guarda"); mal = !strcmp(q[0], "no"); vel = ab ? 2.2 : 1;
    for (int i = 0; f >= 0 && flock(f, LOCK_EX | LOCK_NB); i++) { if (ab || i > 80) return 0; g_usleep(100000); }      /* ya hay una luz: abrir no espera; un arreglo, sí */
    const char *lu = q[1] ? q[1] : "adentro"; char *o = NULL; liviana = !strcmp(leer("/run/octopus/potencia"), "liviana"); if (ab && liviana) return 0;      /* ahí la luz le sacaría lugar a lo que se está abriendo */
    if (g_spawn_command_line_sync("lswt -j", &o, NULL, NULL, NULL) && o) { char *s = g_strjoinv("", g_strsplit(o, " ", -1)); if (strstr(s, "\"fullscreen\":true")) return 0; if (strstr(s, "\"activated\":true")) corto = 1; } if (corto && ab) return 0;
    g_setenv("GDK_BACKEND", "wayland", TRUE); g_setenv("NO_AT_BRIDGE", "1", TRUE); g_setenv("GDK_RENDERING", "similar", FALSE); if (!gtk_init_check(&argc, &argv) || !gtk_layer_is_supported()) return 3;
    GdkDisplay *d = gdk_display_get_default(); GdkMonitor *m = gdk_display_get_n_monitors(d) ? gdk_display_get_monitor(d, 0) : NULL; GdkRectangle g; if (!m) return 3;
    gdk_monitor_get_geometry(m, &g); W = g.width; H = g.height; int arriba = strstr(leer("/run/octopus/barra-lugar"), "arriba") || strstr(leer("/run/octopus/barra-lugar"), "top"); double by = arriba ? 28 : H - 28; ix = 131; iy = by; dx = ix; dy = by;
    if (g_str_has_prefix(lu, "icono")) { dx = 61; dy = 38 + 92 * atoi(lu + 5) + (arriba ? 56 : 0); } else if (!strcmp(lu, "wifi")) { dx = W - 172; } else if (!strcmp(lu, "reloj")) { dx = W - 52; } else if (!strcmp(lu, "guardar")) { dx = W - 260; } else if (!strcmp(lu, "barra")) { dx = W / 2; } else corto = 1;
    dura = corto ? 3.1 : mal ? 7.4 : 4.6; camino(); double w = W, h = H; if (corto) { w = h = 120; X0 = ix - 60; Y0 = CLAMP(iy - 60, 0, H - 120); } else if (liviana) { double a = W, b = H, c = 0, e = 0; for (int i = 0; i < N; i++) { a = MIN(a, px[i]); b = MIN(b, py[i]); c = MAX(c, px[i]); e = MAX(e, py[i]); } X0 = floor(MAX(0, a - 90)); Y0 = floor(MAX(0, b - 90)); w = ceil(MIN(W, c + 90) - X0); h = ceil(MIN(H, e + 90) - Y0); }
    v = gtk_window_new(GTK_WINDOW_TOPLEVEL); GtkWindow *z = GTK_WINDOW(v); gtk_layer_init_for_window(z); gtk_layer_set_namespace(z, "octo-luces"); gtk_layer_set_layer(z, GTK_LAYER_SHELL_LAYER_OVERLAY); gtk_layer_set_exclusive_zone(z, -1); gtk_layer_set_monitor(z, m);
    gtk_layer_set_anchor(z, GTK_LAYER_SHELL_EDGE_LEFT, TRUE); gtk_layer_set_anchor(z, GTK_LAYER_SHELL_EDGE_TOP, TRUE); gtk_layer_set_margin(z, GTK_LAYER_SHELL_EDGE_LEFT, (int)X0); gtk_layer_set_margin(z, GTK_LAYER_SHELL_EDGE_TOP, (int)Y0); gtk_widget_set_size_request(v, (int)w, (int)h);
    GdkVisual *vi = gdk_screen_get_rgba_visual(gdk_screen_get_default()); if (!vi) return 3;
    gtk_widget_set_visual(v, vi); gtk_widget_set_app_paintable(v, TRUE); g_signal_connect(v, "draw", G_CALLBACK(pintar), NULL); g_signal_connect(v, "realize", G_CALLBACK(sin_clics), NULL); gtk_widget_show(v);
    g_timeout_add(liviana ? 80 : 40, cuadro, NULL); g_timeout_add_seconds(12, (GSourceFunc)gtk_main_quit, NULL); gtk_main(); return 0;
}
