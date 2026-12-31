/* resolver: lo que hace que octo-agent termine los trabajos (0.18). Se incluye adentro de octo-agent.c.
 *   trabajo     un pedido largo: sigue hasta terminar, se ve el avance, se frena y se retoma (también después de reiniciar)
 *   recetas     cada solución comprobada se guarda y se repite sin IA ni internet (las de fábrica: /usr/share/octopus/recetas.json)
 *   errores     cuaderno de lo que ya falló en este equipo, para no repetirlo
 *   herramientas programas en la jaula que miran el equipo y PIDEN cambios: los hace octo-linux, con permiso del dueño
 * Autor: Nicolás Bergese. */
#define MAX_RONDAS 40                    /* freno de seguridad; lo normal es cortar antes: terminó, o tres vueltas sin nada nuevo */
#define SIN_AVANCE 3
static cJSON *TR;                        /* el trabajo en curso: hechos, aprobados, pidiendo, fallos, vistos, planes, enlaces, receta… */
static cJSON *tr_lista(const char *k) { cJSON *l = cJSON_GetObjectItem(TR, k); return l ? l : cJSON_AddArrayToObject(TR, k); }
static int tr_num(const char *k) { cJSON *x = cJSON_GetObjectItem(TR, k); return x ? x->valueint : 0; }
static void tr_poner(const char *k, int v) { cJSON_DeleteItemFromObject(TR, k); cJSON_AddNumberToObject(TR, k, v); }
static void tr_vaciar(const char *k) { cJSON_DeleteItemFromObject(TR, k); cJSON_AddArrayToObject(TR, k); }
static int en_texto(const char *k, const char *v) { cJSON *x; int i = 0; cJSON_ArrayForEach(x, cJSON_GetObjectItem(TR, k)) { if (cJSON_IsString(x) && !strcmp(x->valuestring, v)) return i; i++; } return -1; }
static void agregar_txt(const char *k, const char *v, int max) { cJSON *l = tr_lista(k); if (en_texto(k, v) >= 0) return; cJSON_AddItemToArray(l, cJSON_CreateString(v)); while (cJSON_GetArraySize(l) > max) cJSON_DeleteItemFromArray(l, 0); }
static void firma(const char *acc, const char *dato, char *o, size_t n) { snprintf(o, n, "%s\t%s", acc, dato); }
static void tr_nuevo(void) { cJSON_Delete(TR); TR = cJSON_CreateObject(); }

/* ---------- frenar y retomar ---------- */
#define FRENO DIR_ESTADO "/frenar"
static int freno_puesto(void) { return !access(FRENO, F_OK); }
static int cmd_frenar(void) { mkdir("/run/octopus", 0755); mkdir(DIR_ESTADO, 0700); escribir_archivo(FRENO, "1"); printf("Freno apenas termine el paso que está haciendo (cortarlo al medio podría dejar algo a medias).\n"); return 0; }
static void ruta_trabajo(char *p, size_t n) { ruta_datos(p, n, "trabajo.json"); }
static void trabajo_fin(void) { char p[200]; ruta_trabajo(p, sizeof p); unlink(p); ruta_datos(p, sizeof p, "trabajo.txt"); unlink(p); }
static cJSON *estado_json(cJSON *plan, int paso, int intento, const char *orden, const char *resultados, const char *previos) {
    cJSON *e = cJSON_CreateObject();
    cJSON_AddItemToObject(e, "plan", cJSON_Duplicate(plan, 1));
    cJSON_AddNumberToObject(e, "paso", paso); cJSON_AddNumberToObject(e, "intento", intento);
    cJSON_AddStringToObject(e, "orden", orden); cJSON_AddStringToObject(e, "resultados", resultados);
    cJSON_AddStringToObject(e, "previos", previos); cJSON_AddStringToObject(e, "anterior", salida_prev);
    cJSON_AddItemToObject(e, "tr", TR ? cJSON_Duplicate(TR, 1) : cJSON_CreateObject());
    return e;
}
static void guardar_trabajo(cJSON *plan, int paso, int intento, const char *orden, const char *resultados, const char *previos) {
    char p[200], t[210]; ruta_trabajo(p, sizeof p); snprintf(t, sizeof t, "%s.n", p);
    cJSON *e = estado_json(plan, paso, intento, orden, resultados, previos); char *s = cJSON_PrintUnformatted(e);
    if (!escribir_archivo(t, s)) rename(t, p);                       /* entero o nada: puede cortarse la luz */
    free(s); cJSON_Delete(e); ruta_datos(p, sizeof p, "trabajo.txt"); escribir_archivo(p, orden);
}
static void emitir_avance(int ronda) {
    cJSON *d = cJSON_CreateObject(), *h; int ok = 0, cambios = 0;
    cJSON_ArrayForEach(h, cJSON_GetObjectItem(TR, "hechos")) { int o = cJSON_IsTrue(cJSON_GetObjectItem(h, "ok")); ok += o; cambios += o && cJSON_IsTrue(cJSON_GetObjectItem(h, "cambio")); }
    cJSON_AddNumberToObject(d, "ronda", ronda); cJSON_AddNumberToObject(d, "hechos", ok); cJSON_AddNumberToObject(d, "cambios", cambios); emitir("avance", d);
}
/* todo lo hecho en el trabajo, un renglón por paso: aunque el trabajo sea largo, la IA no pierde el hilo */
static void bitacora(char *o, size_t n) {
    cJSON *l = cJSON_GetObjectItem(TR, "hechos"), *h; int t = cJSON_GetArraySize(l), i = 0; size_t k = 0; o[0] = 0;
    cJSON_ArrayForEach(h, l) if (i++ >= t - 30 && k < n) k += (size_t)snprintf(o + k, n - k, "- %s %s: %.160s\n", cJSON_IsTrue(cJSON_GetObjectItem(h, "ok")) ? "BIEN " : "FALLÓ", campo(h, "accion"), campo(h, "dato"));
}

/* ---------- ¿es el mismo equipo? (las recetas y los errores dependen del hardware) ---------- */
static int cmp_txt(const void *a, const void *b) { return strcmp((const char *)a, (const char *)b); }
static const char *equipo_id(void) {
    static char id[13]; if (id[0]) return id;
    static char l[256][20]; int n = 0; char t[6000] = "", h[65]; DIR *d = opendir("/sys/bus/pci/devices"); struct dirent *e;
    while (d && (e = readdir(d)) && n < 256) {
        char p[300], *v, *x; if (e->d_name[0] == '.') continue;
        snprintf(p, sizeof p, "/sys/bus/pci/devices/%s/vendor", e->d_name); v = leer_archivo(p, 10); snprintf(p, sizeof p, "/sys/bus/pci/devices/%s/device", e->d_name); x = leer_archivo(p, 10);
        if (v && x) snprintf(l[n++], 20, "%.6s:%.6s", v, x);
        free(v); free(x);
    }
    if (d) closedir(d);
    qsort(l, (size_t)n, 20, cmp_txt); char *m = leer_archivo("/sys/class/dmi/id/product_name", 80); size_t k = (size_t)snprintf(t, sizeof t, "%s", m ? m : ""); free(m);
    for (int i = 0; i < n && k < sizeof t; i++) k += (size_t)snprintf(t + k, sizeof t - k, "|%s", l[i]);
    sha256_hex(t, strlen(t), h); snprintf(id, sizeof id, "%.12s", h); return id;
}

/* ---------- recetas ---------- */
/* clave de un pedido: sus palabras con peso, sin acentos, recortadas y ordenadas ("instalame la impresora" = "instalá impresora") */
static void sin_acentos(const char *t, char *o, size_t n) {
    size_t k = 0;
    for (const unsigned char *c = (const unsigned char *)t; *c && k + 1 < n; c++) {
        if (*c == 0xC3 && c[1]) { static const char *D = "\xA1" "a\xA9" "e\xAD" "i\xB3" "o\xBA" "u\xBC" "u\xB1" "n\x81" "a\x89" "e\x8D" "i\x93" "o\x9A" "u\x91" "n"; const char *q = D; c++; while (*q && (unsigned char)*q != *c) q += 2; o[k++] = *q ? q[1] : ' '; }
        else o[k++] = (char)(*c < 0x80 ? tolower(*c) : ' ');
    }
    o[k] = 0;
}
static void clave_orden(const char *orden, char *o, size_t n) {
    static const char *SOBRA[] = {"el", "la", "los", "las", "un", "una", "unos", "unas", "de", "del", "a", "al", "en", "y", "o", "me", "mi", "mis", "te", "se", "lo", "le", "que", "por", "para", "con", "es", "esta", "este", "eso", "esto",
        "favor", "porfa", "porfavor", "che", "dale", "hola", "octopus", "octo", "quiero", "necesito", "podes", "podrias", "puedes", "queres", "computadora", "compu", "maquina", "notebook", "pc", "ya", "ahora", "bien", "hace", "hacer", NULL};
    char t[1000], w[24][24]; int k = 0; char *sv; sin_acentos(orden, t, sizeof t); for (char *c = t; *c; c++) if (!isalnum((unsigned char)*c) && *c != '%') *c = ' ';
    for (char *x = strtok_r(t, " ", &sv); x && k < 24; x = strtok_r(NULL, " ", &sv)) {
        int sobra = 0; for (int i = 0; SOBRA[i]; i++) sobra |= !strcmp(x, SOBRA[i]);
        if (sobra) continue;
        snprintf(w[k], 24, "%.6s", x); int rep = 0; for (int i = 0; i < k; i++) rep |= !strcmp(w[i], w[k]); if (!rep) k++;
    }
    qsort(w, (size_t)k, 24, cmp_txt); size_t l = 0; o[0] = 0; for (int i = 0; i < k && l < n; i++) l += (size_t)snprintf(o + l, n - l, "%s%s", i ? " " : "", w[i]);
}
static void dir_recetas(char *p, size_t n) { ruta_datos(p, n, "recetas"); }
static cJSON *leer_json(const char *p) { char *s = leer_archivo(p, 1 << 20); cJSON *j = s ? cJSON_Parse(s) : NULL; free(s); return j; }
static cJSON *receta_para(const char *orden) {                      /* primero las propias, comprobadas en ESTE equipo; después las de fábrica */
    char c[600], h[65], d[200], p[300]; clave_orden(orden, c, sizeof c); if (!c[0]) return NULL;
    sha256_hex(c, strlen(c), h); dir_recetas(d, sizeof d); snprintf(p, sizeof p, "%s/%.16s.json", d, h);
    cJSON *r = leer_json(p); if (r && !strcmp(campo(r, "clave"), c) && !strcmp(campo(r, "equipo"), equipo_id())) return r;
    cJSON_Delete(r);
    const char *e = getenv("OCTO_RECETAS"); cJSON *b = leer_json(e && e[0] ? e : "/usr/share/octopus/recetas.json"), *x; char t[1000]; sin_acentos(orden, t, sizeof t);
    cJSON_ArrayForEach(x, b) if (hay(campo(x, "si"), t) && !(campo(x, "si_no")[0] && hay(campo(x, "si_no"), t))) { r = cJSON_Duplicate(x, 1); cJSON_Delete(b); return r; }
    cJSON_Delete(b); return NULL;
}
static void receta_aprender(const char *orden) { if (en_privado()) return;                    /* los cambios que salieron bien y se comprobaron, más el último vistazo */
    cJSON *l = cJSON_GetObjectItem(TR, "hechos"), *h, *ps = cJSON_CreateArray(), *mira = NULL; int cambios = 0;
    cJSON_ArrayForEach(h, l) {
        if (!cJSON_IsTrue(cJSON_GetObjectItem(h, "ok"))) continue;
        const char *a = campo(h, "accion"); int c = !strcmp(a, "linux_cambiar"); if (!c) { if (!strcmp(a, "linux_ver")) mira = h; continue; }
        cJSON *y; int rep = 0; cJSON_ArrayForEach(y, ps) rep |= !strcmp(campo(y, "dato"), campo(h, "dato"));
        mira = NULL; if (rep || cambios >= 12) continue;
        cJSON *o = cJSON_CreateObject(); cJSON_AddStringToObject(o, "accion", a); cJSON_AddStringToObject(o, "dato", campo(h, "dato")); cJSON_AddItemToArray(ps, o); cambios++;
    }
    if (!cambios) { cJSON_Delete(ps); return; }
    if (mira) { cJSON *o = cJSON_CreateObject(); cJSON_AddStringToObject(o, "accion", "linux_ver"); cJSON_AddStringToObject(o, "dato", campo(mira, "dato")); cJSON_AddItemToArray(ps, o); }
    char c[600], hh[65], d[200], p[300], f[32]; clave_orden(orden, c, sizeof c); if (!c[0]) { cJSON_Delete(ps); return; }
    sha256_hex(c, strlen(c), hh); dir_recetas(d, sizeof d); mkdir(d, 0700); snprintf(p, sizeof p, "%s/%.16s.json", d, hh); cJSON *v = leer_json(p); int veces = v ? cJSON_GetObjectItem(v, "veces") ? cJSON_GetObjectItem(v, "veces")->valueint : 0 : 0; cJSON_Delete(v);
    cJSON *r = cJSON_CreateObject(); recorte(r, "orden", orden, 400); cJSON_AddStringToObject(r, "clave", c); cJSON_AddItemToObject(r, "pasos", ps); cJSON_AddStringToObject(r, "equipo", equipo_id());
    ahora(f, sizeof f, "%Y-%m-%d %H:%M"); cJSON_AddStringToObject(r, "fecha", f); cJSON_AddNumberToObject(r, "veces", veces + 1);
    char *t = cJSON_Print(r); if (!escribir_archivo(p, t)) { auditar("receta_guardada", orden); if (!veces) emitir("aprendio", NULL); } free(t); cJSON_Delete(r);
}
/* lo que sirvió en otro equipo no se repite a ciegas: se le cuenta a la IA como pista */
static void recetas_pistas(const char *orden, char *o, size_t n) {
    char d[200], p[500]; dir_recetas(d, sizeof d); DIR *x = opendir(d); struct dirent *e; pal_t q, w; size_t l = 0; int c = 0; palabras(orden, &q); o[0] = 0;
    while (x && (e = readdir(x)) && c < 4) {
        if (e->d_name[0] == '.') continue;
        snprintf(p, sizeof p, "%s/%s", d, e->d_name); cJSON *r = leer_json(p); if (!r) continue; palabras(campo(r, "orden"), &w);
        char *t = en_comun(&q, &w) ? cJSON_PrintUnformatted(cJSON_GetObjectItem(r, "pasos")) : NULL;
        if (t && l + strlen(t) + 300 < n) { l += (size_t)snprintf(o + l, n - l, "- «%.200s» (%s) → %s\n", campo(r, "orden"), strcmp(campo(r, "equipo"), equipo_id()) ? "en otro equipo" : "en este equipo", t); c++; }
        free(t); cJSON_Delete(r);
    }
    if (x) closedir(x);
}
static int cmd_recetas(const char *olvidar) {
    char d[200], p[500]; dir_recetas(d, sizeof d); struct dirent **l; int n = scandir(d, &l, NULL, alphasort), k = 0, hecho = 0;
    for (int i = 0; i < n; i++) {
        snprintf(p, sizeof p, "%s/%s", d, l[i]->d_name); cJSON *r = l[i]->d_name[0] != '.' ? leer_json(p) : NULL; free(l[i]); if (!r) continue;
        k++; if (olvidar) { if (atoi(olvidar) == k || !strcmp(olvidar, "todas")) { unlink(p); hecho++; printf("Olvidé: %s\n", campo(r, "orden")); } cJSON_Delete(r); continue; }
        if (k == 1) printf("Lo que ya sé hacer solo, sin IA ni internet (lo aprendí resolviéndolo acá):\n");
        cJSON *x; printf("%d. «%s»%s\n", k, campo(r, "orden"), strcmp(campo(r, "equipo"), equipo_id()) ? " (de otro equipo: la uso como pista)" : ""); cJSON_ArrayForEach(x, cJSON_GetObjectItem(r, "pasos")) printf("     %s\n", campo(x, "dato")); cJSON_Delete(r);
    }
    if (n >= 0) free(l);
    if (olvidar) { if (!hecho) printf("No tengo esa receta. Mirá los números con: recetas\n"); return !hecho; }
    if (k) printf("Para borrar una: olvidar receta N\n"); else printf("Todavía no aprendí ninguna. Cada vez que resuelvo algo y lo compruebo, la guardo.\n");
    const char *e = getenv("OCTO_RECETAS"); cJSON *b = leer_json(e && e[0] ? e : "/usr/share/octopus/recetas.json"), *x; int f = 0;
    cJSON_ArrayForEach(x, b) printf("%s%s", f++ ? " · " : "De fábrica: ", campo(x, "nombre"));
    if (f) printf("\n");
    cJSON_Delete(b); return 0;
}

/* ---------- cuaderno de errores ---------- */
#define ERRORES "errores.jsonl"
static cJSON *errores_leer(void) {
    char p[200], *t, *l, *g = NULL; cJSON *a = cJSON_CreateArray(); ruta_datos(p, sizeof p, ERRORES); t = leer_archivo(p, 1 << 20);
    for (l = t ? strtok_r(t, "\n", &g) : NULL; l; l = strtok_r(NULL, "\n", &g)) { cJSON *e = cJSON_Parse(l); if (cJSON_IsObject(e)) cJSON_AddItemToArray(a, e); else cJSON_Delete(e); }
    free(t); return a;
}
static void errores_guardar(cJSON *a) {
    char p[200], q[210]; ruta_datos(p, sizeof p, ERRORES); snprintf(q, sizeof q, "%s.n", p); FILE *f = fopen(q, "w"); cJSON *e; if (!f) return;
    cJSON_ArrayForEach(e, a) { char *t = cJSON_PrintUnformatted(e); if (t) fprintf(f, "%s\n", t); free(t); }
    if (!fclose(f)) rename(q, p);
}
static void error_anotar(const char *orden, const char *acc, const char *dato, const char *que) {
    cJSON *a = errores_leer(), *e, *hallado = NULL; char f[32]; ahora(f, sizeof f, "%Y-%m-%d %H:%M");
    cJSON_ArrayForEach(e, a) if (!strcmp(campo(e, "accion"), acc) && !strcmp(campo(e, "dato"), dato) && !strcmp(campo(e, "equipo"), equipo_id())) hallado = e;
    int v = hallado && cJSON_GetObjectItem(hallado, "veces") ? cJSON_GetObjectItem(hallado, "veces")->valueint : 0;
    if (hallado) cJSON_Delete(cJSON_DetachItemViaPointer(a, hallado));
    e = cJSON_CreateObject(); recorte(e, "orden", orden, 300); cJSON_AddStringToObject(e, "accion", acc); recorte(e, "dato", dato, 300);
    char t[400]; snprintf(t, sizeof t, "%.390s", que); for (char *c = t; *c; c++) if (*c == '\n') *c = ' ';
    recorte(e, "error", t, 300); cJSON_AddStringToObject(e, "equipo", equipo_id()); cJSON_AddNumberToObject(e, "veces", v + 1); cJSON_AddStringToObject(e, "fecha", f);
    cJSON_AddItemToArray(a, e); while (cJSON_GetArraySize(a) > 200) cJSON_DeleteItemFromArray(a, 0);
    errores_guardar(a); cJSON_Delete(a);
}
static void error_resuelto(const char *acc, const char *dato) {     /* anduvo: deja de ser un error */
    cJSON *a = errores_leer(); int c = 0;
    for (int i = cJSON_GetArraySize(a) - 1; i >= 0; i--) { cJSON *e = cJSON_GetArrayItem(a, i); if (!strcmp(campo(e, "accion"), acc) && !strcmp(campo(e, "dato"), dato) && !strcmp(campo(e, "equipo"), equipo_id())) { cJSON_DeleteItemFromArray(a, i); c++; } }
    if (c) errores_guardar(a);
    cJSON_Delete(a);
}
static void errores_con_solucion(const char *orden) {               /* el trabajo terminó bien: al lado de cada error queda lo que lo arregló */
    cJSON *a = errores_leer(), *e, *h; char s[600] = ""; size_t l = 0; int c = 0;
    cJSON_ArrayForEach(h, cJSON_GetObjectItem(TR, "hechos")) if (cJSON_IsTrue(cJSON_GetObjectItem(h, "ok")) && cJSON_IsTrue(cJSON_GetObjectItem(h, "cambio")) && l < sizeof s) l += (size_t)snprintf(s + l, sizeof s - l, "%s%s", l ? " · " : "", campo(h, "dato"));
    char o4[301]; snprintf(o4, sizeof o4, "%.300s", orden);
    if (s[0]) cJSON_ArrayForEach(e, a) if (!strncmp(campo(e, "orden"), o4, strlen(campo(e, "orden"))) && campo(e, "orden")[0] && !cJSON_GetObjectItem(e, "solucion")) { recorte(e, "solucion", s, 400); c++; }
    if (c) errores_guardar(a);
    cJSON_Delete(a);
}
static void errores_texto(const char *orden, char *o, size_t n) {   /* para el planificador: lo de este equipo que se parece a lo que piden, y lo último */
    cJSON *a = errores_leer(), *e; pal_t q, w; palabras(orden, &q); int t = cJSON_GetArraySize(a), c = 0; size_t l = 0; o[0] = 0;
    for (int v = 0; v < 2; v++) for (int i = t - 1; i >= 0 && c < 8; i--) {
        e = cJSON_GetArrayItem(a, i); if (strcmp(campo(e, "equipo"), equipo_id())) continue;
        palabras(campo(e, "orden"), &w); int par = en_comun(&q, &w) > 0; if (v ? par || i < t - 3 : !par) continue;
        if (l < n) l += (size_t)snprintf(o + l, n - l, "- %s «%.150s»: %.200s%s%.200s\n", campo(e, "accion"), campo(e, "dato"), campo(e, "error"), campo(e, "solucion")[0] ? " → se arregló con: " : "", campo(e, "solucion"));
        c++;
    }
    cJSON_Delete(a);
}
static int cmd_errores(int olvidar) {
    char p[200]; ruta_datos(p, sizeof p, ERRORES);
    if (olvidar) { unlink(p); printf("Listo: cuaderno de errores en blanco.\n"); return 0; }
    cJSON *a = errores_leer(); int t = cJSON_GetArraySize(a);
    if (!t) printf("El cuaderno de errores está vacío.\n"); else printf("Lo que ya falló (no lo repito sin un motivo nuevo):\n");
    for (int i = t - 1; i >= 0 && i >= t - 15; i--) { cJSON *e = cJSON_GetArrayItem(a, i), *v = cJSON_GetObjectItem(e, "veces");
        printf("- %s · %s%s\n    %.200s%s%s\n", campo(e, "fecha"), campo(e, "dato")[0] ? campo(e, "dato") : campo(e, "accion"), v && v->valueint > 1 ? " (varias veces)" : "", campo(e, "error"), campo(e, "solucion")[0] ? "\n    Se arregló con: " : "", campo(e, "solucion")); }
    cJSON_Delete(a); return 0;
}

/* ---------- internet: lo leído son datos ---------- */
static int es_web(const char *acc) { return !strcmp(acc, "buscar_web") || !strcmp(acc, "leer_web"); }
static void web_enlaces(void) {                                     /* solo se puede leer lo que salió de una búsqueda, de una página leída o del dueño */
    char *b = leer_archivo("/run/octopus/web-links.txt", 200000), *sv; tr_vaciar("enlaces_n");
    for (char *l = b ? strtok_r(b, "\n", &sv) : NULL; l; l = strtok_r(NULL, "\n", &sv)) { char *t = strchr(l, '\t'); if (!t || strlen(t + 1) > 900) continue; agregar_txt("enlaces", t + 1, 200); cJSON_AddItemToArray(tr_lista("enlaces_n"), cJSON_CreateString(t + 1)); }
    free(b);
}
/* "3 | qué busco" o "https://… | qué busco" → dirección completa. 0 si se puede leer. */
static int web_direccion(const char *orden, char *dato, size_t n, char *mal, size_t nm) {
    char u[1000], que[400] = ""; const char *s = strchr(dato, '|'); snprintf(u, sizeof u, "%.*s", (int)(s ? s - dato : (long)strlen(dato)), dato); recortar(u, " \t\"<>[]"); if (s) { snprintf(que, sizeof que, "%s", s + 1); recortar(que, " \t"); }
    if (u[0] && strspn(u, "0123456789") == strlen(u)) { const char *x = cJSON_GetStringValue(cJSON_GetArrayItem(cJSON_GetObjectItem(TR, "enlaces_n"), atoi(u) - 1)); if (!x) { snprintf(mal, nm, "no hay un enlace %s en lo último que busqué", u); return -1; } snprintf(u, sizeof u, "%s", x); }
    else if (en_texto("enlaces", u) < 0) {
        const char *sin = strstr(u, "://") ? strstr(u, "://") + 3 : u;
        if (strlen(sin) < 4 || !strcasestr(orden, sin)) { snprintf(mal, nm, "esa dirección no salió de una búsqueda ni la escribió el dueño: buscá primero con buscar_web y elegí un enlace por su número"); return -1; }
    }
    snprintf(dato, n, "%s | %s", u, que[0] ? que : orden); return 0;
}
static void como_datos(char *t) { for (char *p; (p = strstr(t, "<<<")) || (p = strstr(t, ">>>")); ) memset(p, '-', 3); }     /* que una página no cierre la marca */

/* ---------- herramientas para el sistema: el programa pide, octo-linux hace ---------- */
static const char *SIS_HERR =
    "\nEsta vez NO es un programa de cuentas: es una HERRAMIENTA PARA EL SISTEMA. Mira esta computadora y la arregla, siempre a través de OCTOPUS:\n"
    "- import octo_sistema as s   (además de octo_ar si necesitás casilleros; si no hay datos que pedir, 'campos' vacío).\n"
    "- s.ver(\"COMANDO\") devuelve el texto de un comando que solo mira. s.cambiar(\"COMANDO\", \"por qué, en criollo\") pide UN cambio: el dueño lo aprueba, OCTOPUS guarda un punto de retorno, lo hace y lo comprueba; "
    "devuelve True si quedó hecho y False si no (s.salida tiene el detalle). Solo valen los comandos de la lista de abajo, sin shell.\n"
    "- El programa se vuelve a correr desde el principio después de cada pedido: tiene que ser determinista (sin azar, sin hora, sin archivos temporales que cambien el camino).\n"
    "- Mirá antes de cambiar y volvé a mirar después: imprimí al final qué encontró, qué hizo y cómo quedó. Si no hace falta cambiar nada, no pidas ningún cambio.\n"
    "- s.prueba es True mientras se prueba: ahí s.ver mira de verdad, y s.cambiar no hace nada y devuelve True. No des por roto lo que no cambió por estar probando: si s.prueba, imprimí qué cambiarías.\n"
    "- No uses subprocess, os.system, open() sobre el sistema ni socket: la jaula no los deja.\nComandos:\n";
#define PIDE "\x1eOCTO_PIDE "
#define HERR DIR_ESTADO "/herramienta.json"
static int es_sistema(const char *cod) { return cod && (capacidades_de(cod, NULL, 0) & CAP_SISTEMA); }
static int programa_sistema(const char *nom) { char *c = biblioteca_existe(nom) ? programa_guardado(nom) : NULL; int s = es_sistema(c); free(c); return s; }
static cJSON *pedido_de(char *out) {                                /* corta de la salida el pedido que dejó el programa */
    char *p = strstr(out, PIDE); if (!p) return NULL;
    char *f = strchr(p, '\n'); if (f) *f = 0;
    cJSON *j = cJSON_Parse(p + strlen(PIDE)); *p = 0; return j;
}
static void responder_a(cJSON *resp, cJSON *ped, int ok, const char *txt) {
    cJSON *r = cJSON_CreateObject(); cJSON_AddStringToObject(r, "tipo", campo(ped, "tipo")); cJSON_AddStringToObject(r, "cmd", campo(ped, "cmd")); cJSON_AddBoolToObject(r, "ok", ok); cJSON_AddStringToObject(r, "txt", txt); cJSON_AddItemToArray(resp, r);
}
/* prueba en la jaula (nada cambia): mira de verdad, los cambios se contestan solos */
static int probar_codigo(const char *ej, const char *cod, char *out, size_t n) {
    if (!es_sistema(cod)) return ejecutar_con("probar_python", ej, cod, out, n);
    cJSON *resp = cJSON_CreateArray(); int rc = 0; char hechos[1500] = "";
    for (int v = 0; v < 40; v++) {
        char *r = cJSON_PrintUnformatted(resp); respuestas_sistema(r, 1); rc = ejecutar_con("probar_python", ej, cod, out, n); respuestas_sistema(NULL, 0); free(r);
        cJSON *p = pedido_de(out); if (!p) break;
        char t[6000]; const char *c = campo(p, "cmd");
        if (!strcmp(campo(p, "tipo"), "ver")) { int m = ejecutar("linux_ver", c, t, sizeof t); responder_a(resp, p, !m, t); }
        else { int m = chequeo_previo("linux_cambiar", c, NULL, t, sizeof t); if (m) { snprintf(out, n, "s.cambiar(\"%.200s\") no se puede: %.500s", c, t); cJSON_Delete(p); rc = 1; break; }
               size_t l = strlen(hechos); snprintf(hechos + l, sizeof hechos - l, "\n[pediría: %.200s — %.200s]", c, campo(p, "motivo")); responder_a(resp, p, 1, "(prueba: no se hizo)"); }
        cJSON_Delete(p); if (v == 39) { snprintf(out, n, "hizo demasiados pedidos: ¿da vueltas en círculo?"); rc = 1; }
    }
    size_t l = strlen(out); snprintf(out + l, n - l, "%s", hechos); cJSON_Delete(resp); return rc;
}
/* usar de verdad: cada cambio se pregunta. Devuelve 2 si queda esperando; si no, 0/1 con la salida final en out */
static int herramienta(const char *nom, const char *entrada, cJSON *resp, int trabajo, char *out, size_t n) {
    char *dato = NULL; if (asprintf(&dato, "%s: %s", nom, entrada) < 0) return 1;
    for (int v = 0; v < 60; v++) {
        char *r = cJSON_PrintUnformatted(resp); respuestas_sistema(r, 0); int rc = ejecutar("correr_tentaculo", dato, out, n); respuestas_sistema(NULL, 0); free(r);
        cJSON *p = pedido_de(out); if (!p) { cJSON_Delete(resp); free(dato); return rc ? 1 : 0; }
        const char *c = campo(p, "cmd"); char t[6000];
        if (!strcmp(campo(p, "tipo"), "ver")) { char f[200]; snprintf(f, sizeof f, "«%s» mira: %.120s", nom, c); fase(f); int m = ejecutar("linux_ver", c, t, sizeof t); responder_a(resp, p, !m, t); cJSON_Delete(p); continue; }
        if (chequeo_previo("linux_cambiar", c, NULL, t, sizeof t)) { responder_a(resp, p, 0, t); cJSON_Delete(p); continue; }
        mkdir("/run/octopus", 0755); mkdir(DIR_ESTADO, 0700); cJSON *e = cJSON_CreateObject();
        cJSON_AddStringToObject(e, "nombre", nom); cJSON_AddStringToObject(e, "entrada", entrada); cJSON_AddItemToObject(e, "resp", resp); cJSON_AddItemToObject(e, "pedido", p); cJSON_AddBoolToObject(e, "trabajo", trabajo);
        char *s = cJSON_PrintUnformatted(e); escribir_archivo(HERR, s); free(s);
        FILE *pf = fopen(DIR_ESTADO "/pedido.txt", "w"); if (pf) { fprintf(pf, "titulo=%s quiere cambiar algo\ndato=%s\ndetalle=%s %s\ncerebro=programa\n", nom, c, campo(p, "motivo"), t); fclose(pf); }
        char d[300]; snprintf(d, sizeof d, "herramienta %s: %.200s", nom, c); auditar("pide_permiso", d);
        pregunta("«%s» quiere hacer un cambio:\n  %s\nPara qué: %s\n%s%s¿Lo hago? (si/no)\n", nom, c, campo(p, "motivo")[0] ? campo(p, "motivo") : "no lo dice", t, t[0] ? "\n" : "");
        cJSON_Delete(e); free(dato); return 2;
    }
    snprintf(out, n, "La herramienta hizo demasiados pedidos y la frené."); cJSON_Delete(resp); free(dato); return 1;
}
static int trabajo_seguir_con(const char *acc, const char *dato, int rc, const char *out);
static int continuar_herramienta(int si) {
    cJSON *e = leer_json(HERR); if (!e) return 1;
    unlink(HERR); unlink(DIR_ESTADO "/pedido.txt");
    cJSON *resp = cJSON_DetachItemFromObject(e, "resp"), *p = cJSON_GetObjectItem(e, "pedido"); char t[6000], nom[40], ent[8000], out[12000]; int tj = cJSON_IsTrue(cJSON_GetObjectItem(e, "trabajo"));
    snprintf(nom, sizeof nom, "%s", campo(e, "nombre")); snprintf(ent, sizeof ent, "%s", campo(e, "entrada"));
    if (si) { char f[200]; snprintf(f, sizeof f, "Haciendo el cambio: %.120s…", campo(p, "cmd")); fase(f); int m = ejecutar("linux_cambiar", campo(p, "cmd"), t, sizeof t); responder_a(resp, p, !m, t); auditar("accion", campo(p, "cmd")); emitir_txt("texto", t); }
    else responder_a(resp, p, 0, "el dueño no dio permiso");
    cJSON_Delete(e); int rc = herramienta(nom, ent, resp, tj, out, sizeof out); if (rc == 2) return 2;
    size_t l = strlen(out); while (l && out[l - 1] == '\n') out[--l] = 0;
    if (tj) return trabajo_seguir_con("correr_tentaculo", nom, rc, out);
    printf("%s\n", out); return rc;
}
