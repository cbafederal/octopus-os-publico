/* octo-lado volumen: control chico arriba del parlante de la barra (volumen y silencio), sin abrir el menú.
 * octo-lado buscar TEXTO: abre el panel con esa búsqueda ya puesta (lo usa la charla).
 * octo-lado [wifi|sonido]: panel lateral de vidrio de OCTOPUS (menú Inicio + Wi-Fi, volumen, brillo, batería, modo noche y apagar).
 * GTK3 + gtk-layer-shell, las mismas bibliotecas que ya usa la barra. Corre como "persona", sin privilegios:
 *   - Wi-Fi: habla con iwd por D-Bus. La clave viaja por un agente (nunca por la línea de comandos, un archivo ni el registro).
 *   - volumen: amixer. brillo: /sys/class/backlight (octo-escritorio le da permiso solo a ese archivo).
 *   - apagar/reiniciar: deja el pedido de siempre en /run/octopus/sesion/pedido, después de confirmar acá.
 * El vidrio es una foto chica de lo que hay atrás (grim), desenfocada una sola vez al abrir: después no gasta procesador.
 * Si ya está abierto, lo cierra. Sale con 3 si la pantalla no permite paneles (octo-menu usa entonces el menú viejo). */
#include <gtk/gtk.h>
#include <gtk-layer-shell.h>
#include <glib-unix.h>
#include <glib/gstdio.h>
#include <gio/gio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <glob.h>
#include <fcntl.h>
#include <sys/file.h>

#define IWD "net.connman.iwd"
#define ICO "/usr/share/octopus/iconos/"
#define BIN "/octopus/bin/"
#define ANCHO 330

static GtkWidget *ventana, *vidrio, *buscador, *cuerpo, *resultados, *pie, *w_lista, *w_flecha, *w_red, *w_fila_red, *rollo, *fila_prog, *arbol;
static cairo_surface_t *foto; static char *run, *acento; static gboolean noche, potente, vieja;

/* ---------- utilidades ---------- */
static GtkWidget *clase(GtkWidget *w, const char *c) { gtk_style_context_add_class(gtk_widget_get_style_context(w), c); return w; }
static GtkWidget *texto(const char *t, const char *c) {
    GtkWidget *l = gtk_label_new(t); gtk_label_set_xalign(GTK_LABEL(l), 0); gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END); return c ? clase(l, c) : l;
}
static GtkWidget *caja(gboolean vertical, int sep) { return gtk_box_new(vertical ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL, sep); }
static void meter(GtkWidget *b, GtkWidget *w, gboolean crece) { gtk_box_pack_start(GTK_BOX(b), w, crece, crece, 0); }
static void vaciar(GtkWidget *b) { GList *l = gtk_container_get_children(GTK_CONTAINER(b)); for (GList *i = l; i; i = i->next) gtk_widget_destroy(i->data); g_list_free(l); }
static GtkWidget *icono(const char *n, int px) {                    /* nombre de iconos/ (l-*.png) o ruta entera */
    char *p = n[0] == '/' ? g_strdup(n) : g_strconcat(ICO, n, ".png", NULL); int e = gtk_widget_get_scale_factor(ventana);
    GdkPixbuf *b = gdk_pixbuf_new_from_file_at_size(p, px * e, px * e, NULL); GtkWidget *w; g_free(p);
    if (b) { cairo_surface_t *s = gdk_cairo_surface_create_from_pixbuf(b, e, NULL); w = gtk_image_new_from_surface(s); cairo_surface_destroy(s); g_object_unref(b); }
    else w = gtk_image_new();
    gtk_widget_set_size_request(w, px, px); return w;
}
static void nombre_accesible(GtkWidget *w, const char *n) { atk_object_set_name(gtk_widget_get_accessible(w), n); gtk_widget_set_tooltip_text(w, n); }
static void cerrar(void) { gtk_main_quit(); }
static void lanzar(const char *cmd) {
    char *con = g_strconcat(BIN "octo-abriendo ", cmd, NULL), *a[] = {"setsid", "sh", "-c", con, NULL};      /* marca «Abriendo…» en la barra */
    g_spawn_async(g_get_home_dir(), a, NULL, G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL, NULL, NULL, NULL, NULL); g_free(con); cerrar();
}
static void al_tocar(GtkWidget *w, gpointer d) { (void)w; lanzar(d); }
static char *correr(char **a) { char *o = NULL; if (!g_spawn_sync(NULL, a, NULL, G_SPAWN_SEARCH_PATH | G_SPAWN_STDERR_TO_DEV_NULL, NULL, NULL, &o, NULL, NULL, NULL)) return NULL; return o; }
static char *leer(const char *p) { char *t = NULL; return g_file_get_contents(p, &t, NULL, NULL) ? g_strstrip(t) : NULL; }

/* fila del panel: ícono, nombre y algo a la derecha */
static GtkWidget *fila(const char *ico, const char *nom, GtkWidget *der) {
    GtkWidget *b = clase(gtk_button_new(), "fila"), *h = caja(FALSE, 13); gtk_button_set_relief(GTK_BUTTON(b), GTK_RELIEF_NONE);
    meter(h, icono(ico, 19), FALSE); meter(h, texto(nom, "nombre"), TRUE); if (der) gtk_box_pack_end(GTK_BOX(h), der, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(b), h); return b;
}
static GtkWidget *fila_cmd(const char *ico, const char *nom, GtkWidget *der, const char *cmd) {
    GtkWidget *b = fila(ico, nom, der); g_signal_connect_data(b, "clicked", G_CALLBACK(al_tocar), g_strdup(cmd), (GClosureNotify)(void (*)(void))g_free, 0); return b;
}
static gboolean pintar_punto(GtkWidget *w, cairo_t *c, gpointer color) {
    GdkRGBA k; gdk_rgba_parse(&k, color); gdk_cairo_set_source_rgba(c, &k);
    cairo_arc(c, gtk_widget_get_allocated_width(w) / 2.0, gtk_widget_get_allocated_height(w) / 2.0, 4, 0, 2 * G_PI); cairo_fill(c); return FALSE;
}
static GtkWidget *punto(const char *color) { GtkWidget *d = gtk_drawing_area_new(); gtk_widget_set_size_request(d, 10, 10); g_signal_connect(d, "draw", G_CALLBACK(pintar_punto), (gpointer)color); return d; }
/* ramita que une cada elemento con su padre, como en un árbol. dato: 1 = es el último */
static gboolean pintar_rama(GtkWidget *w, cairo_t *c, gpointer ultimo) {
    double h = gtk_widget_get_allocated_height(w), a = gtk_widget_get_allocated_width(w), m = 14;
    cairo_set_source_rgba(c, 1, 1, 1, .34); cairo_set_line_width(c, 1); cairo_move_to(c, 1.5, 0); cairo_line_to(c, 1.5, m - 6);
    cairo_curve_to(c, 1.5, m - 1, 4, m + .5, 8, m + .5); cairo_line_to(c, a, m + .5); cairo_stroke(c);
    if (!GPOINTER_TO_INT(ultimo)) { cairo_move_to(c, 1.5, 0); cairo_line_to(c, 1.5, h); cairo_stroke(c); }
    return FALSE;
}
static GtkWidget *ramificar(GtkWidget *hijo, gboolean ultimo) {
    GtkWidget *h = caja(FALSE, 4), *r = gtk_drawing_area_new(); gtk_widget_set_size_request(r, 15, 28); gtk_widget_set_margin_start(r, 22);
    g_signal_connect(r, "draw", G_CALLBACK(pintar_rama), GINT_TO_POINTER(ultimo)); meter(h, r, FALSE); meter(h, hijo, TRUE); return h;
}
static gboolean pintar_flecha(GtkWidget *w, cairo_t *c, gpointer x) {
    (void)x; double y = gtk_widget_get_allocated_height(w) / 2.0, s = g_object_get_data(G_OBJECT(w), "abierta") ? 2.5 : -2.5;
    cairo_set_source_rgba(c, 1, 1, 1, .9); cairo_set_line_width(c, 1.7); cairo_set_line_cap(c, CAIRO_LINE_CAP_ROUND); cairo_set_line_join(c, CAIRO_LINE_JOIN_ROUND);
    cairo_move_to(c, 1.5, y + s); cairo_line_to(c, 6.5, y - s); cairo_line_to(c, 11.5, y + s); cairo_stroke(c); return FALSE;
}
static GtkWidget *flecha(gboolean abierta) { GtkWidget *f = gtk_drawing_area_new(); gtk_widget_set_size_request(f, 13, 14); g_object_set_data(G_OBJECT(f), "abierta", GINT_TO_POINTER(abierta)); g_signal_connect(f, "draw", G_CALLBACK(pintar_flecha), NULL); return f; }
static GtkWidget *globo(const char *t, const char *c) { GtkWidget *g = clase(gtk_label_new(t), c); gtk_widget_set_valign(g, GTK_ALIGN_CENTER); return g; }
static void desplegar(GtkWidget *b, gpointer lista) {
    GtkWidget *f = g_object_get_data(G_OBJECT(b), "flecha"); gboolean v = !gtk_widget_get_visible(lista);
    gtk_widget_set_visible(lista, v); if (f) { g_object_set_data(G_OBJECT(f), "abierta", GINT_TO_POINTER(v)); gtk_widget_queue_draw(f); }
}

/* ---------- aplicaciones y programas del dueño (.desktop) ---------- */
typedef struct { char *nom, *cmd, *ico, *busca; gboolean prog, propia; } app_t;
static GPtrArray *apps;
static char *plegar(const char *s) { char *n = g_utf8_normalize(s, -1, G_NORMALIZE_ALL); GString *o = g_string_new(NULL);
    for (const char *p = n ? n : ""; *p; p = g_utf8_next_char(p)) { gunichar u = g_utf8_get_char(p); if (!g_unichar_ismark(u)) g_string_append_unichar(o, g_unichar_tolower(u)); }
    g_free(n); return g_string_free(o, FALSE); }
static int ordenar(gconstpointer a, gconstpointer b) { const app_t *x = *(app_t *const *)a, *y = *(app_t *const *)b; return g_strcmp0(x->busca, y->busca); }
static void leer_apps(void) {
    apps = g_ptr_array_new(); char *dirs[2] = {g_strdup("/usr/share/applications"), g_build_filename(g_get_home_dir(), ".local/share/applications", NULL)};
    for (int i = 0; i < 2; i++) {
        GDir *d = g_dir_open(dirs[i], 0, NULL); const char *f; if (!d) continue;
        while ((f = g_dir_read_name(d))) {
            if (!g_str_has_suffix(f, ".desktop")) continue;
            char *p = g_build_filename(dirs[i], f, NULL); GKeyFile *k = g_key_file_new(); const char *S = "Desktop Entry";
            if (g_key_file_load_from_file(k, p, 0, NULL) && !g_key_file_get_boolean(k, S, "NoDisplay", NULL) && !g_key_file_get_boolean(k, S, "Hidden", NULL)) {
                char *n = g_key_file_get_locale_string(k, S, "Name", NULL, NULL), *e = g_key_file_get_string(k, S, "Exec", NULL), *c = g_key_file_get_string(k, S, "Categories", NULL),
                     *g = g_key_file_get_string(k, S, "Comment", NULL);
                if (n && e && !strstr(e, "octo-sesion apagar") && !strstr(e, "octo-sesion reiniciar")) {
                    app_t *a = g_new0(app_t, 1); GRegex *r = g_regex_new(" ?%[fFuUdDnNickvm]", 0, 0, NULL); char *x = g_regex_replace_literal(r, e, -1, 0, "", 0, NULL); g_regex_unref(r);
                    a->cmd = g_key_file_get_boolean(k, S, "Terminal", NULL) ? g_strconcat("foot ", x, NULL) : g_strdup(x); g_free(x);
                    a->nom = g_strdup(n); a->ico = g_key_file_get_string(k, S, "Icon", NULL); a->prog = c && strstr(c, "X-OctopusPrograma"); a->propia = strstr(e, "/octopus/") != NULL;
                    char *t = g_strconcat(n, " ", g ? g : "", " ", c ? c : "", NULL); a->busca = plegar(t); g_free(t); g_ptr_array_add(apps, a);
                }
                g_free(n); g_free(e); g_free(c); g_free(g);
            }
            g_key_file_free(k); g_free(p);
        }
        g_dir_close(d);
    }
    g_ptr_array_sort(apps, ordenar); g_free(dirs[0]); g_free(dirs[1]);
}
static const char *icono_app(app_t *a) { return a->ico && a->ico[0] == '/' && g_file_test(a->ico, G_FILE_TEST_EXISTS) ? a->ico : a->prog ? "l-programas" : "l-app"; }
static char *primero;                                             /* lo que abre Enter en el buscador */
/* archivos: octo-archivos arma la lista aparte y contesta en otro proceso; la pantalla nunca espera */
static GtkWidget *arch_caja; static GCancellable *arch_corta; static char *arch_q, *arch_primero; static GPid lista_pid; static guint arch_t; static int arch_apps; static void arch_pedir(void);
static gboolean arch_otra(gpointer x) { (void)x; arch_t = 0; arch_pedir(); return FALSE; }
static void lista_fin(GPid p, gint c, gpointer x) { (void)c; (void)x; g_spawn_close_pid(p); lista_pid = 0; arch_pedir(); }
static void lista_armar(void) {
    char *a[] = {BIN "octo-archivos", "lista", NULL}; if (lista_pid) return;
    if (g_spawn_async("/", a, NULL, G_SPAWN_DO_NOT_REAP_CHILD | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL, (GSpawnChildSetupFunc)(void (*)(void))setsid, NULL, &lista_pid, NULL)) g_child_watch_add(lista_pid, lista_fin, NULL); else lista_pid = 0;
}
static gboolean montajes(gint f, GIOCondition c, gpointer x) {    /* pusieron o sacaron un pendrive, o se abrió un disco */
    (void)c; (void)x; char b[4096]; lseek(f, 0, SEEK_SET); while (read(f, b, sizeof b) > 0) {}
    if (arch_q) { lista_armar(); arch_pedir(); } return TRUE;
}
static void correr_en_casa(const char *prog, const char *arg) {
    char *a[] = {"setsid", (char *)prog, (char *)arg, NULL}; g_spawn_async(g_get_home_dir(), a, NULL, G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL, NULL, NULL, NULL, NULL); cerrar();
}
static void abrir_carpeta(GtkWidget *w, gpointer r) { (void)w; char *d = g_file_test(r, G_FILE_TEST_IS_DIR) ? g_strdup(r) : g_path_get_dirname(r); correr_en_casa("pcmanfm", d); g_free(d); }
static void abrir_ruta(GtkWidget *w, gpointer r) {                /* lo que se podría ejecutar no se ejecuta: se muestra su carpeta */
    char *ct = g_content_type_guess(r, NULL, 0, NULL), *min = g_ascii_strdown(r, -1); static const char *NO[] = {".desktop", ".sh", ".py", ".exe", ".msi", ".bat", ".cmd", ".ps1", ".vbs", ".js", ".jar", ".run", ".appimage", NULL};
    gboolean no = g_file_test(r, G_FILE_TEST_IS_DIR); for (int i = 0; NO[i]; i++) no |= g_str_has_suffix(min, NO[i]);
    gboolean ve = g_str_has_prefix(ct, "image/") || g_str_has_prefix(ct, "text/") || g_str_has_prefix(ct, "video/") || g_str_has_prefix(ct, "audio/") || !strcmp(ct, "application/pdf"); g_free(min);
    GAppInfo *a = no ? NULL : g_app_info_get_default_for_type(ct, FALSE); const char *e = a ? g_app_info_get_executable(a) : NULL; if (e && strstr(e, "firefox")) g_clear_object(&a); g_free(ct);
    if (a) { GList l = {g_file_new_for_path(r), NULL, NULL}; if (!g_chdir(g_get_home_dir()) && g_app_info_launch(a, &l, NULL, NULL)) cerrar(); else abrir_carpeta(w, r); g_object_unref(l.data); g_object_unref(a); }
    else if (ve && !no) { char *u = g_filename_to_uri(r, NULL, NULL); correr_en_casa(BIN "octo-web", u); g_free(u); }
    else abrir_carpeta(w, r);
}
static void disco_pedir(GtkWidget *w, gpointer id) {
    char *p = g_strconcat("/run/octopus/archivos/pedidos/", id, NULL); g_file_set_contents(p, "", 0, NULL); g_free(p); gtk_widget_set_sensitive(w, FALSE); if (!arch_t) arch_t = g_timeout_add(1200, arch_otra, NULL);
}
static void arch_nota(const char *t) { GtkWidget *l = clase(texto(t, "red"), "aviso"); gtk_label_set_line_wrap(GTK_LABEL(l), TRUE); gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_NONE); gtk_label_set_max_width_chars(GTK_LABEL(l), 32); meter(arch_caja, l, FALSE); }
static void arch_discos(void) {
    char *t = leer("/run/octopus/archivos/discos.txt"), **l = g_strsplit(t ? t : "", "\n", 0); g_free(t);
    for (int i = 0; l[i]; i++) {
        char **k = g_strsplit(l[i], "\t", 3); if (g_strv_length(k) == 3) {
            char *m = g_strdup_printf(!strcmp(k[2], "bitlocker") ? "Disco de %d GB cifrado con BitLocker: no puedo mirarlo." : "No pude abrir el disco de Windows de %d GB. No le cambié nada.", (atoi(k[1]) + 512) / 1024);
            if (!strcmp(k[2], "bitlocker") || !strcmp(k[2], "falla")) arch_nota(m);
            else if (!strcmp(k[2], "libre")) {
                GtkWidget *b = clase(gtk_button_new_with_label("Buscar también en este disco"), "suave"); char *n = g_strdup_printf("Windows, %d GB · solo leer, hasta apagar", (atoi(k[1]) + 512) / 1024);
                gtk_widget_set_margin_top(b, 8); gtk_widget_set_margin_start(b, 12); gtk_widget_set_margin_end(b, 12); g_signal_connect_data(b, "clicked", G_CALLBACK(disco_pedir), g_strdup(k[0]), (GClosureNotify)(void (*)(void))g_free, 0);
                meter(arch_caja, b, FALSE); GtkWidget *c = texto(n, "chico"); gtk_widget_set_margin_start(c, 16); gtk_widget_set_margin_top(c, 3); meter(arch_caja, c, FALSE); g_free(n);
            }
            g_free(m); }
        g_strfreev(k);
    }
    g_strfreev(l);
}
static void arch_llego(GObject *o, GAsyncResult *r, gpointer x) {
    (void)x; GBytes *b = NULL; GError *e = NULL; if (!g_subprocess_communicate_finish(G_SUBPROCESS(o), r, &b, NULL, &e)) { g_error_free(e); return; }
    gsize n; const char *p = g_bytes_get_data(b, &n), *f = p + n, *c[3 + 4 * 8]; int k = 0; for (; p && p < f && k < 35; p += strlen(p) + 1) c[k++] = p;
    if (!arch_q || k < 2) { g_bytes_unref(b); return; }
    gboolean arma = lista_pid && !strcmp(c[0], "armando"); int total = atoi(c[1]); vaciar(arch_caja); g_clear_pointer(&arch_primero, g_free); if (k > 2) meter(arch_caja, texto("ARCHIVOS", "seccion"), FALSE);
    for (int i = 2; i + 3 < k; i += 4) {
        char *nom = g_filename_display_name(c[i + 2]), *lug = g_filename_display_name(c[i + 3]); GtkWidget *h = caja(FALSE, 4), *v = caja(TRUE, 0), *q = caja(FALSE, 13), *a = clase(clase(gtk_button_new(), "fila"), "arch"), *d = clase(gtk_button_new(), "sub");
        gtk_button_set_relief(GTK_BUTTON(a), GTK_RELIEF_NONE); GtkWidget *t = texto(nom, "nombre"), *s = texto(lug, "chico"); gtk_label_set_ellipsize(GTK_LABEL(t), PANGO_ELLIPSIZE_MIDDLE); gtk_label_set_ellipsize(GTK_LABEL(s), PANGO_ELLIPSIZE_START); meter(v, t, FALSE); meter(v, s, FALSE);
        meter(q, icono(c[i][0] == 'C' ? "l-archivos" : "l-documento", 19), FALSE); meter(q, v, TRUE); gtk_container_add(GTK_CONTAINER(a), q); nombre_accesible(a, nom); g_signal_connect_data(a, "clicked", G_CALLBACK(abrir_ruta), g_strdup(c[i + 1]), (GClosureNotify)(void (*)(void))g_free, 0); meter(h, a, TRUE);
        if (c[i][0] == 'A') { gtk_container_add(GTK_CONTAINER(d), icono("l-archivos", 16)); gtk_widget_set_valign(d, GTK_ALIGN_CENTER); nombre_accesible(d, "Abrir la carpeta"); g_signal_connect_data(d, "clicked", G_CALLBACK(abrir_carpeta), g_strdup(c[i + 1]), (GClosureNotify)(void (*)(void))g_free, 0); meter(h, d, FALSE); }
        if (i == 2) { arch_primero = g_strdup(c[i + 1]); if (!arch_apps) clase(a, "activa"); } meter(arch_caja, h, FALSE); g_free(nom); g_free(lug);
    }
    if (total > (k - 2) / 4) { char t[80]; snprintf(t, sizeof t, "Hay %d más: agregá otra palabra.", total - (k - 2) / 4); arch_nota(t); }
    if (arma) arch_nota("Sigo buscando…"); else if (!total && !arch_apps) arch_nota("No encontré nada con ese nombre.");
    arch_discos(); gtk_widget_show_all(arch_caja); g_bytes_unref(b); if (arma && !arch_t) arch_t = g_timeout_add(400, arch_otra, NULL);
}
static void arch_pedir(void) {
    if (arch_corta) { g_cancellable_cancel(arch_corta); g_clear_object(&arch_corta); } if (!arch_q) return;
    GSubprocess *s = g_subprocess_new(G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL, BIN "octo-archivos", "buscar", arch_q, NULL); if (!s) return;
    arch_corta = g_cancellable_new(); g_subprocess_communicate_async(s, NULL, arch_corta, arch_llego, NULL); g_object_unref(s);
}
static void arch_buscar(const char *q, int apps_vistas) {        /* desde dos letras */
    gboolean nueva = !arch_q; g_clear_pointer(&arch_q, g_free); g_clear_pointer(&arch_primero, g_free); arch_apps = apps_vistas; arch_caja = caja(TRUE, 1); meter(resultados, arch_caja, FALSE);
    if (g_utf8_strlen(q, -1) >= 2) { arch_q = g_strdup(q); if (nueva) lista_armar(); } arch_pedir();
}
static void buscar(GtkEditable *e, gpointer x) {
    (void)x; char *q = plegar(gtk_entry_get_text(GTK_ENTRY(e))); g_strstrip(q); vaciar(resultados); g_free(primero); primero = NULL;
    gtk_widget_set_visible(cuerpo, !q[0]); gtk_widget_set_visible(resultados, q[0] != 0);
    if (q[0]) {
        int n = 0; arch_caja = NULL;
        for (int v = 0; v < 2; v++) for (guint i = 0; i < apps->len && n < 6; i++) {      /* primero los que empiezan así */
            app_t *a = apps->pdata[i]; const char *p = strstr(a->busca, q); if (!p || (p == a->busca) != (v == 0)) continue;
            GtkWidget *f = fila_cmd(icono_app(a), a->nom, NULL, a->cmd); if (!n++) { meter(resultados, texto("PROGRAMAS", "seccion"), FALSE); clase(f, "activa"); primero = g_strdup(a->cmd); } meter(resultados, f, FALSE);
        }
        arch_buscar(q, n); gtk_widget_show_all(resultados);
    } else { g_clear_pointer(&arch_q, g_free); g_clear_pointer(&arch_primero, g_free); arch_pedir(); }
    g_free(q);
}
static void entrar(GtkEntry *e, gpointer x) { (void)e; (void)x; if (primero) lanzar(primero); else if (arch_primero) abrir_ruta(NULL, arch_primero); }

/* ---------- volumen y brillo ---------- */
static int placa = -1; static char control[24]; static guint vol_t; static int vol_v;
static int volumen(gboolean *mudo) {                             /* 0-100, o -1 si no hay placa de sonido */
    static const char *C[] = {"Master", "PCM", "Speaker", "Headphone", NULL};
    for (int p = placa < 0 ? 0 : placa; p < (placa < 0 ? 4 : placa + 1); p++) for (int i = 0; C[i]; i++) {
        if (placa >= 0 && strcmp(C[i], control)) continue;
        char n[4]; snprintf(n, sizeof n, "%d", p); char *a[] = {"amixer", "-M", "-c", n, "sget", (char *)C[i], NULL}, *o = correr(a), *q = o ? strstr(o, "[") : NULL; int v = -1;
        while (q && sscanf(q, "[%d%%]", &v) != 1) q = strstr(q + 1, "[");
        if (v >= 0) { *mudo = strstr(o, "[off]") != NULL; placa = p; snprintf(control, sizeof control, "%s", C[i]); g_free(o); return v; }
        g_free(o);
    }
    return -1;
}
static gboolean vol_poner(gpointer x) {
    (void)x; vol_t = 0; char n[4], v[8]; snprintf(n, sizeof n, "%d", placa); snprintf(v, sizeof v, "%d%%", vol_v);
    char *a[] = {"amixer", "-q", "-M", "-c", n, "sset", control, v, vol_v ? "unmute" : "mute", NULL};
    g_spawn_async(NULL, a, NULL, G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL, NULL, NULL, NULL, NULL); return FALSE;
}
static void vol_cambia(GtkRange *r, gpointer x) { (void)x; vol_v = (int)gtk_range_get_value(r); if (!vol_t) vol_t = g_timeout_add(80, vol_poner, NULL); }
static char *luz; static int luz_max;
static int brillo(void) {
    glob_t g; int v = -1;
    if (!glob("/sys/class/backlight/*", 0, NULL, &g) && g.gl_pathc) {
        char *m = g_strconcat(g.gl_pathv[0], "/max_brightness", NULL), *t = leer(m); luz = g_strconcat(g.gl_pathv[0], "/brightness", NULL); luz_max = t ? atoi(t) : 0; g_free(t); g_free(m);
        t = leer(luz); if (t && luz_max > 0 && !access(luz, W_OK)) v = (int)lround(atoi(t) * 100.0 / luz_max);
        g_free(t);
    }
    globfree(&g); return v;
}
static void brillo_cambia(GtkRange *r, gpointer x) { (void)x; char t[16]; int f = open(luz, O_WRONLY | O_CLOEXEC); if (f < 0) return; int n = snprintf(t, sizeof t, "%d", (int)(gtk_range_get_value(r) * luz_max / 100)); if (write(f, t, (size_t)n) < 0) {} close(f); }
static GtkWidget *deslizador(const char *ico, const char *nom, int min, int v, GCallback f) {
    GtkWidget *h = clase(caja(FALSE, 13), "control"), *l = texto(nom, "nombre"), *s = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, min, 100, 1);
    gtk_scale_set_draw_value(GTK_SCALE(s), FALSE); gtk_range_set_value(GTK_RANGE(s), v); g_signal_connect(s, "value-changed", f, NULL); nombre_accesible(s, nom);
    gtk_widget_set_size_request(l, 74, -1); meter(h, icono(ico, 19), FALSE); meter(h, l, FALSE); meter(h, s, TRUE); g_object_set_data(G_OBJECT(h), "escala", s); return h;
}
static GtkWidget *bateria(void) {
    glob_t g; GtkWidget *f = NULL;
    if (!glob("/sys/class/power_supply/*", 0, NULL, &g)) for (size_t i = 0; i < g.gl_pathc && !f; i++) {
        char *p = g_strconcat(g.gl_pathv[i], "/type", NULL), *t = leer(p); g_free(p);
        if (t && !strcmp(t, "Battery")) {
            char *q = g_strconcat(g.gl_pathv[i], "/capacity", NULL), *c = leer(q), *r = g_strconcat(g.gl_pathv[i], "/status", NULL), *s = leer(r);
            if (c) { char m[48]; snprintf(m, sizeof m, "%s%%%s", c, s && !strcmp(s, "Charging") ? " · cargando" : ""); GtkWidget *h = clase(caja(FALSE, 13), "control");
                meter(h, icono("l-bateria", 19), FALSE); meter(h, texto("Batería", "nombre"), TRUE); gtk_box_pack_end(GTK_BOX(h), globo(m, atoi(c) <= 20 ? "globo-lleno" : "globo"), FALSE, FALSE, 0); f = h; }
            g_free(q); g_free(c); g_free(r); g_free(s);
        }
        g_free(t);
    }
    globfree(&g); return f;
}

static void foto_del_fondo(void);
/* ---------- modo noche: vidrio más oscuro y fondo de noche. octo-barra vuelve a abrir el fondo con el enlace nuevo ---------- */
static char *marca_noche(void) { return g_build_filename(g_get_home_dir(), ".config/octopus-noche", NULL); }
static gboolean cambiar_noche(GtkSwitch *s, gboolean v, gpointer x) {
    (void)s; (void)x; char *m = marca_noche(), *f = g_build_filename(run, "fondo.png", NULL), *t = g_build_filename(run, "fondo.nuevo", NULL), *d = g_build_filename(run, "fondo-dia.png", NULL), *q = NULL;
    noche = v; if (v) g_file_set_contents(m, "", 0, NULL); else unlink(m);
    q = v ? g_strdup("/usr/share/octopus/fondo-noche.png") : g_file_read_link(d, NULL); unlink(t);
    if (q && !symlink(q, t) && !rename(t, f)) { char *a[] = {"pkill", "-x", "swaybg", NULL}; g_free(correr(a)); }
    g_free(m); g_free(f); g_free(t); g_free(d); g_free(q); foto_del_fondo(); gtk_widget_queue_draw(vidrio); return FALSE;
}

/* ---------- Wi-Fi (iwd por D-Bus) ---------- */
static GDBusConnection *bus; static char *est, *disp, *pidiendo, *clave, *w_firma, *aviso, *aviso_red; static gboolean ocupado, escribiendo; static char *conectando;
static void redes_ver(void);
static GVariant *prop(GVariant *obj, const char *iface, const char *p) { GVariant *i = g_variant_lookup_value(obj, iface, NULL), *v = i ? g_variant_lookup_value(i, p, NULL) : NULL; if (i) g_variant_unref(i); return v; }
static char *prop_s(GVariant *obj, const char *iface, const char *p) { GVariant *v = prop(obj, iface, p); char *s = v && (g_variant_is_of_type(v, G_VARIANT_TYPE_STRING) || g_variant_is_of_type(v, G_VARIANT_TYPE_OBJECT_PATH)) ? g_variant_dup_string(v, NULL) : NULL; if (v) g_variant_unref(v); return s; }
static gboolean prop_b(GVariant *obj, const char *iface, const char *p) { GVariant *v = prop(obj, iface, p); gboolean b = v && g_variant_is_of_type(v, G_VARIANT_TYPE_BOOLEAN) && g_variant_get_boolean(v); if (v) g_variant_unref(v); return b; }
static GVariant *llamar(const char *obj, const char *iface, const char *met, GVariant *par) { return bus ? g_dbus_connection_call_sync(bus, IWD, obj, iface, met, par, NULL, G_DBUS_CALL_FLAGS_NO_AUTO_START, 3000, NULL, NULL) : NULL; }
static void olvidar_clave(void) { if (clave) { explicit_bzero(clave, strlen(clave)); g_free(clave); clave = NULL; } }
static void avisar(const char *red, const char *t) { g_free(aviso); g_free(aviso_red); aviso = g_strdup(t); aviso_red = g_strdup(red); }
static void agente(GDBusConnection *c, const char *s, const char *o, const char *i, const char *m, GVariant *p, GDBusMethodInvocation *inv, gpointer x) {
    (void)c; (void)s; (void)o; (void)i; (void)p; (void)x;
    if (!strcmp(m, "RequestPassphrase") && clave) { g_dbus_method_invocation_return_value(inv, g_variant_new("(s)", clave)); olvidar_clave(); }
    else if (!strcmp(m, "Release") || !strcmp(m, "Cancel")) g_dbus_method_invocation_return_value(inv, NULL);
    else g_dbus_method_invocation_return_dbus_error(inv, IWD ".Agent.Error.Canceled", "sin clave");
}
static void registrar_agente(void) {
    static const GDBusInterfaceVTable V = {agente, NULL, NULL, {0}};
    GDBusNodeInfo *n = g_dbus_node_info_new_for_xml("<node><interface name='" IWD ".Agent'><method name='Release'/><method name='Cancel'><arg type='s' direction='in'/></method>"
        "<method name='RequestPassphrase'><arg type='o' direction='in'/><arg type='s' direction='out'/></method><method name='RequestPrivateKeyPassphrase'><arg type='o' direction='in'/><arg type='s' direction='out'/></method>"
        "<method name='RequestUserNameAndPassword'><arg type='o' direction='in'/><arg type='s' direction='out'/><arg type='s' direction='out'/></method>"
        "<method name='RequestUserPassword'><arg type='o' direction='in'/><arg type='s' direction='in'/><arg type='s' direction='out'/></method></interface></node>", NULL);
    g_dbus_connection_register_object(bus, "/octopus/lado", n->interfaces[0], &V, NULL, NULL, NULL);
    GVariant *r = llamar("/net/connman/iwd", IWD ".AgentManager", "RegisterAgent", g_variant_new("(o)", "/octopus/lado")); if (r) g_variant_unref(r);
}
static void conectado(GObject *o, GAsyncResult *r, gpointer red) {
    GError *e = NULL; GVariant *v = g_dbus_connection_call_finish(G_DBUS_CONNECTION(o), r, &e); ocupado = FALSE; olvidar_clave(); g_free(conectando); conectando = NULL;
    if (v) { g_variant_unref(v); avisar(NULL, NULL); g_free(pidiendo); pidiendo = NULL; }
    else {
        char *n = g_dbus_error_get_remote_error(e);
        avisar(red, n && strstr(n, "NotSupported") ? "Esa red usa usuario y clave de empresa: todavía no la sé conectar." : n && strstr(n, "NoAgent") ? "Esa red pide clave." : "No conectó. Revisá la clave y probá de nuevo.");
        g_free(n); g_error_free(e);
    }
    g_free(red); escribiendo = FALSE; g_free(w_firma); w_firma = NULL; redes_ver();
}
static void conectar(const char *red) {
    if (ocupado) return;
    ocupado = TRUE; escribiendo = FALSE; conectando = g_strdup(red); avisar(NULL, NULL);
    g_dbus_connection_call(bus, IWD, red, IWD ".Network", "Connect", NULL, NULL, G_DBUS_CALL_FLAGS_NONE, 60000, NULL, conectado, g_strdup(red)); g_free(w_firma); w_firma = NULL; redes_ver();
}
static void mandar_clave(GtkWidget *w, gpointer e) {
    (void)w; const char *t = gtk_entry_get_text(GTK_ENTRY(e)); size_t l = strlen(t);
    if (l < 8 || l > 63) { avisar(pidiendo, "La clave del Wi-Fi tiene entre 8 y 63 letras."); GtkWidget *a = g_object_get_data(G_OBJECT(e), "aviso"); gtk_label_set_text(GTK_LABEL(a), aviso); gtk_widget_show(a); return; }
    olvidar_clave(); clave = g_strdup(t); gtk_entry_set_text(GTK_ENTRY(e), ""); conectar(pidiendo);
}
static void ver_clave(GtkEntry *e, GtkEntryIconPosition p, GdkEvent *v, gpointer x) { (void)p; (void)v; (void)x; gtk_entry_set_visibility(e, !gtk_entry_get_visibility(e)); }
static void tocar_red(GtkWidget *b, gpointer x) {
    (void)x; const char *red = g_object_get_data(G_OBJECT(b), "red"), *tipo = g_object_get_data(G_OBJECT(b), "tipo"); gboolean con = g_object_get_data(G_OBJECT(b), "conocida") != NULL, act = g_object_get_data(G_OBJECT(b), "actual") != NULL;
    if (ocupado) return;
    if (!act && (con || !strcmp(tipo, "open")) && g_strcmp0(aviso_red, red)) { g_free(pidiendo); pidiendo = NULL; conectar(red); return; }
    if (!act && !strcmp(tipo, "8021x")) { avisar(red, "Esa red usa usuario y clave de empresa: todavía no la sé conectar."); g_free(pidiendo); pidiendo = NULL; }
    else if (!g_strcmp0(pidiendo, red)) { g_free(pidiendo); pidiendo = NULL; avisar(NULL, NULL); }
    else { g_free(pidiendo); pidiendo = g_strdup(red); avisar(NULL, NULL); }
    escribiendo = FALSE; g_free(w_firma); w_firma = NULL; redes_ver();
}
static void desconectar(GtkWidget *b, gpointer x) { (void)b; (void)x; GVariant *r = llamar(est, IWD ".Station", "Disconnect", NULL); if (r) g_variant_unref(r); g_free(pidiendo); pidiendo = NULL; g_free(w_firma); w_firma = NULL; redes_ver(); }
static void olvidar(GtkWidget *b, gpointer x) { (void)x; GVariant *r = llamar(g_object_get_data(G_OBJECT(b), "conocida"), IWD ".KnownNetwork", "Forget", NULL); if (r) g_variant_unref(r); g_free(pidiendo); pidiendo = NULL; avisar(NULL, NULL); escribiendo = FALSE; g_free(w_firma); w_firma = NULL; redes_ver(); }
static void prender_wifi(GtkWidget *b, gpointer v) { (void)b; GVariant *r = llamar(disp, "org.freedesktop.DBus.Properties", "Set", g_variant_new("(ssv)", IWD ".Device", "Powered", g_variant_new_boolean(GPOINTER_TO_INT(v)))); if (r) g_variant_unref(r); g_free(w_firma); w_firma = NULL; redes_ver(); }
static gboolean pintar_senal(GtkWidget *w, cairo_t *c, gpointer n) {
    double h = gtk_widget_get_allocated_height(w); (void)w;
    for (int i = 0; i < 4; i++) { cairo_set_source_rgba(c, 1, 1, 1, i < GPOINTER_TO_INT(n) ? .95 : .28); double a = 4 + i * 3; cairo_rectangle(c, i * 5, (h + 13) / 2 - a, 3, a); cairo_fill(c); }
    return FALSE;
}
static GtkWidget *senal(int n) { GtkWidget *d = gtk_drawing_area_new(); gtk_widget_set_size_request(d, 18, 16); g_signal_connect(d, "draw", G_CALLBACK(pintar_senal), GINT_TO_POINTER(n)); return d; }
static GtkWidget *boton(const char *t, const char *c, GCallback f, gpointer d) { GtkWidget *b = clase(gtk_button_new_with_label(t), c); g_signal_connect(b, "clicked", f, d); return b; }
static gboolean al_escribir(GtkWidget *w, GdkEvent *e, gpointer x) { (void)w; (void)e; (void)x; escribiendo = TRUE; return FALSE; }

static char *red_cable(void) {                                   /* dirección de la red por cable, si hay */
    char *a[] = {"ip", "-4", "-o", "addr", "show", "up", "scope", "global", NULL}, *o = correr(a), *r = NULL;
    for (char **l = g_strsplit(o ? o : "", "\n", 0), **i = l; ; i++) { if (!*i) { g_strfreev(l); break; }
        char d[32], ip[32]; if (r || sscanf(*i, "%*s %31s inet %31[0-9.]", d, ip) != 2) continue;
        char *w = g_strdup_printf("/sys/class/net/%s/wireless", d); if (!g_file_test(w, G_FILE_TEST_EXISTS)) r = g_strdup(ip); g_free(w); }
    g_free(o); return r;
}
static void redes_ver(void) {
    if (!w_lista || escribiendo) return;                          /* no se mueve nada mientras escribe la clave */
    GVariant *t = llamar("/", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects", NULL), *objs = NULL; char *actual = NULL; GString *fir = g_string_new(NULL);
    g_free(est); g_free(disp); est = disp = NULL; gboolean prendido = FALSE, buscando = FALSE;
    if (t) {
        objs = g_variant_get_child_value(t, 0); GVariantIter it; const char *p; GVariant *o; g_variant_iter_init(&it, objs);
        while (g_variant_iter_next(&it, "{&o@a{sa{sv}}}", &p, &o)) {
            GVariant *d = g_variant_lookup_value(o, IWD ".Device", NULL), *s = g_variant_lookup_value(o, IWD ".Station", NULL);
            if (d && !disp) { disp = g_strdup(p); prendido = prop_b(o, IWD ".Device", "Powered"); }
            if (s && !est) { est = g_strdup(p); buscando = prop_b(o, IWD ".Station", "Scanning"); }
            if (d) g_variant_unref(d);
            if (s) g_variant_unref(s);
            g_variant_unref(o);
        }
    }
    GtkWidget *nueva = caja(TRUE, 0); int n = 0; char *cable = NULL;
    GVariant *lo = est ? llamar(est, IWD ".Station", "GetOrderedNetworks", NULL) : NULL, *l = lo ? g_variant_get_child_value(lo, 0) : NULL; gsize tot = l ? MIN(g_variant_n_children(l), 12) : 0;
    for (gsize i = 0; i < tot; i++) {
        const char *p; gint16 db; g_variant_get_child(l, i, "(&on)", &p, &db); GVariant *o = g_variant_lookup_value(objs, p, G_VARIANT_TYPE("a{sa{sv}}")); if (!o) continue;
        char *nom = prop_s(o, IWD ".Network", "Name"), *tipo = prop_s(o, IWD ".Network", "Type"), *con = prop_s(o, IWD ".Network", "KnownNetwork"); gboolean act = prop_b(o, IWD ".Network", "Connected");
        int s = db > -5500 ? 4 : db > -6500 ? 3 : db > -7500 ? 2 : 1; if (!nom || !nom[0]) goto sig;
        g_string_append_printf(fir, "%s|%s|%d%d%d|", p, nom, act, con != NULL, s); if (act) { g_free(actual); actual = g_strdup(nom); }
        GtkWidget *b = clase(gtk_button_new(), "sub"), *h = caja(FALSE, 9); gtk_button_set_relief(GTK_BUTTON(b), GTK_RELIEF_NONE);
        meter(h, punto(act ? acento : con ? "#ffb26b" : "rgba(255,255,255,.45)"), FALSE); meter(h, texto(nom, act ? "fuerte" : NULL), TRUE);
        if (!g_strcmp0(conectando, p)) { GtkWidget *g = gtk_spinner_new(); gtk_spinner_start(GTK_SPINNER(g)); gtk_box_pack_end(GTK_BOX(h), g, FALSE, FALSE, 0); }
        else gtk_box_pack_end(GTK_BOX(h), senal(s), FALSE, FALSE, 0);
        if (g_strcmp0(tipo, "open")) gtk_box_pack_end(GTK_BOX(h), icono("l-candado", 13), FALSE, FALSE, 0);
        gtk_container_add(GTK_CONTAINER(b), h); char *acc = g_strdup_printf("%s%s, señal %d de 4%s", nom, act ? ", conectada" : con ? ", guardada" : "", s, g_strcmp0(tipo, "open") ? ", con clave" : ", abierta"); atk_object_set_name(gtk_widget_get_accessible(b), acc); g_free(acc);
        g_object_set_data_full(G_OBJECT(b), "red", g_strdup(p), g_free); g_object_set_data_full(G_OBJECT(b), "tipo", g_strdup(tipo ? tipo : ""), g_free);
        if (con) g_object_set_data(G_OBJECT(b), "conocida", (gpointer)1);
        if (act) g_object_set_data(G_OBJECT(b), "actual", (gpointer)1);
        g_signal_connect(b, "clicked", G_CALLBACK(tocar_red), NULL); meter(nueva, ramificar(b, i + 1 == tot), FALSE); n++;
        if (!g_strcmp0(pidiendo, p) && g_strcmp0(conectando, p)) {
            GtkWidget *v = clase(caja(TRUE, 6), "abierta"), *bs = caja(FALSE, 6);
            if (!act) {
                GtkWidget *e = clase(gtk_entry_new(), "clave"), *av = texto(!g_strcmp0(aviso_red, p) ? aviso : "", "mal"); gtk_label_set_line_wrap(GTK_LABEL(av), TRUE); gtk_label_set_ellipsize(GTK_LABEL(av), PANGO_ELLIPSIZE_NONE); gtk_entry_set_visibility(GTK_ENTRY(e), FALSE); gtk_entry_set_placeholder_text(GTK_ENTRY(e), "Clave del Wi-Fi"); gtk_entry_set_max_length(GTK_ENTRY(e), 63);
                GdkPixbuf *ojo = gdk_pixbuf_new_from_file_at_size(ICO "l-ojo.png", 16, 16, NULL); if (ojo) { gtk_entry_set_icon_from_pixbuf(GTK_ENTRY(e), GTK_ENTRY_ICON_SECONDARY, ojo); g_object_unref(ojo); }
                gtk_entry_set_icon_tooltip_text(GTK_ENTRY(e), GTK_ENTRY_ICON_SECONDARY, "Mostrar la clave"); g_signal_connect(e, "icon-press", G_CALLBACK(ver_clave), NULL); g_signal_connect(e, "activate", G_CALLBACK(mandar_clave), e); g_signal_connect(e, "key-press-event", G_CALLBACK(al_escribir), NULL);
                g_object_set_data(G_OBJECT(e), "aviso", av); atk_object_set_name(gtk_widget_get_accessible(e), "Clave del Wi-Fi"); meter(v, e, FALSE); gtk_widget_set_no_show_all(av, !gtk_label_get_text(GTK_LABEL(av))[0]); meter(v, av, FALSE); meter(bs, boton("Conectar", "prim", G_CALLBACK(mandar_clave), e), FALSE);
                g_object_set_data(G_OBJECT(nueva), "foco", e);
            } else meter(bs, boton("Desconectar", "suave", G_CALLBACK(desconectar), NULL), FALSE);
            if (con) { GtkWidget *ol = boton("Olvidar", "suave", G_CALLBACK(olvidar), NULL); g_object_set_data_full(G_OBJECT(ol), "conocida", g_strdup(con), g_free); meter(bs, ol, FALSE); }
            meter(v, bs, FALSE); meter(nueva, v, FALSE);
        } else if (!g_strcmp0(aviso_red, p) && aviso) { GtkWidget *a = texto(aviso, "mal"); gtk_label_set_line_wrap(GTK_LABEL(a), TRUE); gtk_label_set_ellipsize(GTK_LABEL(a), PANGO_ELLIPSIZE_NONE); gtk_widget_set_margin_start(a, 48); meter(nueva, a, FALSE); }
    sig: g_free(nom); g_free(tipo); g_free(con); g_variant_unref(o);
    }
    if (!n) meter(nueva, texto(!t ? "El Wi-Fi todavía no arrancó." : !disp ? "Esta máquina no tiene placa de Wi-Fi, o no la reconozco." : !prendido ? "El Wi-Fi está apagado." : "Buscando redes…", "nota"), FALSE);
    if (disp) { GtkWidget *b = boton(prendido ? "Apagar el Wi-Fi" : "Prender el Wi-Fi", "suave", G_CALLBACK(prender_wifi), GINT_TO_POINTER(!prendido)); gtk_widget_set_halign(b, GTK_ALIGN_START); gtk_widget_set_margin_start(b, 48); gtk_widget_set_margin_top(b, 5); gtk_widget_set_margin_bottom(b, 6); meter(nueva, b, FALSE); }
    if (!actual) cable = red_cable();
    gtk_label_set_text(GTK_LABEL(w_red), actual ? actual : cable ? "Por cable" : disp && !prendido ? "Apagado" : "Sin conectar");
    g_string_append_printf(fir, "%d%d%d|%s|%s", disp != NULL, prendido, ocupado, pidiendo ? pidiendo : "", aviso ? aviso : ""); (void)buscando;
    if (g_strcmp0(w_firma, fir->str)) {
        g_free(w_firma); w_firma = g_strdup(fir->str); vaciar(w_lista); GtkWidget *foco = g_object_get_data(G_OBJECT(nueva), "foco"); meter(w_lista, nueva, FALSE); gtk_widget_show_all(nueva); if (foco) gtk_widget_grab_focus(foco);
    } else { g_object_ref_sink(nueva); gtk_widget_destroy(nueva); g_object_unref(nueva); }
    g_string_free(fir, TRUE); g_free(actual); g_free(cable);
    if (l) g_variant_unref(l);
    if (lo) g_variant_unref(lo);
    if (objs) g_variant_unref(objs);
    if (t) g_variant_unref(t);
}
static int vueltas;
static gboolean cada_tanto(gpointer x) {                         /* con la lista abierta: mira cada 2 s y busca redes nuevas cada 20 */
    (void)x; if (!gtk_widget_get_visible(w_lista)) return TRUE;
    if (est && !ocupado && vueltas++ % 10 == 0) g_dbus_connection_call(bus, IWD, est, IWD ".Station", "Scan", NULL, NULL, 0, 5000, NULL, NULL, NULL);
    redes_ver(); return TRUE;
}
static gboolean bajar(gpointer x) { (void)x; GtkAdjustment *a = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(rollo)); int y = 0; if (gtk_widget_translate_coordinates(w_fila_red, cuerpo, 0, 0, NULL, &y)) gtk_adjustment_set_value(a, y - 30); return FALSE; }
static void abrir_wifi(GtkWidget *b, gpointer x) {
    desplegar(b, w_lista); (void)x; vueltas = 0; gboolean v = gtk_widget_get_visible(w_lista);
    if (fila_prog && gtk_widget_get_visible(arbol) == v) desplegar(fila_prog, arbol);      /* le hace lugar a la lista de redes */
    if (v) { g_free(w_firma); w_firma = NULL; cada_tanto(NULL); g_timeout_add(60, bajar, NULL); }
}
static gboolean wifi_arrancar(gpointer x) {
    bus = g_bus_get_sync(G_BUS_TYPE_SYSTEM, NULL, NULL); if (bus) { g_dbus_connection_set_exit_on_close(bus, FALSE); registrar_agente(); }
    redes_ver(); if (x) gtk_button_clicked(GTK_BUTTON(w_fila_red));
    g_timeout_add(2000, cada_tanto, NULL); return FALSE;
}

/* ---------- pie: equipo, reiniciar y apagar ---------- */
static void pie_armar(void);
static void pie_volver(GtkWidget *w, gpointer x) { (void)w; (void)x; pie_armar(); }
static void sesion(GtkWidget *w, gpointer q) { (void)w; char *p = g_strdup_printf("%s\n", (char *)q); FILE *f = fopen("/run/octopus/sesion/pedido", "w"); if (f) { fputs(p, f); fclose(f); } g_free(p); cerrar(); }
static void confirmar(GtkWidget *w, gpointer q) {
    (void)w; gboolean a = !strcmp(q, "apagar"); vaciar(pie); GtkWidget *no = boton("No", "suave", G_CALLBACK(pie_volver), NULL);
    meter(pie, texto(a ? "¿Apagar?" : "¿Reiniciar?", "fuerte"), TRUE); GtkWidget *si = boton(a ? "Sí, apagar" : "Sí, reiniciar", "prim", G_CALLBACK(sesion), q);
    gtk_widget_set_valign(si, GTK_ALIGN_CENTER); gtk_widget_set_valign(no, GTK_ALIGN_CENTER); gtk_widget_set_size_request(no, 84, -1); meter(pie, si, FALSE); meter(pie, no, FALSE);      /* «No» queda donde estaba el botón: un doble clic no apaga */
    gtk_widget_show_all(pie); gtk_widget_grab_focus(no);
}
static GtkWidget *redondo(const char *ico, const char *nom, GCallback f, gpointer d) { GtkWidget *b = clase(gtk_button_new(), "redondo"); gtk_container_add(GTK_CONTAINER(b), icono(ico, 17)); nombre_accesible(b, nom); g_signal_connect(b, "clicked", f, d); gtk_widget_set_valign(b, GTK_ALIGN_CENTER); return b; }
static void pie_armar(void) {
    vaciar(pie); char *v = leer("/etc/octopus/version"), *m; if (v) { char *g = strstr(v, "-alpine"); if (g) *g = 0; }
    m = g_strdup_printf("Versión %s", v && v[0] ? v : "de prueba"); GtkWidget *t = caja(TRUE, 0); meter(t, texto("Mi computadora", "fuerte"), FALSE); meter(t, texto(m, "chico"), FALSE); gtk_widget_set_valign(t, GTK_ALIGN_CENTER);
    meter(pie, icono("octo-mascota", 40), FALSE); meter(pie, t, TRUE); meter(pie, redondo("l-reiniciar", "Reiniciar", G_CALLBACK(confirmar), "reiniciar"), FALSE); meter(pie, redondo("l-apagar", "Apagar", G_CALLBACK(confirmar), "apagar"), FALSE);
    g_free(v); g_free(m); gtk_widget_show_all(pie);
}

/* ---------- vidrio ---------- */
static void desenfocar(guchar *d, int an, int al, int paso, int r) {      /* tres pasadas de caja = desenfoque suave */
    guchar *b = g_malloc((gsize)MAX(an, al) * 4);
    for (int v = 0; v < 3; v++) for (int eje = 0; eje < 2; eje++) {
        int n = eje ? al : an, m = eje ? an : al, s = eje ? paso : 4, q = eje ? 4 : paso;
        for (int j = 0; j < m; j++) { guchar *p = d + j * q; int a[3] = {0};
            for (int i = -r; i <= r; i++) for (int c = 0; c < 3; c++) a[c] += p[CLAMP(i, 0, n - 1) * s + c];
            for (int i = 0; i < n; i++) for (int c = 0; c < 3; c++) { b[i * 4 + c] = (guchar)(a[c] / (2 * r + 1)); a[c] += p[MIN(i + r + 1, n - 1) * s + c] - p[MAX(i - r, 0) * s + c]; }
            for (int i = 0; i < n; i++) for (int c = 0; c < 3; c++) p[i * s + c] = b[i * 4 + c]; }
    }
    g_free(b);
}
static void guardar_foto(int an, int al, const guchar *o, int po, int np) {       /* un poco más de color y desenfocada */
    if (foto) cairo_surface_destroy(foto);
    foto = cairo_image_surface_create(CAIRO_FORMAT_RGB24, an, al); guchar *d = cairo_image_surface_get_data(foto); int p = cairo_image_surface_get_stride(foto);
    for (int y = 0; y < al; y++) { const guchar *s = o + (gsize)y * (gsize)po; for (int x = 0; x < an; x++, s += np) { guchar *q = d + y * p + x * 4; int l = (s[0] * 3 + s[1] * 6 + s[2]) / 10; for (int c = 0; c < 3; c++) q[2 - c] = (guchar)CLAMP(l + (s[c] - l) * 13 / 10, 0, 255); } }
    desenfocar(d, an, al, p, 5); cairo_surface_mark_dirty(foto);
}
static void foto_del_fondo(void) {                                /* al cambiar día/noche: el panel tapa la pantalla, así que se usa el fondo */
    char *f = g_build_filename(run, "fondo.png", NULL); int W = gtk_widget_get_allocated_width(ventana), H = gtk_widget_get_allocated_height(ventana), an = W / 4 + 1, al = (H + 60) / 4 + 1; GdkPixbuf *o = gdk_pixbuf_new_from_file(f, NULL); g_free(f);
    if (!o || an < 8 || al < 8) { if (o) g_object_unref(o); return; }
    double e = MAX((double)an / gdk_pixbuf_get_width(o), (double)al / gdk_pixbuf_get_height(o)); int w = (int)ceil(gdk_pixbuf_get_width(o) * e), h = (int)ceil(gdk_pixbuf_get_height(o) * e);
    GdkPixbuf *c = gdk_pixbuf_scale_simple(o, w, h, GDK_INTERP_BILINEAR); g_object_unref(o); if (!c) return;
    int np = gdk_pixbuf_get_n_channels(c), po = gdk_pixbuf_get_rowstride(c); guardar_foto(an, al, gdk_pixbuf_get_pixels(c) + (h - al) / 2 * po + (w - an) / 2 * np, po, np); g_object_unref(c);
}
static void sacar_foto(void) {
    char *a[] = {"grim", "-s", "0.25", "-t", "ppm", "-", NULL}, *o = NULL; int f = -1, an, al, max, k = 0; GString *g = g_string_new(NULL); char t[65536]; ssize_t n; (void)o;
    if (g_spawn_async_with_pipes(NULL, a, NULL, G_SPAWN_SEARCH_PATH | G_SPAWN_STDERR_TO_DEV_NULL, NULL, NULL, NULL, NULL, &f, NULL, NULL)) { while ((n = read(f, t, sizeof t)) > 0) g_string_append_len(g, t, n); close(f); }
    if (sscanf(g->str, "P6 %d %d %d%n", &an, &al, &max, &k) == 3 && an > 8 && al > 8 && an < 4000 && al < 4000 && g->len >= (gsize)k + 1 + (gsize)an * (gsize)al * 3) {
        guardar_foto(an, al, (guchar *)g->str + k + 1, an * 3, 3);
    }
    g_string_free(g, TRUE);
}
static void redondeado(cairo_t *c, double x, double y, double w, double h, double r) { cairo_new_sub_path(c); cairo_arc(c, x + w - r, y + r, r, -G_PI / 2, 0); cairo_arc(c, x + w - r, y + h - r, r, 0, G_PI / 2); cairo_arc(c, x + r, y + h - r, r, G_PI / 2, G_PI); cairo_arc(c, x + r, y + r, r, G_PI, 1.5 * G_PI); cairo_close_path(c); }
static gboolean pintar_vidrio(GtkWidget *w, cairo_t *c, gpointer u) {
    (void)u; double an = gtk_widget_get_allocated_width(w), al = gtk_widget_get_allocated_height(w); int x, y; gtk_widget_translate_coordinates(w, ventana, 0, 0, &x, &y);
    cairo_save(c); redondeado(c, 0, 0, an, al, 26); cairo_clip(c);
    if (foto) { cairo_save(c); cairo_translate(c, -x, -y); cairo_scale(c, 4, 4); cairo_set_source_surface(c, foto, 0, 0); cairo_pattern_set_extend(cairo_get_source(c), CAIRO_EXTEND_PAD); cairo_paint(c); cairo_restore(c); }
    else { cairo_set_source_rgb(c, .10, .13, .20); cairo_paint(c); }
    cairo_pattern_t *g = cairo_pattern_create_linear(0, 0, 0, al); double k = noche ? .30 : 0;
    cairo_pattern_add_color_stop_rgba(g, 0, .13, .11, .19, .42 + k); cairo_pattern_add_color_stop_rgba(g, 1, .06, .05, .10, .62 + k); cairo_set_source(c, g); cairo_paint(c); cairo_pattern_destroy(g); cairo_restore(c);
    redondeado(c, .5, .5, an - 1, al - 1, 25.5); g = cairo_pattern_create_linear(0, 0, an, al); cairo_pattern_add_color_stop_rgba(g, 0, 1, 1, 1, .46); cairo_pattern_add_color_stop_rgba(g, .5, 1, 1, 1, .16); cairo_pattern_add_color_stop_rgba(g, 1, 1, 1, 1, .30);
    cairo_set_source(c, g); cairo_set_line_width(c, 1); cairo_stroke(c); cairo_pattern_destroy(g); return FALSE;
}
/* los toques de más mientras abre no lo cierran (en una PC lenta, el segundo toque lo mataba antes de verse). Recién se puede cerrar un momento después de que se vio */
#define GRACIA 900000
static gint64 visto_en; static int f_pid = -1; static char *marca;
static void avisar_barra(void) { char *a[] = {"pkill", "-RTMIN+10", "-x", "waybar", NULL}; g_spawn_async(NULL, a, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL); }
static void marcar(gboolean si) { if (!marca) { char *d = g_build_filename(run, "abriendo", NULL); g_mkdir_with_parents(d, 0755); marca = g_build_filename(d, "inicio", NULL); g_free(d); } if (si) g_file_set_contents(marca, "el menú\n", -1, NULL); else if (g_unlink(marca)) return; avisar_barra(); }
static gboolean ya_se_vio(gpointer x) { (void)x; char t[48]; visto_en = g_get_monotonic_time(); int n = snprintf(t, sizeof t, "%d %lld", getpid(), (long long)visto_en); if (f_pid >= 0 && pwrite(f_pid, t, (size_t)n, 0) < 0) {} marcar(FALSE); return FALSE; }
static gboolean primer_cuadro(GtkWidget *w, cairo_t *c, gpointer x) { (void)c; (void)x; if (!visto_en) { visto_en = g_get_monotonic_time(); g_idle_add_full(G_PRIORITY_LOW, ya_se_vio, NULL, NULL); } (void)w; return FALSE; }
static gboolean clic_afuera(GtkWidget *w, GdkEventButton *e, gpointer x) {
    (void)x; int px, py; GtkAllocation a; if (!visto_en || g_get_monotonic_time() - visto_en < GRACIA) return FALSE;
    gtk_widget_get_allocation(vidrio, &a); gtk_widget_translate_coordinates(vidrio, w, 0, 0, &px, &py);
    if (e->window == gtk_widget_get_window(w) && (e->x < px || e->y < py || e->x > px + a.width || e->y > py + a.height)) cerrar();
    return FALSE;
}
static gboolean tecla(GtkWidget *w, GdkEventKey *e, gpointer x) {
    (void)w; (void)x; if (e->keyval != GDK_KEY_Escape) return FALSE;
    if (pidiendo) { g_free(pidiendo); pidiendo = NULL; escribiendo = FALSE; avisar(NULL, NULL); g_free(w_firma); w_firma = NULL; redes_ver(); }
    else if (gtk_entry_get_text(GTK_ENTRY(buscador))[0]) gtk_entry_set_text(GTK_ENTRY(buscador), "");
    else cerrar();
    return TRUE;
}
static const char *CSS =
    "@define-color placeholder_text_color rgba(255,255,255,.74); * { font-family: 'Inter Variable', 'Inter', 'DejaVu Sans', sans-serif; font-size: 14px; color: #fff; text-shadow: none; box-shadow: none; -gtk-icon-shadow: none; }"
    "window, scrolledwindow, viewport { background: transparent; border: none; } undershoot, overshoot { background: none; }"
    ".marca { font-size: 16px; font-weight: 700; } .chico { font-size: 12px; color: rgba(255,255,255,.74); } .fuerte { font-weight: 600; }"
    ".seccion { font-size: 11px; font-weight: 600; letter-spacing: 1.4px; color: rgba(255,255,255,.72); margin: 12px 0 5px 12px; }"
    "entry { background: rgba(255,255,255,.12); border: 1px solid rgba(255,255,255,.24); border-radius: 21px; min-height: 40px; padding: 0 14px; caret-color: #fff; }"
    "entry:focus { border-color: ACENTO; background: rgba(255,255,255,.17); } entry selection { background: ACENTO; color: #14101f; } entry image { margin-right: 9px; } .clave image { margin: 0 0 0 6px; }"
    ".clave { min-height: 34px; border-radius: 17px; }"
    ".fila { background: transparent; border: 1px solid transparent; border-radius: 18px; min-height: 34px; padding: 0 14px 0 13px; transition: padding 130ms ease-out; }"
    ".fila:hover, .fila:focus { background: rgba(255,255,255,.12); padding-left: 18px; padding-right: 9px; } .nombre { font-weight: 500; font-size: 15px; }"
    ".activa { background: rgba(255,255,255,.20); border-color: rgba(255,255,255,.50); }"
    ".arch { padding-top: 5px; padding-bottom: 5px; } .arch .nombre { font-size: 14px; } .aviso { margin: 7px 14px 3px 16px; }"
    ".control { min-height: 35px; padding: 0 14px; }"
    ".sub { background: transparent; border: none; border-radius: 14px; min-height: 28px; padding: 0 8px; } .sub:hover, .sub:focus { background: rgba(255,255,255,.13); }"
    ".globo { border: 1px solid rgba(255,255,255,.42); background: rgba(255,255,255,.12); border-radius: 11px; padding: 1px 9px; font-size: 12px; font-weight: 600; }"
    ".globo-lleno { background: ACENTO; color: #14101f; border-radius: 11px; padding: 2px 8px; font-size: 12px; font-weight: 700; }"
    ".red { font-size: 13px; color: rgba(255,255,255,.82); } .flecha { font-size: 14px; }"
    ".abierta { margin: 4px 4px 8px 41px; } .nota { font-size: 13px; color: rgba(255,255,255,.80); margin: 6px 12px 6px 48px; } .mal { font-size: 12px; color: #ffd2a8; }"
    ".prim { background: ACENTO; border: none; border-radius: 16px; min-height: 32px; padding: 0 14px; } .prim label { color: #14101f; font-weight: 700; font-size: 13px; } .prim:hover, .prim:focus { background: shade(ACENTO, 1.12); }"
    ".suave { background: rgba(255,255,255,.13); border: 1px solid rgba(255,255,255,.24); border-radius: 16px; min-height: 30px; padding: 0 13px; } .suave label { font-size: 13px; } .suave:hover, .suave:focus { background: rgba(255,255,255,.24); }"
    ".redondo { background: rgba(255,255,255,.11); border: 1px solid rgba(255,255,255,.20); border-radius: 19px; min-width: 36px; min-height: 36px; padding: 0; } .redondo:hover, .redondo:focus { background: rgba(255,255,255,.26); }"
    ".cerrar { background: #fff; border: none; border-radius: 15px; min-width: 30px; min-height: 30px; padding: 0; } .cerrar label { color: #17131f; font-size: 17px; font-weight: 700; } .cerrar:hover, .cerrar:focus { background: ACENTO; }"
    ".raya { background: rgba(255,255,255,.26); min-height: 1px; margin: 9px 2px; }"
    "scale { padding: 0; margin: 0; } scale trough { background: rgba(255,255,255,.24); border: none; border-radius: 4px; min-height: 6px; } scale highlight { background: ACENTO; border: none; border-radius: 4px; }"
    "scale slider { background: #fff; border: none; min-width: 18px; min-height: 18px; margin: -7px; border-radius: 9px; }"
    "switch { background: rgba(255,255,255,.26); border: none; border-radius: 13px; min-width: 46px; min-height: 26px; font-size: 0; } switch:checked { background: ACENTO; } switch slider { background: #fff; border: none; border-radius: 11px; min-width: 22px; min-height: 22px; margin: 2px; } switch image { color: transparent; }"
    "scrollbar { background: transparent; border: none; } scrollbar slider { background: rgba(255,255,255,.35); min-width: 4px; border: none; border-radius: 3px; } tooltip { background: #1b1626; border-radius: 8px; }";

static void estilo(void) {
    char **p = g_strsplit(CSS, "ACENTO", -1), *t = g_strjoinv(acento, p); GtkCssProvider *c = gtk_css_provider_new(); GError *e = NULL;
    if (!gtk_css_provider_load_from_data(c, t, -1, &e)) { g_printerr("octo-lado: %s\n", e->message); g_error_free(e); }
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(c), GTK_STYLE_PROVIDER_PRIORITY_USER); g_strfreev(p); g_free(t);
}

/* OCTO en la cabecera: la forma y la frase de lo que está pasando (función 27). octo.txt lo escribe octo-agent mientras trabaja; si no hay trabajo, manda el cerebro */
static GtkWidget *octo_caja, *octo_frase; static char *octo_era;
static gboolean octo_mirar(gpointer x) {
    (void)x; char *t = leer("/run/octopus/octo.txt"), *l = leer("/run/octopus/ia-local.txt"), *f = NULL, *fr = NULL; const char *no = "octo-";
    if (t && strchr(t, '\t')) { char **p = g_strsplit(t, "\t", 2); f = g_strdup(p[0]); fr = g_strdup(p[1]); g_strfreev(p); }
    else if (l && (g_str_has_prefix(l, "estado=cargando") || g_str_has_prefix(l, "estado=preparando"))) { f = g_strdup("piensa"); fr = g_strdup("Despertando su cerebro"); }
    else if (g_file_test("/run/octopus/aprendiendo", G_FILE_TEST_EXISTS)) { f = g_strdup("aprende"); fr = g_strdup("Aprende en un rato libre"); }
    else { long mb = sysconf(_SC_PHYS_PAGES) / 256 * (sysconf(_SC_PAGESIZE) / 4096); f = g_strdup(mb < 5000 ? "quieto-chico" : mb >= 12000 ? "quieto-grande" : "quieto"); fr = g_strdup(l && g_str_has_prefix(l, "estado=lista") ? "Piensa sin internet" : "Tu sistema con IA"); }
    for (char *c = f; *c; c++) if (!g_ascii_islower(*c) && *c != '-') { g_free(f); f = g_strdup("quieto"); break; }
    char *y = g_strconcat(f, "|", fr, NULL); if (g_strcmp0(y, octo_era)) { g_free(octo_era); octo_era = g_strdup(y); char *n = g_strconcat(no, f, NULL); vaciar(octo_caja); GtkWidget *i = icono(n, 62); nombre_accesible(i, fr); meter(octo_caja, i, FALSE); gtk_widget_show_all(octo_caja); gtk_label_set_text(GTK_LABEL(octo_frase), fr); g_free(n); }
    g_free(y); g_free(f); g_free(fr); g_free(t); g_free(l); return TRUE;
}
static void armar(void) {
    GtkWidget *todo = caja(TRUE, 0), *cab = caja(FALSE, 11), *tt = caja(TRUE, 0), *capa = gtk_fixed_new(), *x; (void)capa;
    meter(tt, texto("OCTOPUS", "marca"), FALSE); octo_frase = texto("Tu sistema con IA", "chico"); meter(tt, octo_frase, FALSE); gtk_widget_set_valign(tt, GTK_ALIGN_CENTER);
    octo_caja = caja(FALSE, 0); octo_mirar(NULL); g_timeout_add(1500, octo_mirar, NULL); meter(cab, octo_caja, FALSE); meter(cab, tt, TRUE); x = clase(gtk_button_new_with_label("‹"), "cerrar"); nombre_accesible(x, "Cerrar"); g_signal_connect(x, "clicked", G_CALLBACK(cerrar), NULL); gtk_widget_set_valign(x, GTK_ALIGN_CENTER); meter(cab, x, FALSE); meter(todo, cab, FALSE);
    buscador = gtk_entry_new(); gtk_entry_set_placeholder_text(GTK_ENTRY(buscador), "Buscar programas y archivos"); gtk_widget_set_margin_top(buscador, 13); atk_object_set_name(gtk_widget_get_accessible(buscador), "Buscar programas y archivos");
    GdkPixbuf *lu = gdk_pixbuf_new_from_file_at_size(ICO "l-buscar.png", 17, 17, NULL); if (lu) { gtk_entry_set_icon_from_pixbuf(GTK_ENTRY(buscador), GTK_ENTRY_ICON_PRIMARY, lu); gtk_entry_set_icon_activatable(GTK_ENTRY(buscador), GTK_ENTRY_ICON_PRIMARY, FALSE); g_object_unref(lu); }
    g_signal_connect(buscador, "changed", G_CALLBACK(buscar), NULL); g_signal_connect(buscador, "activate", G_CALLBACK(entrar), NULL); meter(todo, buscador, FALSE);

    GtkWidget *medio = caja(TRUE, 0); cuerpo = caja(TRUE, 1); resultados = caja(TRUE, 1); rollo = gtk_scrolled_window_new(NULL, NULL); gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(rollo), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(rollo), TRUE); meter(medio, cuerpo, FALSE); meter(medio, resultados, FALSE); gtk_container_add(GTK_CONTAINER(rollo), medio); meter(todo, rollo, TRUE);

    meter(cuerpo, texto("PRINCIPAL", "seccion"), FALSE); meter(cuerpo, clase(fila_cmd("l-ia", "OCTOPUS IA", NULL, BIN "octo-ventana ia"), "activa"), FALSE);
    int np = 0, no = 0; for (guint i = 0; i < apps->len; i++) { app_t *a = apps->pdata[i]; if (a->prog) np++; else if (!a->propia && !strstr(a->cmd, "octo-web") && strcmp(a->cmd, "pcmanfm") && strcmp(a->cmd, "foot")) no++; }
    static const char *COL[] = {NULL, "#ff9a4d", "#ff8fc7", "#5fd3f0", "#7fe0a0"}; COL[0] = acento; arbol = caja(TRUE, 0); GtkWidget *d = caja(FALSE, 9); int k = 0, tope = np > 4 ? 4 : np;
    char c[12]; snprintf(c, sizeof c, "%d", np); if (np) { meter(d, globo(c, "globo-lleno"), FALSE); }
    if (np) meter(d, flecha(TRUE), FALSE);
    x = fila("l-programas", "Mis programas", d); if (np) { GList *h = gtk_container_get_children(GTK_CONTAINER(d)); g_object_set_data(G_OBJECT(x), "flecha", g_list_last(h)->data); g_list_free(h); g_signal_connect(x, "clicked", G_CALLBACK(desplegar), arbol); }
    else g_signal_connect(x, "clicked", G_CALLBACK(al_tocar), BIN "octo-ventana programas");
    fila_prog = np ? x : NULL; meter(cuerpo, x, FALSE);
    for (guint i = 0; i < apps->len && k < tope; i++) { app_t *a = apps->pdata[i]; if (!a->prog) continue;
        GtkWidget *b = clase(gtk_button_new(), "sub"), *h = caja(FALSE, 9); meter(h, punto(COL[k % 5]), FALSE); meter(h, texto(a->nom, NULL), TRUE); gtk_container_add(GTK_CONTAINER(b), h); g_signal_connect(b, "clicked", G_CALLBACK(al_tocar), a->cmd); meter(arbol, ramificar(b, FALSE), FALSE); k++; }
    if (np) { GtkWidget *b = clase(gtk_button_new(), "sub"), *h = caja(FALSE, 9); meter(h, texto("Ver todos", "red"), TRUE); gtk_container_add(GTK_CONTAINER(b), h); g_signal_connect(b, "clicked", G_CALLBACK(al_tocar), BIN "octo-ventana programas"); meter(arbol, ramificar(b, TRUE), FALSE); meter(cuerpo, arbol, FALSE); }
    meter(cuerpo, fila_cmd("l-app", "Brazos", NULL, BIN "octo-ventana brazos"), FALSE); meter(cuerpo, fila_cmd("l-navegador", "Navegador", NULL, "/octopus/bin/octo-web"), FALSE); meter(cuerpo, fila_cmd("l-archivos", "Archivos", NULL, "pcmanfm"), FALSE); meter(cuerpo, fila_cmd("l-terminal", "Terminal", NULL, "foot"), FALSE);
    GtkWidget *otras = NULL;
    if (no) { otras = caja(TRUE, 0); GtkWidget *f = flecha(FALSE); x = fila("l-app", "Más aplicaciones", f); g_object_set_data(G_OBJECT(x), "flecha", f); g_signal_connect(x, "clicked", G_CALLBACK(desplegar), otras); meter(cuerpo, x, FALSE); int j = 0;
        for (guint i = 0; i < apps->len; i++) { app_t *a = apps->pdata[i]; if (a->prog || a->propia || strstr(a->cmd, "octo-web") || !strcmp(a->cmd, "pcmanfm") || !strcmp(a->cmd, "foot")) continue;
            GtkWidget *b = clase(gtk_button_new(), "sub"); gtk_container_add(GTK_CONTAINER(b), texto(a->nom, NULL)); g_signal_connect(b, "clicked", G_CALLBACK(al_tocar), a->cmd); meter(otras, ramificar(b, ++j == no), FALSE); }
        meter(cuerpo, otras, FALSE); }

    meter(cuerpo, texto("EQUIPO", "seccion"), FALSE); d = caja(FALSE, 9); w_red = texto("…", "red"); gtk_label_set_max_width_chars(GTK_LABEL(w_red), 17); w_flecha = flecha(FALSE); meter(d, w_red, FALSE); meter(d, w_flecha, FALSE);
    w_fila_red = fila("l-wifi", "Wi-Fi", d); g_object_set_data(G_OBJECT(w_fila_red), "flecha", w_flecha); g_signal_connect(w_fila_red, "clicked", G_CALLBACK(abrir_wifi), NULL); meter(cuerpo, w_fila_red, FALSE); w_lista = caja(TRUE, 0); meter(cuerpo, w_lista, FALSE);
    gboolean mudo = FALSE; int v = volumen(&mudo); GtkWidget *son = NULL; if (v >= 0) { son = deslizador("l-volumen", "Volumen", 0, mudo ? 0 : v, G_CALLBACK(vol_cambia)); meter(cuerpo, son, FALSE); }
    if ((v = brillo()) >= 0) meter(cuerpo, deslizador("l-brillo", "Brillo", 5, v, G_CALLBACK(brillo_cambia)), FALSE);
    if ((x = bateria())) meter(cuerpo, x, FALSE);
    x = clase(caja(FALSE, 13), "control"); GtkWidget *sw = gtk_switch_new(); gtk_switch_set_active(GTK_SWITCH(sw), noche); gtk_widget_set_valign(sw, GTK_ALIGN_CENTER); nombre_accesible(sw, "Modo noche"); g_signal_connect(sw, "state-set", G_CALLBACK(cambiar_noche), NULL);
    meter(x, icono("l-noche", 19), FALSE); meter(x, texto("Modo noche", "nombre"), TRUE); meter(x, sw, FALSE); meter(cuerpo, x, FALSE);
    meter(todo, clase(caja(FALSE, 0), "raya"), FALSE); pie = caja(FALSE, 10); gtk_widget_set_size_request(pie, -1, 42); meter(todo, pie, FALSE); pie_armar();

    gtk_widget_set_margin_start(todo, 16); gtk_widget_set_margin_end(todo, 16); gtk_widget_set_margin_top(todo, 18); gtk_widget_set_margin_bottom(todo, 14);
    vidrio = gtk_event_box_new(); gtk_event_box_set_visible_window(GTK_EVENT_BOX(vidrio), FALSE); gtk_container_add(GTK_CONTAINER(vidrio), todo); gtk_widget_set_size_request(vidrio, ANCHO, -1); g_signal_connect(vidrio, "draw", G_CALLBACK(pintar_vidrio), NULL);
    char *pos = leer("/run/octopus/barra-lugar"); gtk_widget_set_halign(vidrio, GTK_ALIGN_START); gtk_widget_set_valign(vidrio, pos && !strcmp(pos, "arriba") ? GTK_ALIGN_START : GTK_ALIGN_END); g_free(pos);
    gtk_widget_set_margin_start(vidrio, 12); gtk_widget_set_margin_top(vidrio, 12); gtk_widget_set_margin_bottom(vidrio, 12); gtk_container_add(GTK_CONTAINER(ventana), vidrio);
    gtk_widget_show_all(vidrio); gtk_widget_hide(resultados); gtk_widget_hide(w_lista); if (otras) gtk_widget_hide(otras);
    gtk_widget_grab_focus(buscador); if (son) g_object_set_data(G_OBJECT(ventana), "sonido", g_object_get_data(G_OBJECT(son), "escala"));
}
/* control chico de volumen: lo abre el parlante de la barra */
static GtkWidget *vc_num, *vc_esc, *vc_bot; static gboolean vc_mudo;
static gboolean vc_barra(gpointer x) { (void)x; char *a[] = {BIN "octo-volumen", "avisar", NULL}; g_spawn_async(NULL, a, NULL, G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL, NULL, NULL, NULL, NULL); return FALSE; }
static void vc_pinta(void) { char t[20]; int v = (int)gtk_range_get_value(GTK_RANGE(vc_esc)); if (vc_mudo) snprintf(t, sizeof t, "Mudo"); else snprintf(t, sizeof t, "%d %%", v); gtk_label_set_text(GTK_LABEL(vc_num), t); gtk_button_set_label(GTK_BUTTON(vc_bot), vc_mudo ? "Prender" : "Silenciar"); }
static void vc_cambia(GtkRange *r, gpointer x) { vol_cambia(r, x); vc_mudo = vol_v == 0; vc_pinta(); g_timeout_add(200, vc_barra, NULL); }
static void vc_silencio(GtkButton *b, gpointer x) { (void)b; (void)x; vc_mudo = !vc_mudo; char n[4]; snprintf(n, sizeof n, "%d", placa); char *a[] = {"amixer", "-q", "-c", n, "sset", control, vc_mudo ? "mute" : "unmute", NULL}; g_spawn_async(NULL, a, NULL, G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL, NULL, NULL, NULL, NULL); vc_pinta(); g_timeout_add(200, vc_barra, NULL); }
static void armar_volumen(void) {
    GtkWidget *todo = caja(TRUE, 8), *h = caja(FALSE, 12); int v = volumen(&vc_mudo);
    if (v < 0) meter(todo, texto("No encuentro la placa de sonido", "nombre"), FALSE);
    else {
        meter(h, icono("l-volumen", 19), FALSE); meter(h, texto("Volumen", "nombre"), TRUE); vc_num = texto("", "nombre"); meter(h, vc_num, FALSE); meter(todo, h, FALSE);
        vc_esc = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 100, 5); gtk_scale_set_draw_value(GTK_SCALE(vc_esc), FALSE); gtk_range_set_value(GTK_RANGE(vc_esc), v); nombre_accesible(vc_esc, "Volumen"); g_signal_connect(vc_esc, "value-changed", G_CALLBACK(vc_cambia), NULL);
        GtkWidget *f = clase(caja(FALSE, 0), "control"); meter(f, vc_esc, TRUE); meter(todo, f, FALSE); vc_bot = clase(gtk_button_new_with_label(""), "sub"); g_signal_connect(vc_bot, "clicked", G_CALLBACK(vc_silencio), NULL); meter(todo, vc_bot, FALSE); vc_pinta(); }
    gtk_widget_set_margin_start(todo, 18); gtk_widget_set_margin_end(todo, 18); gtk_widget_set_margin_top(todo, 16); gtk_widget_set_margin_bottom(todo, 12);
    vidrio = gtk_event_box_new(); gtk_event_box_set_visible_window(GTK_EVENT_BOX(vidrio), FALSE); gtk_container_add(GTK_CONTAINER(vidrio), todo); gtk_widget_set_size_request(vidrio, 270, -1); g_signal_connect(vidrio, "draw", G_CALLBACK(pintar_vidrio), NULL);
    char *pos = leer("/run/octopus/barra-lugar"); gtk_widget_set_halign(vidrio, GTK_ALIGN_END); gtk_widget_set_valign(vidrio, pos && !strcmp(pos, "arriba") ? GTK_ALIGN_START : GTK_ALIGN_END); g_free(pos);
    gtk_widget_set_margin_end(vidrio, 90); gtk_widget_set_margin_top(vidrio, 12); gtk_widget_set_margin_bottom(vidrio, 12); gtk_container_add(GTK_CONTAINER(ventana), vidrio); gtk_widget_show_all(vidrio); if (v >= 0) gtk_widget_grab_focus(vc_esc);
}
/* entrada con movimiento: solo en máquinas potentes */
static gboolean entrar_suave(GtkWidget *w, GdkFrameClock *r, gpointer x) {
    static gint64 t0; gint64 t = gdk_frame_clock_get_frame_time(r); (void)x; if (!t0) t0 = t;
    double p = MIN((t - t0) / 240000.0, 1), q = 1 - pow(1 - p, 3); gtk_widget_set_opacity(w, q); gtk_widget_set_margin_bottom(w, MAX(0, 12 - (int)lround((1 - q) * 12)));
    return p < 1;
}
static gboolean terminar(gpointer x) { (void)x; cerrar(); return FALSE; }

/* «esperar»: todo cargado (bibliotecas, letra, íconos) y escondido hasta que octo-menu avisa. Se muestra una vez, se cierra, y octo-barra deja listo otro */
static gboolean ya(gpointer x) { (void)x; gtk_main_quit(); return FALSE; }
static gboolean irse(gpointer x) { (void)x; _exit(0); return FALSE; }
static void esperar(void) {
    char *l = g_build_filename(run, "lado.listo", NULL), *t = g_strdup_printf("%d\n", getpid()); GtkWidget *w = gtk_offscreen_window_new(), *c = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(c), gtk_entry_new()); gtk_container_add(GTK_CONTAINER(c), gtk_button_new_with_label("Inicio")); gtk_container_add(GTK_CONTAINER(c), gtk_image_new_from_file(ICO "l-ia.png")); gtk_container_add(GTK_CONTAINER(c), gtk_switch_new());
    gtk_container_add(GTK_CONTAINER(w), c); gtk_widget_show_all(w); while (gtk_events_pending()) gtk_main_iteration(); gtk_widget_destroy(w);
    guint a = g_unix_signal_add(SIGUSR1, ya, NULL), b = g_unix_signal_add(SIGTERM, irse, NULL); (void)a; g_file_set_contents(l, t, -1, NULL); gtk_main(); g_source_remove(b); signal(SIGUSR1, SIG_IGN); g_free(l); g_free(t);
}
static void soltar(void) { if (f_pid >= 0 && ftruncate(f_pid, 0)) {} }

int main(int argc, char **argv) {
    run = g_strdup(g_getenv("XDG_RUNTIME_DIR") ? g_getenv("XDG_RUNTIME_DIR") : "/run/persona");
    g_setenv("GDK_BACKEND", "wayland", TRUE); g_setenv("GTK_THEME", "Adwaita:dark", TRUE); g_setenv("NO_AT_BRIDGE", "1", FALSE);
    if (argc > 1 && !strcmp(argv[1], "esperar")) { if (!gtk_init_check(&argc, &argv) || !gtk_layer_is_supported()) { pause(); return 3; } esperar(); argc = 1; }
    char *p = g_build_filename(run, "lado.pid", NULL), t[48] = "";
    int f = open(p, O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (f >= 0 && flock(f, LOCK_EX | LOCK_NB)) { ssize_t n = read(f, t, sizeof t - 1); (void)n; char *s = strchr(t, ' '); if (!(argc > 2 && !strcmp(argv[1], "buscar")) && (!s || g_get_monotonic_time() - g_ascii_strtoll(s, NULL, 10) < GRACIA)) return 0; if (atoi(t) > 1) kill(atoi(t), SIGTERM); if (argc < 3 || strcmp(argv[1], "buscar") || flock(f, LOCK_EX)) return 0; lseek(f, 0, SEEK_SET); }      /* ya estaba abierto: se cierra */
    if (f >= 0 && !ftruncate(f, 0)) { int n = snprintf(t, sizeof t, "%d", getpid()); if (write(f, t, (size_t)n) < 0) {} }
    f_pid = f; if (argc < 2) marcar(TRUE);
    sacar_foto();
    if (!gtk_init_check(&argc, &argv) || !gtk_layer_is_supported()) return 3;
    char *m = marca_noche(), *q = g_strdup("/run/octopus/acento"); noche = g_file_test(m, G_FILE_TEST_EXISTS); acento = leer(q); GdkRGBA k; if (!acento || !gdk_rgba_parse(&k, acento)) acento = g_strdup("#b79bff"); g_free(m); g_free(q);
    g_unix_signal_add(SIGTERM, terminar, NULL); ventana = gtk_window_new(GTK_WINDOW_TOPLEVEL); gtk_layer_init_for_window(GTK_WINDOW(ventana)); gtk_layer_set_namespace(GTK_WINDOW(ventana), "octo-lado"); gtk_layer_set_layer(GTK_WINDOW(ventana), GTK_LAYER_SHELL_LAYER_TOP);
    for (int i = 0; i < 4; i++) gtk_layer_set_anchor(GTK_WINDOW(ventana), i, TRUE);
    gtk_layer_set_keyboard_mode(GTK_WINDOW(ventana), GTK_LAYER_SHELL_KEYBOARD_MODE_EXCLUSIVE);
    GdkVisual *v = gdk_screen_get_rgba_visual(gdk_screen_get_default()); if (v) gtk_widget_set_visual(ventana, v);
    gtk_widget_set_app_paintable(ventana, TRUE); gtk_widget_add_events(ventana, GDK_BUTTON_PRESS_MASK); g_signal_connect(ventana, "button-press-event", G_CALLBACK(clic_afuera), NULL); g_signal_connect_after(ventana, "draw", G_CALLBACK(primer_cuadro), NULL); g_signal_connect(ventana, "key-press-event", G_CALLBACK(tecla), NULL); g_signal_connect(ventana, "destroy", G_CALLBACK(gtk_main_quit), NULL);
    q = leer("/run/octopus/potencia"); potente = !g_strcmp0(q, "alta"); vieja = !g_strcmp0(q, "liviana"); g_free(q); if (vieja) g_object_set(gtk_settings_get_default(), "gtk-enable-animations", FALSE, NULL);
    estilo(); if (argc > 1 && !strcmp(argv[1], "volumen")) { armar_volumen(); gtk_widget_show(ventana); gtk_main(); if (vol_t) vol_poner(NULL); soltar(); return 0; }
    leer_apps(); armar(); if (potente) { gtk_widget_set_opacity(vidrio, 0); gtk_widget_add_tick_callback(vidrio, entrar_suave, NULL, NULL); } gtk_widget_show(ventana);
    if (argc > 1 && !strcmp(argv[1], "sonido") && g_object_get_data(G_OBJECT(ventana), "sonido")) gtk_widget_grab_focus(g_object_get_data(G_OBJECT(ventana), "sonido"));
    int mo = open("/proc/self/mountinfo", O_RDONLY | O_CLOEXEC); if (mo >= 0) g_unix_fd_add(mo, G_IO_PRI, montajes, NULL);
    if (argc > 2 && !strcmp(argv[1], "buscar")) { gtk_entry_set_text(GTK_ENTRY(buscador), argv[2]); gtk_editable_set_position(GTK_EDITABLE(buscador), -1); }
    g_idle_add(wifi_arrancar, argc > 1 && !strcmp(argv[1], "wifi") ? (gpointer)1 : NULL); gtk_main(); olvidar_clave(); if (vol_t) vol_poner(NULL);
    soltar();
    return 0;
}
