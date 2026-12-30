/* charla: que las conversaciones largas sobre programas se entiendan, y que un programa pueda sumar bibliotecas de PyPI (0.18). Va adentro de octo-agent.c.
 *   charla_para        lo último que se habló + lo viejo que tiene que ver con el pedido (la charla entera queda guardada)
 *   programa actual    «agregale descuento», «el total está mal»: es el programa del que se viene hablando
 *   historia y última  cada programa recuerda lo que se le fue pidiendo y con qué se usó por última vez
 * Autor: Nicolás Bergese. */
static void charla_para(const char *orden, char *o, size_t n) {
    char p[300]; ruta_datos(p, sizeof p, "charla_ia.txt"); o[0] = 0; char *t = leer_archivo(p, 128 * 1024), *e[1200], *sv; int k = 0; if (!t) return;
    for (char *l = strtok_r(t, "\n", &sv); l && k < 1200; l = strtok_r(NULL, "\n", &sv)) e[k++] = l;      /* dos renglones por vuelta: Dueño / OCTOPUS */
    int fin = k & ~1, desde = fin > 16 ? fin - 16 : 0; pal_t q, w; palabras(orden, &q); size_t l = 0;
    int mejor[4] = {-1, -1, -1, -1}, pt[4] = {0};
    for (int i = 0; i < desde; i += 2) { palabras(e[i], &w); int c = en_comun(&q, &w); for (int m = 0; m < 4; m++) if (c >= 2 && c >= pt[m]) { for (int z = 3; z > m; z--) { mejor[z] = mejor[z - 1]; pt[z] = pt[z - 1]; } mejor[m] = i; pt[m] = c; break; } }
    int viejo = 0; for (int i = 0; i < desde; i += 2) for (int m = 0; m < 4; m++) if (mejor[m] == i && l + 900 < n) l += (size_t)snprintf(o + l, n - l, "%s%.350s\n%.450s\n", viejo++ ? "" : "(de antes, por si viene al caso)\n", e[i], e[i + 1]);
    if (viejo && l < n) l += (size_t)snprintf(o + l, n - l, "(lo último)\n");
    while (desde < fin) { size_t s = 0; for (int i = desde; i < fin; i++) s += strlen(e[i]) + 1; if (l + s + 1 < n) break; desde += 2; }      /* lo más nuevo entra siempre */
    for (int i = desde; i < fin; i++) l += (size_t)snprintf(o + l, n - l, "%s\n", e[i]);
    free(t);
}
/* ---------- el programa del que se viene hablando ---------- */
static void programa_actual_poner(const char *nom) { char p[200]; ruta_datos(p, sizeof p, "programa_actual.txt"); escribir_archivo(p, nom); }
static int programa_actual(char *o, size_t n) { char p[200]; struct stat st; ruta_datos(p, sizeof p, "programa_actual.txt"); char *s = !stat(p, &st) && time(0) - st.st_mtime < 7 * 86400 ? leer_archivo(p, 40) : NULL; snprintf(o, n, "%s", s ? s : ""); free(s); o[strcspn(o, "\n")] = 0; return o[0] && biblioteca_existe(o); }
static int habla_del_programa(const char *tl, char *nom, size_t n) {
    char t[1000]; if (!programa_actual(nom, n)) return 0;
    sin_acentos(tl, t, sizeof t); size_t l = strlen(t); if (l && t[l - 1] == '?') return 0;                     /* una pregunta no cambia nada */
    if (hay("(^|[^a-z])(barra|fondo|escritorio|reloj|wifi|wi-fi|volumen|brillo|sonido|impresora|bluetooth|paquete|driver|octopus|pendrive|compu|computadora|notebook|red)([^a-z]|$)", t)) return 0;      /* eso es del equipo */
    return hay("^(y |ahora |bueno |no,? |ok,? |dale,? |tambien |che,? )*(agregale|sumale|sacale|quitale|ponele|cambiale|correg[ie](lo|la|ile)|arregla(lo|la)|mejora(lo|la)|modifica(lo|la)|hace(lo|la|le) |hace que |que (tambien |ahora |se )?[a-z]+)", t)
        || hay("(el programa|el resultado|el total|la cuenta|el calculo|la ventana del programa).*(mal|no (da|anda|suma|resta|calcula|funciona)|deberia|tiene que|falta|cambi|agreg)", t) || hay("^(esta|da|dio|calcula|suma|sale) mal", t) || hay("(deberia dar|tenia que dar|tendria que dar|le falta )", t);
}
static void programa_historia(const char *nom, const char *pedido) {
    char p[200], f[32]; ruta_programa(p, sizeof p, nom, "historia.txt"); ahora(f, sizeof f, "%d/%m"); char *v = leer_archivo(p, 60000); const char *c = v ? v : ""; size_t l = strlen(c); if (l > 12000) { c = strchr(c + l - 9000, '\n'); c = c ? c + 1 : ""; }
    FILE *a = NULL; char q[210]; snprintf(q, sizeof q, "%s.n", p); if ((a = fopen(q, "w"))) { fputs(c, a); fprintf(a, "- (%s) ", f); for (const char *x = pedido; *x && x - pedido < 800; x++) fputc(*x == '\n' ? ' ' : *x, a); fputc('\n', a); if (!fclose(a)) rename(q, p); }
    free(v);
}
static void programa_ultima(const char *nom, const char *dato, const char *out) { char p[200], *t = NULL; const char *d = strchr(dato, ':'); ruta_programa(p, sizeof p, nom, "ultima.txt"); if (asprintf(&t, "Datos: %.1500s\nSalida:\n%.2500s\n", d ? d + 1 : dato, out) > 0) escribir_archivo(p, t); free(t); }
static void contexto_programa(const char *nom, const char *pedido, char *o, size_t n) {
    size_t l = 0; o[0] = 0; char p[200], *s; static char ch[5000];
    if (nom[0]) {
        ruta_programa(p, sizeof p, nom, "historia.txt"); s = leer_archivo(p, 60000); if (s) { size_t k = strlen(s); const char *c = k > 5000 ? strchr(s + k - 5000, '\n') : s; if (c) l += (size_t)snprintf(o + l, n - l, "\nLo que el dueño le fue pidiendo a este programa, en orden (todo sigue valiendo salvo que ahora diga otra cosa):\n%s", c); free(s); }
        ruta_programa(p, sizeof p, nom, "ultima.txt"); s = leer_archivo(p, 5000); if (s) l += (size_t)snprintf(o + l, n - l, "\nLa última vez que lo usó:\n%s(Si dice que algo dio mal, es sobre esta salida: encontrá la causa en el código y corregila.)\n", s); free(s);
    }
    charla_para(pedido, ch, sizeof ch); if (ch[0] && l + strlen(ch) + 200 < n) snprintf(o + l, n - l, "\nCharla reciente con el dueño (para entender a qué se refiere):\n%s", ch);
}

/* ---------- bibliotecas de PyPI ---------- */
#define BIBL DIR_ESTADO "/biblioteca.json"
static const char *extra_dir(void) { const char *e = getenv("OCTO_PY_EXTRA"); if (e && e[0]) return e; mkdir("/var/lib/octopus", 0755); return "/var/lib/octopus/extra"; }
static cJSON *bajadas(void) { char p[300]; snprintf(p, sizeof p, "%s/bibliotecas/bajadas.json", raiz_datos()); return leer_json(p); }
static void nombre_pypi(const char *s, char *o, size_t n) { size_t k = 0; for (; *s && k + 1 < n; s++) if (isalnum((unsigned char)*s) || strchr("._-", *s)) o[k++] = (char)(*s == '_' || *s == '.' ? '-' : tolower((unsigned char)*s)); else if (k) break; o[k] = 0; }      /* solo el nombre: ni direcciones ni opciones */
static int ya_esta(const char *nom) {
    char imp[64]; snprintf(imp, sizeof imp, "%s", nom); for (char *c = imp; *c; c++) if (*c == '-') *c = '_';
    for (size_t g = 0; g < sizeof GRUPOS / sizeof *GRUPOS; g++) for (int i = 0; i < 10 && GRUPOS[g].paq[i][0]; i++) { char x[64]; nombre_pypi(GRUPOS[g].paq[i][0], x, sizeof x); if (!strcmp(x, nom) || !strcmp(GRUPOS[g].paq[i][1], imp)) return biblioteca_py(GRUPOS[g].paq[i][1]); }
    if (biblioteca_py(imp)) return 1;
    cJSON *b = bajadas(); int si = cJSON_GetObjectItem(b, nom) != NULL; cJSON_Delete(b); return si;
}
static int pedir_bibliotecas(const char *lista, const char *pedido, const char *base);
static void bibliotecas_prompt(char *o, size_t n) {
    size_t l = 0; cJSON *b = bajadas(), *x, *m; o[0] = 0; int c = 0;
    cJSON_ArrayForEach(x, b) if (cJSON_IsTrue(cJSON_GetObjectItem(x, "pedida")) && l < n) { l += (size_t)snprintf(o + l, n - l, "%s%s (import", c++ ? ", " : "\n- También están instaladas: ", campo(x, "nombre")); cJSON_ArrayForEach(m, cJSON_GetObjectItem(x, "modulos")) if (l < n) l += (size_t)snprintf(o + l, n - l, " %s", cJSON_GetStringValue(m)); if (l < n) l += (size_t)snprintf(o + l, n - l, ")"); }
    cJSON_Delete(b);
    if (l < n) snprintf(o + l, n - l, "\n- Si con todo eso no alcanza y hay una biblioteca conocida de PyPI que lo resuelve bien, poné su nombre exacto en 'bibliotecas' (por ejemplo [\"qrcode\"]): OCTOPUS la baja con permiso del dueño y te vuelve a pedir el programa. "
                                      "No inventes nombres, no pidas las que ya están, y dejá la lista vacía si no hace falta. Igual corren en la jaula, sin internet.");
}
static int hacen_falta(cJSON *j, const char *pedido, const char *base) {      /* 0 sigue, 2 quedó preguntando, 1 no se puede */
    char l[400] = "", n[64]; size_t k = 0; cJSON *x; if (hay("\\(sin bibliotecas nuevas", pedido)) return 0;
    cJSON_ArrayForEach(x, cJSON_GetObjectItem(j, "bibliotecas")) { nombre_pypi(cJSON_IsString(x) ? x->valuestring : "", n, sizeof n); if (n[0] && strcmp(n, "octo-ar") && !ya_esta(n) && k + 70 < sizeof l) k += (size_t)snprintf(l + k, sizeof l - k, "%s%s", k ? " " : "", n); }
    return k ? pedir_bibliotecas(l, pedido, base) : 0;
}
static int pedir_bibliotecas(const char *lista, const char *pedido, const char *base) {
    char t[400], *a[3] = {NULL, NULL, NULL}, *sv, o[30000]; int k = 0; snprintf(t, sizeof t, "%s", lista); static char lim[3][64];
    for (char *x = strtok_r(t, " ,", &sv); x && k < 3; x = strtok_r(NULL, " ,", &sv)) { nombre_pypi(x, lim[k], 64); if (lim[k][0] && lim[k][0] != '-') { a[k] = lim[k]; k++; } }
    if (!k) { printf("Decime el nombre: bajar biblioteca NOMBRE (como figura en pypi.org).\n"); return 1; }
    fase("Buscando la biblioteca en PyPI…"); int rc = copia(o, sizeof o, "ver", raiz_datos(), a[0], a[1], a[2], "biblio"); cJSON *v = rc ? NULL : cJSON_Parse(o), *x;
    if (!cJSON_IsArray(v)) { printf("No pude con %s: %s.%s\n", lista, o[0] ? o : "sin respuesta", pedido[0] ? " Lo intento sin bibliotecas nuevas." : ""); cJSON_Delete(v); if (!pedido[0]) return 1; char *p2 = NULL; if (asprintf(&p2, "%s\n(sin bibliotecas nuevas: resolvelo con lo que hay)", pedido) < 0) return 1; rc = crear(p2, base); free(p2); return rc == 0 ? 3 : rc; }
    if (!cJSON_GetArraySize(v)) { cJSON_Delete(v); printf("Esa ya viene con OCTOPUS.\n"); return pedido[0] ? 0 : 1; }
    double mb = 0; cad_t c = {0}, otras = {0}; int nueva = 0, brazo = 1; time_t ya = time(0) - 120 * 86400; char lim_f[16]; struct tm tm; localtime_r(&ya, &tm); strftime(lim_f, sizeof lim_f, "%Y-%m-%d", &tm);
    cJSON_ArrayForEach(x, v) {
        mb += cJSON_GetNumberValue(cJSON_GetObjectItem(x, "peso")) / 1048576.0;
        if (cJSON_IsTrue(cJSON_GetObjectItem(x, "pedida"))) cad(&c, "  %s %s — %s (en PyPI desde %.4s, %d versiones)\n", campo(x, "nombre"), campo(x, "version"), campo(x, "para"), campo(x, "desde"), (int)cJSON_GetNumberValue(cJSON_GetObjectItem(x, "versiones")));
        else cad(&otras, "%s%s", otras.n ? ", " : "", campo(x, "nombre"));
        if (strcmp(campo(x, "desde"), lim_f) > 0) nueva = 1;
        if (!campo(x, "local")[0]) brazo = 0;
    }
    borrar_estado(); mkdir("/run/octopus", 0755); mkdir(DIR_ESTADO, 0700); cJSON *e = cJSON_CreateObject(); cJSON_AddStringToObject(e, "lista", lista); cJSON_AddStringToObject(e, "pedido", pedido); if (base) cJSON_AddStringToObject(e, "base", base); cJSON_AddBoolToObject(e, "sistema", modo_sistema);
    char *s = cJSON_PrintUnformatted(e); escribir_archivo(BIBL, s); free(s); cJSON_Delete(e);
    FILE *pf = fopen(DIR_ESTADO "/pedido.txt", "w"); if (pf) { fprintf(pf, "titulo=%s una biblioteca de Python\ndato=%s\ndetalle=%s, %.1f MB. Queda guardada y corre siempre en la jaula.\ncerebro=%s\n", brazo ? "Agregar" : "Bajar", lista, brazo ? "De tu brazo Python, sin internet" : "De PyPI", mb, nombre_cerebro()); fclose(pf); }
    auditar("pide_permiso", lista);
    pregunta("%s %s:\n%s%s%s%sSon %.1f MB. Compruebo que lleguen sanas y quedan guardadas para usarlas sin internet. Corren siempre en la jaula.\n%s¿%s? (si/no)\n",
             pedido[0] ? "Para este programa conviene" : "Voy a", brazo ? "sacar de tu brazo Python, sin internet" : "bajar de PyPI (el depósito oficial de Python)", cs(&c), otras.n ? "  y lo que necesita: " : "", cs(&otras), otras.n ? "\n" : "", mb, nueva ? "Ojo: alguna es muy nueva en PyPI. Si no te suena, mejor decí que no.\n" : "", brazo ? "La agrego" : "La bajo");
    free(c.s); free(otras.s); cJSON_Delete(v); return 2;
}
static int continuar_biblioteca(int si) {
    cJSON *e = leer_json(BIBL); if (!e) return 1;
    char *a[3] = {NULL, NULL, NULL}, *sv, l[400], *ped = strdup(campo(e, "pedido")), *base = campo(e, "base")[0] ? strdup(campo(e, "base")) : NULL; static char o[60000]; int k = 0, rc = 0; snprintf(l, sizeof l, "%s", campo(e, "lista")); modo_sistema = cJSON_IsTrue(cJSON_GetObjectItem(e, "sistema")); cJSON_Delete(e);
    unlink(BIBL); unlink(DIR_ESTADO "/pedido.txt"); for (char *x = strtok_r(l, " ,", &sv); x && k < 3; x = strtok_r(NULL, " ,", &sv)) a[k++] = x;
    if (si) {
        fase("Bajando y comprobando…"); rc = copia(o, sizeof o, "bajar", raiz_datos(), extra_dir(), a[0], a[1], k > 2 ? a[2] : "biblio"); cJSON *v = rc ? NULL : cJSON_Parse(o), *x, *m;
        cJSON_ArrayForEach(x, v) if (cJSON_IsTrue(cJSON_GetObjectItem(x, "pedida"))) {      /* ¿anda en este procesador, adentro de la jaula? */
            char py[2000] = "", t[3000]; size_t n = 0; cJSON_ArrayForEach(m, cJSON_GetObjectItem(x, "modulos")) if (n + 80 < sizeof py && n < 900) n += (size_t)snprintf(py + n, sizeof py - n, "import %s\n", cJSON_GetStringValue(m));
            if (py[0] && ejecutar_con("probar_python", "", py, t, sizeof t)) { rc = 1; snprintf(o, sizeof o, "%s bajó bien pero no anda en esta computadora: %.500s", campo(x, "nombre"), strlen(t) > 500 ? t + strlen(t) - 500 : t); copia(t, sizeof t, "quitar", raiz_datos(), extra_dir(), campo(x, "nombre"), NULL, "biblio"); break; }
        }
        cJSON_Delete(v); auditar(rc ? "biblioteca_fallo" : "biblioteca_bajada", a[0]); printf(rc ? "No quedó: %s\n" : "Lista: %s. Ya se puede usar, también sin internet.\n", rc ? o : a[0]);
    } else printf("Listo, no la bajo.\n");
    if (ped[0]) { if (!elegir_cerebro()) rc = 1; else { char *p2 = NULL; if (asprintf(&p2, si && !rc ? "%s" : "%s\n(sin bibliotecas nuevas: resolvelo con lo que hay)", ped) > 0) rc = crear(p2, base); free(p2); } }
    free(ped); free(base); return rc;
}
static void bajadas_texto(void) { cJSON *b = bajadas(), *x; int c = 0; cJSON_ArrayForEach(x, b) if (cJSON_IsTrue(cJSON_GetObjectItem(x, "pedida"))) printf("%s  %s %s — %s\n", c++ ? "" : "Bajadas de PyPI por vos:\n", campo(x, "nombre"), campo(x, "version"), campo(x, "para")); cJSON_Delete(b); if (!c) printf("Para sumar otra de PyPI: bajar biblioteca NOMBRE. O pedime el programa y la busco yo.\n"); }
static int quitar_biblioteca(const char *t) { char n[64], o[2000]; nombre_pypi(t, n, sizeof n); int rc = n[0] ? copia(o, sizeof o, "quitar", raiz_datos(), extra_dir(), n, NULL, "biblio") : 1; printf(rc ? "No pude quitarla: %s\n" : "Listo, saqué %s.\n", rc ? o : n); return rc; }
