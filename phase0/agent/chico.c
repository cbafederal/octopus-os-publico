/* chico: cómo piensa OCTOPUS sin internet en una máquina chica (0.19). Se incluye adentro de octo-agent.c.
 * Un modelo de 1.500 millones de números no puede leer las instrucciones completas (tardaría minutos) ni inventar comandos bien. Entonces:
 *   menú      elige de una lista fija de cosas que OCTOPUS ya sabe hacer; el comando exacto lo arma el programa, no la IA
 *   reflejos  si el pedido es claro, se hace sin pensar: ni siquiera hace falta un modelo (anda en una PC vieja)
 *   memoria   el menú ya leído queda guardado (cerebro-cache): en el próximo arranque no se lee de nuevo
 * Los permisos, el punto de retorno y la comprobación son los de siempre: acá solo cambia quién elige los pasos.
 * Autor: Nicolás Bergese. */
enum { D_NADA, D_NUM, D_TXT, D_PAQ, D_OPC };                          /* qué lleva 'dato' */
static const struct { const char *que, *para, *accion, *dato; int tipo, min, max; const char *opc, *si, *no; } MENU[] = {
    {"memoria", "cuánta memoria RAM hay y cuánta queda", "ver_memoria", "", D_NADA, 0, 0, NULL, "(cuant|ver|como|que).*(memoria|ram)([^a-z]|$)", "recor|acord|pendrive|tarjeta|disco"},
    {"equipo", "qué computadora es: procesador, placas, pantalla", "ver_hardware", "", D_NADA, 0, 0, NULL, "(que|cual).*(procesador|placa madre|hardware)|que (computadora|maquina|notebook|placa|procesador)|(ver|mostra).*hardware", "red|sonido|programa|video|grafica"},
    {"placa_video", "qué placa de video tiene", "linux_ver", "video", D_NADA, 0, 0, NULL, "(que|cual|ver|decime|mostra).*(placas?|tarjetas?) (de )?(video|grafica)s?|(que|cual).*(gpu|grafica) (tengo|tiene|hay)", "programa|driver|controlador|instal|arregl"},
    {"espacio", "cuánto lugar queda en el disco", "linux_ver", "df", D_NADA, 0, 0, NULL, "(cuant|ver|queda).*(espacio|lugar|disco)", "programa que"},
    {"bateria", "cuánta batería queda", "linux_ver", "cat {bateria}", D_NADA, 0, 0, NULL, "(cuant|como|ver|queda|nivel).*bateria", "barra|mostr"},
    {"red", "si hay internet y cuál es la dirección IP", "ver_red", "", D_NADA, 0, 0, NULL, "(cual|que|ver|decime).*(mi ip|direccion ip)|(hay|tengo|anda|estoy).*(internet|conectad)", "no "},
    {"redes_wifi", "qué redes Wi-Fi se ven", "linux_ver", "iwctl station {wifi} get-networks", D_NADA, 0, 0, NULL, "(que|ver|lista|mostra|busca|escanea).*(redes|wifi|wi-fi)", "equipos|conect|arregl"},
    {"desbloquear_wifi", "prender el Wi-Fi si está bloqueado", "linux_cambiar", "rfkill unblock wifi", D_NADA, 0, 0, NULL, "(prend|activ|desbloque).*(wifi|wi-fi)", NULL},
    {"equipos_en_red", "qué aparatos hay conectados a mi red", "escanear_red", "", D_NADA, 0, 0, NULL, "(quien|que|cuant|busca|ver|escanea).*(equipos|aparatos|dispositivos|conectado).*(red|wifi)|escane.*(la|mi) red", NULL},
    {"ver_volumen", "a cuánto está el volumen", "linux_ver", "volumen", D_NADA, 0, 0, NULL, "(cual|cuant|que|ver|decime|como|busca|porcentaje|nivel).*(volumen|sonido)|(volumen|sonido).*(actual|esta|porcentaje|cuanto)", " [0-9]|(sub|baj|pone|aument|silenci|arregl|repar|instal)|no (anda|funciona|se escucha|responde)|que es|placa|bluetooth|programa"},
    {"ver_brillo", "a cuánto está el brillo de la pantalla", "linux_ver", "brillo", D_NADA, 0, 0, NULL, "(cual|cuant|que|ver|decime|como|porcentaje|nivel).*brillo|brillo.*(actual|esta|porcentaje|cuanto)", " [0-9]|(sub|baj|pone|aument|arregl|repar)|que es|programa"},
    {"volumen", "poner el volumen; dato: número de 0 a 100", "linux_cambiar", "amixer sset Master %s%%", D_NUM, 0, 100, NULL, "(volumen|sonido).* [0-9]+", "bluetooth|no (anda|funciona)|arregl"},
    {"silencio", "callar el sonido", "linux_cambiar", "amixer sset Master mute", D_NADA, 0, 0, NULL, "(silenci|callá|calla|sin sonido|mute)", NULL},
    {"subir_volumen", "subir un poco el volumen", "linux_cambiar", "amixer sset Master 10%+", D_NADA, 0, 0, NULL, "(sub|aument|mas).*(volumen|sonido)|mas fuerte", "[0-9]|no (puedo|me deja|anda)|arregl|repar"},
    {"bajar_volumen", "bajar un poco el volumen", "linux_cambiar", "amixer sset Master 10%-", D_NADA, 0, 0, NULL, "(baj|menos).*(volumen|sonido)|mas (bajo|despacio)", "[0-9]|no (puedo|me deja|anda)|arregl|repar"},
    {"reparar", "cuando algo anda mal: no se escucha, la barra o el volumen no responden, no anda el Wi-Fi; dato: todo, sonido, barra o wifi", "linux_cambiar", "reparar %s", D_OPC, 0, 0, "sonido|volumen|parlante|escuch|barra|wifi|wi-fi|internet|guard|todo|compu|equipo|sistema|notebook|maquina",
     "(arregl|repar|solucion|no (anda|funciona|responde|se escucha|puedo|me deja)).*(sonido|volumen|parlante|escuch|barra|wifi|wi-fi|internet|todo|compu|equipo|sistema|notebook|maquina)|(sonido|volumen|parlante|barra|wifi|wi-fi|internet).*(no (anda|funciona|responde|se escucha|me deja)|arregl|repar)|no se escucha", "hora|reloj|programa|calculadora|[0-9]"},
    {"brillo", "brillo de la pantalla; dato: número de 5 a 100", "linux_cambiar", "brillo %s", D_NUM, 5, 100, NULL, "brillo.* [0-9]+", NULL},
    {"letra", "tamaño de la letra; dato: número de 80 a 160 (100 es normal)", "linux_cambiar", "escritorio letra %s", D_NUM, 80, 160, NULL, "letra.* [0-9]+", NULL},
    {"color", "color del sistema; dato: azul, verde, violeta o rojo", "linux_cambiar", "escritorio tema %s", D_OPC, 0, 0, "azul verde violeta rojo", "(color|tema).*(azul|verde|violeta|rojo)", "programa|fondo"},
    {"fondo", "fondo de pantalla; dato: atardecer, liso, octopus, laboratorio u oscuro", "linux_cambiar", "escritorio fondo %s", D_OPC, 0, 0, "atardecer liso octopus laboratorio oscuro", "fondo.*(atardecer|liso|octopus|laboratorio|oscuro)", NULL},
    {"barra", "dónde va la barra; dato: abajo o arriba", "linux_cambiar", "escritorio barra %s", D_OPC, 0, 0, "abajo arriba", "barra.*(abajo|arriba)", NULL},
    {"hora", "poner el reloj en hora", "linux_cambiar", "hora sincronizar", D_NADA, 0, 0, NULL, "(pon|arregl|sincroniz|ajust|correg).*(hora|reloj)", "zona|barra|segundos|fecha"},
    {"impresora", "instalar la impresora", "linux_cambiar", "impresora instalar auto", D_NADA, 0, 0, NULL, NULL, NULL},
    {"bluetooth", "prender el Bluetooth", "linux_cambiar", "bluetooth prender", D_NADA, 0, 0, NULL, NULL, NULL},
    {"aparatos_bluetooth", "qué aparatos Bluetooth hay cerca", "linux_ver", "bluetooth buscar", D_NADA, 0, 0, NULL, NULL, NULL},
    {"instalar", "instalar un programa; dato: su nombre (vlc, gimp, audacity, htop)", "linux_cambiar", "apk add %s", D_PAQ, 0, 0, NULL, "^(por favor )?(instala|instalame|instalar|bajate|bajame) (el |la |un |una )?(programa )?[a-z0-9._+-]+$", "impresora|bluetooth|driver|controlador|cerebro|biblioteca|enciclopedia|wikipedia|actualiz|version|octopus|todo"},
    {"desinstalar", "sacar un programa instalado; dato: su nombre", "linux_cambiar", "apk del %s", D_PAQ, 0, 0, NULL, NULL, NULL},
    {"diagnostico", "revisar la computadora cuando algo anda mal", "linux_diagnostico", "", D_NADA, 0, 0, NULL, "(revis|chequ|diagnost).*(computadora|compu|equipo|maquina|notebook|sistema)", "programa|herramienta"},
    {"cambios", "qué cambios se hicieron en el sistema", "linux_cambios", "", D_NADA, 0, 0, NULL, "que (cambios|cambiaste|hiciste)", NULL},
    {"deshacer", "volver atrás el último cambio", "linux_deshacer", "", D_NADA, 0, 0, NULL, "(deshac|volve atras|volver atras)", NULL},
    {"anotar", "guardar una nota; dato: el texto", "guardar_nota", "%s", D_TXT, 0, 0, NULL, NULL, NULL},
    {"notas", "leer las notas guardadas", "ver_notas", "", D_NADA, 0, 0, NULL, "(ver|lee|leeme|mostra|que).*(mis )?notas", NULL},
    {"recordar", "acordarse de algo del dueño; dato: qué", "recordar", "%s", D_TXT, 0, 0, NULL, NULL, NULL},
    {"recuerdos", "qué cosas del dueño tiene guardadas", "ver_recuerdos", "", D_NADA, 0, 0, NULL, "que (te acordas|recordas|sabes de mi)", NULL},
    {"mis_programas", "qué programas creados hay", "ver_biblioteca", "", D_NADA, 0, 0, NULL, "(que|cuales|ver|mostra).*(mis |los )programas", "instal"},
    {"biblioteca", "qué es algo, quién fue alguien, dónde queda, historia, ciencia, países; dato: la pregunta", "buscar_biblioteca", "%s", D_TXT, 0, 0, NULL,
     "^(que|quien|quienes|cual|cuales|cuando|donde|por que|como|contame|explicame|hablame).* (es|son|fue|fueron|era|eran|queda|quedan|significa|nacio|murio|invento|descubrio|sobre|de|funciona|paso|ocurrio) .+", "( |^)(mi|mis|tu|tus|te|me|vos|sos|esta|este|aca|hoy|ahora)( |$)|programa|memoria|ram|bateria|disco|wifi|wi-fi| red|red |internet|conectad|direccion ip|hora|dia es|fecha|version|archivo|clima|precio|dolar|noticia|volumen|brillo|compu|equipo|maquina|notebook|impresora|bluetooth|pantalla|instal|cambi|hiciste|nota"},
    {"buscar_internet", "buscar algo en internet; dato: qué", "buscar_web", "%s", D_TXT, 0, 0, NULL, NULL, NULL},
};
#define NMENU ((int)(sizeof MENU / sizeof MENU[0]))

static void local_valor(const char *k, char *v, size_t n) {            /* de ia-local.txt, que escribe octo-infer */
    const char *r = getenv("OCTO_IA_LOCAL"); FILE *f = fopen(r && r[0] ? r : "/run/octopus/ia-local.txt", "r"); char l[700]; size_t lk = strlen(k); v[0] = 0;
    while (f && fgets(l, sizeof l, f)) if (!strncmp(l, k, lk) && l[lk] == '=') { l[strcspn(l, "\r\n")] = 0; snprintf(v, n, "%s", l + lk + 1); }
    if (f) fclose(f);
}
static int local_compacta(void) { char v[8]; local_valor("compacto", v, sizeof v); return v[0] == '1'; }
static int local_nivel(void) { char v[8]; local_valor("nivel", v, sizeof v); return v[0] ? atoi(v) : 3; }
static int es_chico(void) { return cerebro == 1 && local_compacta(); }
static int hay_red(void) {                                            /* ¿hay salida a internet? sin ruta no tiene sentido probar con Groq y esperar */
    if (getenv("OCTO_CLOUD_BIN")) return !getenv("OCTO_SIN_RED");
    FILE *f = fopen("/proc/net/route", "r"); char l[300], i[40]; unsigned d, g, fl; int si = 0;
    while (f && fgets(l, sizeof l, f)) if (sscanf(l, "%39s %x %x %x", i, &d, &g, &fl) == 4 && !d && (fl & 1)) si = 1;
    if (f) fclose(f);
    return si;
}
/* escribir programas necesita un cerebro grande: la HP, el local de nivel 3 o Groq. Uno chico no: se dice, en vez de entregar algo que no anda */
/* escribir un programa con 4 GB: se cambia un rato al cerebro chico de programar, si está. octo-infer vuelve solo al de siempre; o antes, con el próximo pedido */
#define TAREA "/run/octopus/ia-tarea"
static int elegir_cerebro(void);
static int hay_de_programar(void) {
    char p[400]; if (!access("/data/modelos/qwen2.5-coder-1.5b-instruct-q4_k_m.gguf", R_OK)) return 1;
    DIR *d = opendir("/run/octopus/brazos"); struct dirent *e; int si = 0; while (d && (e = readdir(d))) if (e->d_name[0] != '.') { snprintf(p, sizeof p, "/run/octopus/brazos/%.60s/OCTOPUS/cerebros/qwen2.5-coder-1.5b-instruct-q4_k_m.gguf", e->d_name); si |= !access(p, R_OK); } if (d) closedir(d);
    return si;
}
static void cambiar_cerebro(const char *aviso) {
    FILE *f = fopen("/run/octopus/ia-cambiar", "w"); if (f) fclose(f); fase(aviso); char e[40]; sleep(4);
    for (int i = 0; i < 300; i++) { local_valor("estado", e, sizeof e); if (!strcmp(e, "lista")) break; if (strcmp(e, "cargando") && strcmp(e, "preparando") && i > 20) break; sleep(1); }
    elegir_cerebro();
}
static void tarea_programar(void) {
    char m[300], el[200]; ruta_datos(el, sizeof el, "cerebro-elegido.txt"); if (!access(el, F_OK) || !hay_de_programar()) return;
    FILE *f = fopen(TAREA, "w"); if (f) fclose(f); local_valor("modelo", m, sizeof m); if (strstr(m, "coder")) return;
    cambiar_cerebro("Paso al cerebro de programar… (un ratito, solo la primera vez)");
}
static void tarea_fin(void) { if (!access(TAREA, F_OK)) { unlink(TAREA); cambiar_cerebro("Vuelvo al cerebro de siempre…"); } }
static int chico_solo(void) {                                      /* el único cerebro es el chico de este equipo */
    char m[16]; elegir_cerebro(); if (cerebro != 1 || local_nivel() >= 3) return 0; hp_valor("cerebro", m, sizeof m); return !(strcmp(m, "local") && nube_lista() && hay_red());
}
static int cerebro_programar(void) {
    elegir_cerebro(); if (cerebro != 1 || local_nivel() >= 3) { if (!cerebro) printf("Para escribir programas necesito una IA: la local grande, la HP (buscar hp) o una externa gratis (escribí «conectar groq» y lo hacés con el celular).\n"); return cerebro; }
    char m[16]; hp_valor("cerebro", m, sizeof m); if (strcmp(m, "local") && nube_lista() && hay_red()) return cerebro = 2;
    printf("El cerebro de este equipo es chico: entiende pedidos y maneja la computadora, pero no cambia programas escritos por otro.\nPara eso puedo usar la HP (buscar hp) o Groq con internet (conectar groq). Los programas que ya tenés andan igual, sin internet: programas.\n"); return 0;
}
static int hallar(const char *pat, char *o, size_t n) {                /* reemplaza {wifi} y {bateria} por lo que hay en este equipo */
    DIR *d; struct dirent *e; char p[400]; const char *k = strstr(pat, "{wifi}"), *b = strstr(pat, "{bateria}"); snprintf(o, n, "%s", pat); if (!k && !b) return 1;
    int ok = 0; d = opendir(k ? "/sys/class/net" : "/sys/class/power_supply");
    while (d && !ok && (e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        if (k) { snprintf(p, sizeof p, "/sys/class/net/%s/wireless", e->d_name); if (!access(p, F_OK)) { snprintf(o, n, "%.*s%s%s", (int)(k - pat), pat, e->d_name, k + 6); ok = 1; } }
        else { snprintf(p, sizeof p, "/sys/class/power_supply/%s/capacity", e->d_name); if (!strncmp(e->d_name, "BAT", 3) && !access(p, F_OK)) { snprintf(o, n, "%.*s%s%s", (int)(b - pat), pat, p, b + 9); ok = 1; } }
    }
    if (d) closedir(d);
    return ok;
}
/* un renglón del menú + su dato → el paso exacto. Devuelve NULL y explica en 'mal' si el dato no sirve */
static cJSON *paso_menu(int i, const char *dato, char *mal, size_t nm) {
    char d[400], x[900]; snprintf(d, sizeof d, "%.390s", dato ? dato : ""); recortar(d, " \"'.%"); mal[0] = 0;
    if (MENU[i].tipo == D_NUM) { char *f; const char *q = d; while (*q && !isdigit((unsigned char)*q)) q++; long v = strtol(q, &f, 10); if (f == q) { snprintf(mal, nm, "Decime un número de %d a %d.", MENU[i].min, MENU[i].max); return NULL; }
        if (v < MENU[i].min) v = MENU[i].min;
        if (v > MENU[i].max) v = MENU[i].max;
        snprintf(d, sizeof d, "%ld", v); }
    if (MENU[i].tipo == D_OPC) { char s[400]; sin_acentos(d, s, sizeof s); char op[200], *g, *z, *hallada = NULL; snprintf(op, sizeof op, "%s", MENU[i].opc); for (z = strtok_r(op, " |", &g); z; z = strtok_r(NULL, " |", &g)) if (strstr(s, z)) { hallada = z; break; }
        if (!strcmp(MENU[i].que, "reparar")) hallada = !hallada ? "todo" : strstr("sonido volumen parlante escuch", hallada) ? "sonido" : strstr("wifi wi-fi internet", hallada) ? "wifi" : !strcmp(hallada, "barra") ? "barra" : !strcmp(hallada, "guard") ? "guardado" : "todo";
        if (!hallada) { snprintf(mal, nm, "Decime cuál: %s.", MENU[i].opc); return NULL; } snprintf(d, sizeof d, "%s", hallada); }
    if (MENU[i].tipo == D_PAQ) {
        static const char *N[][2] = {{"office", "libreoffice-writer libreoffice-calc libreoffice-impress libreoffice-lang-es"}, {"word", "libreoffice-writer libreoffice-lang-es"}, {"excel", "libreoffice-calc libreoffice-lang-es"}, {"photoshop", "gimp"}, {"chrome", "chromium"}, {"reproductor", "vlc-qt"}, {"vlc", "vlc-qt"}, {NULL, NULL}};
        char s[400]; sin_acentos(d, s, sizeof s); { static const char *Q[] = {"por favor ", "instalame ", "instalar ", "instala ", "bajame ", "bajate ", "el programa ", "programa ", "el ", "la ", "un ", "una ", NULL}; for (int k = 0; Q[k]; k++) if (!strncmp(s, Q[k], strlen(Q[k]))) { memmove(s, s + strlen(Q[k]), strlen(s + strlen(Q[k])) + 1); k = -1; } }
        for (int k = 0; N[k][0]; k++) if (strstr(s, N[k][0])) { snprintf(s, sizeof s, "%s", N[k][1]); break; }
        if (hay("(^| )(pendrive|usb|disco|volumen|sonido|barra|wifi|internet|bateria|pantalla|brillo|computadora|nota|archivo)s?( |$)", s)) { snprintf(mal, nm, "Eso no es un programa para instalar. Contame con otras palabras qué necesitás que haga."); return NULL; }
        for (char *c = s; *c; c++) if (!isalnum((unsigned char)*c) && !strchr(" -_.+", *c)) { snprintf(mal, nm, "No entendí qué programa. Decime solo el nombre."); return NULL; }
        if (!s[0]) { snprintf(mal, nm, "Decime el nombre del programa."); return NULL; }
        snprintf(d, sizeof d, "%s", s); }
    if (MENU[i].tipo == D_TXT && !d[0]) { snprintf(mal, nm, "Me falta el texto."); return NULL; }
    if (MENU[i].tipo == D_NADA) { if (!hallar(MENU[i].dato, x, sizeof x)) { snprintf(mal, nm, strstr(MENU[i].dato, "{wifi}") ? "No veo ninguna placa Wi-Fi en este equipo. Probá: diagnostico" : "Este equipo no tiene batería, o no la informa."); return NULL; } }
    else { const char *p = strstr(MENU[i].dato, "%s"); snprintf(x, sizeof x, "%.*s%s%s", (int)(p - MENU[i].dato), MENU[i].dato, d, !strcmp(p + 2, "%%") ? "%" : p + 2); }
    cJSON *o = cJSON_CreateObject(); cJSON_AddStringToObject(o, "accion", MENU[i].accion); cJSON_AddStringToObject(o, "dato", x); return o;
}
static cJSON *plan_menu(const char *entendi, cJSON *pasos) {           /* se cierra como una receta: sin segunda opinión de la IA, con el resultado real a la vista */
    cJSON *pl = cJSON_CreateObject(), *re = cJSON_CreateObject(); cJSON_AddStringToObject(pl, "entendi", entendi); cJSON_AddItemToObject(pl, "pasos", pasos);
    cJSON_AddStringToObject(re, "nombre", "menu"); cJSON_AddStringToObject(re, "fin", ""); cJSON_DeleteItemFromObject(TR, "receta"); cJSON_AddItemToObject(TR, "receta", re); return pl;
}
/* reflejos: UN pedido claro, dicho corto. Si coincide con más de una cosa, o es largo, no se adivina: que piense */
static int del_equipo(const char *orden); static char sin_reflejo[200];      /* por qué no se pudo: «este equipo no tiene batería» */
static cJSON *reflejo(const char *orden) {
    char t[1000], mal[200]; sin_acentos(orden, t, sizeof t); if (strlen(t) > (del_equipo(orden) ? 160u : 90u) || hay("(^| )(y|despues|luego|cuando|si no|programa que|crea|hace un)( |$)", t)) return NULL;
    int cual = -1, suyo = del_equipo(orden); for (int i = 0; i < NMENU; i++) if (MENU[i].si && !(suyo && !strcmp(MENU[i].que, "biblioteca")) && hay(MENU[i].si, t) && !(MENU[i].no && hay(MENU[i].no, t))) { if (cual >= 0) return NULL; cual = i; }
    if (cual < 0) return NULL;
    cJSON *p = paso_menu(cual, t, mal, sizeof mal); if (!p) { snprintf(sin_reflejo, sizeof sin_reflejo, "%s", mal); return NULL; }
    cJSON *ps = cJSON_CreateArray(); cJSON_AddItemToArray(ps, p); auditar("reflejo", MENU[cual].que); return plan_menu("Esto lo sé hacer sin pensar.", ps);
}
/* ¿pregunta por ESTA computadora? Eso se contesta mirándola, con cualquier cerebro y antes de ir a la enciclopedia. «qué es una placa de video» no: eso es saber */
static int del_equipo(const char *orden) {
    static const char *VE[] = {"memoria", "equipo", "placa_video", "espacio", "bateria", "red", "ver_volumen", "ver_brillo", NULL};
    char t[1000]; sin_acentos(orden, t, sizeof t); if (strlen(t) > 160 || hay("(^|[^a-z])(que (es|son|significa)|como funciona|para que sirve|histori|invent|quien|iphone|celular|telefono|play|xbox|recomend|mejor|comprar)([^a-z]|$)", t)) return 0;
    int suya = hay("(^|[^a-z])(mi|mis|tengo|tenes|tiene|esta|este|aca|actual|ahora|queda|quedan|hay|uso|usa|compu|computadora|notebook|pc|maquina|equipo)([^a-z]|$)", t), n = 0;
    for (int i = 0; i < NMENU; i++) { int ve = 0; if (!strcmp(MENU[i].que, "biblioteca")) continue; for (int k = 0; VE[k]; k++) if (!strcmp(MENU[i].que, VE[k])) ve = 1; if (MENU[i].si && hay(MENU[i].si, t) && !(MENU[i].no && hay(MENU[i].no, t))) { if (!ve) return 0; n++; } }
    return n == 1 && (suya || strstr(t, "volumen") || strstr(t, "brillo"));
}
static int es_reparar(const char *orden) {                             /* reparar el equipo no depende de internet ni de qué cerebro haya */
    char t[1000]; sin_acentos(orden, t, sizeof t); for (int i = 0; i < NMENU; i++) if (!strcmp(MENU[i].que, "reparar")) return hay(MENU[i].si, t) && !hay(MENU[i].no, t); return 0;
}
static const char *sis_chico(void) {                                   /* siempre igual, letra por letra: por eso se puede guardar ya leído */
    static char b[7000]; size_t l = 0; if (b[0]) return b;
    l += (size_t)snprintf(b + l, sizeof b - l, "Sos OCTOPUS, el sistema de esta computadora. Tu dueño te pide cosas en español de Argentina. Elegí del menú qué hacer.\nMenú:\n");
    for (int i = 0; i < NMENU && l < sizeof b; i++) l += (size_t)snprintf(b + l, sizeof b - l, "- %s: %s\n", MENU[i].que, MENU[i].para);
    if (l < sizeof b) snprintf(b + l, sizeof b - l, "- no_puedo: si lo que pide no está en este menú\n"
        "Contestá en JSON. 'pasos' lleva de 1 a 3 cosas del menú, en orden; 'dato' va vacío si el menú no lo pide. Si solo está charlando o pregunta algo general, 'pasos' vacío y contestá corto en 'respuesta'. No inventes datos de la computadora.\n"
        "Ejemplos:\nPedido: poneme el sonido al 40 que no escucho\n{\"pasos\":[{\"que\":\"volumen\",\"dato\":\"40\"}],\"respuesta\":\"\"}\n"
        "Pedido: anotá que mañana viene el plomero y decime cuánta batería tengo\n{\"pasos\":[{\"que\":\"anotar\",\"dato\":\"mañana viene el plomero\"},{\"que\":\"bateria\",\"dato\":\"\"}],\"respuesta\":\"\"}\n"
        "Pedido: necesito algo para editar fotos\n{\"pasos\":[{\"que\":\"instalar\",\"dato\":\"gimp\"}],\"respuesta\":\"\"}\n"
        "Pedido: hola, ¿cómo andás?\n{\"pasos\":[],\"respuesta\":\"¡Hola! Todo bien. ¿Qué necesitás?\"}\n"
        "Pedido: haceme un café\n{\"pasos\":[{\"que\":\"no_puedo\",\"dato\":\"\"}],\"respuesta\":\"\"}\n");
    return b;
}
static cJSON *esquema_chico(void) {
    cJSON *s = cJSON_Parse("{\"type\":\"object\",\"properties\":{\"pasos\":{\"type\":\"array\",\"maxItems\":3,\"items\":{\"type\":\"object\",\"properties\":{\"que\":{\"enum\":[]},\"dato\":{\"type\":\"string\",\"maxLength\":160}},\"required\":[\"que\",\"dato\"]}},"
                           "\"respuesta\":{\"type\":\"string\",\"maxLength\":300}},\"required\":[\"pasos\",\"respuesta\"]}");
    cJSON *e = cJSON_GetObjectItem(cJSON_GetObjectItem(cJSON_GetObjectItem(cJSON_GetObjectItem(cJSON_GetObjectItem(cJSON_GetObjectItem(s, "properties"), "pasos"), "items"), "properties"), "que"), "enum");
    for (int i = 0; i < NMENU; i++) cJSON_AddItemToArray(e, cJSON_CreateString(MENU[i].que));
    cJSON_AddItemToArray(e, cJSON_CreateString("no_puedo")); return s;
}
#define SUCIO "/run/octopus/menu-pisado"                               /* la práctica usó el cerebro: el menú ya leído se vuelve a traer del disco (menos de un segundo) en vez de leerlo de nuevo */
static void menu_archivo(char *f, size_t n) { char mod[300], h[65], *t = NULL; local_valor("modelo", mod, sizeof mod); if (asprintf(&t, "%s\n%s", mod, sis_chico()) < 0) return; sha256_hex(t, strlen(t), h); free(t); snprintf(f, n, "menu-%.16s.bin", h); }
static int traer_menu(void) { char f[80] = "", q[200]; int cod = 0; menu_archivo(f, sizeof f); snprintf(q, sizeof q, "{\"filename\":\"%s\"}", f); free(http("POST", "/slots/0?action=restore", q, &cod)); unlink(SUCIO); return cod == 200; }
static cJSON *planificar_chico(const char *orden) {
    if (!access(SUCIO, F_OK)) traer_menu();
    char u[1500], mal[200], av[700] = ""; snprintf(u, sizeof u, "Pedido: %.1000s", orden); cJSON *j = preguntar(sis_chico(), u, esquema_chico(), 260), *p, *ps, *pl; if (!j) return NULL;
    ps = cJSON_CreateArray(); int no = 0; cJSON_ArrayForEach(p, cJSON_GetObjectItem(j, "pasos")) {
        int i = 0; while (i < NMENU && strcmp(MENU[i].que, campo(p, "que"))) i++;
        if (i == NMENU) { no = 1; continue; }
        if (!strcmp(MENU[i].que, "anotar") || !strcmp(MENU[i].que, "recordar")) { char s[1000]; sin_acentos(orden, s, sizeof s); if (!hay("anot|nota|apunt|guard|escrib|record|acord|olvid|tene en cuenta|sabe que", s)) { if (!campo(j, "respuesta")[0]) no = 1; continue; } }      /* un saludo o una pregunta no es una nota */
        cJSON *o = paso_menu(i, campo(p, "dato"), mal, sizeof mal); if (o) cJSON_AddItemToArray(ps, o); else { size_t l = strlen(av); snprintf(av + l, sizeof av - l, "%s%s", l ? " " : "", mal); }
    }
    if (cJSON_GetArraySize(ps)) pl = plan_menu(av[0] ? av : "Lo pensé con el cerebro de este equipo, sin internet.", ps);
    else { pl = cJSON_CreateObject(); cJSON_AddItemToObject(pl, "pasos", ps); cJSON_AddStringToObject(pl, "respuesta", av[0] ? av : no || !campo(j, "respuesta")[0] ? "Eso no lo sé hacer solo en este equipo. Probá decírmelo con otras palabras, o escribí «ayuda» y te muestro lo que sé hacer sin internet. Para cosas más difíciles puedo usar la HP (buscar hp) o Groq (conectar groq)." : campo(j, "respuesta")); }
    cJSON_Delete(j); return pl;
}
/* octo-infer lo llama al levantar el cerebro: deja el menú leído (del disco si ya estaba) y mide. Imprime "MEDIDO lee escribe" */
static int cmd_calentar(void) {
    char f[80] = "", q[200], *r; int cod = 0; menu_archivo(f, sizeof f);
    snprintf(q, sizeof q, "{\"filename\":\"%s\"}", f); r = http("POST", "/slots/0?action=restore", q, &cod); free(r); int guardado = cod == 200; cerebro = 1;
    cJSON *req = cJSON_CreateObject(), *ms = cJSON_AddArrayToObject(req, "messages"), *m = cJSON_CreateObject(); cJSON_AddStringToObject(m, "role", "system"); cJSON_AddStringToObject(m, "content", sis_chico()); cJSON_AddItemToArray(ms, m);
    m = cJSON_CreateObject(); cJSON_AddStringToObject(m, "role", "user"); cJSON_AddStringToObject(m, "content", "Pedido: contame en dos renglones qué cosas sabés hacer en esta computadora y para qué sirve cada una de las que están en el menú"); cJSON_AddItemToArray(ms, m);
    cJSON_AddNumberToObject(req, "max_tokens", 12); cJSON_AddNumberToObject(req, "temperature", 0); char *c = cJSON_PrintUnformatted(req); cJSON_Delete(req); r = http("POST", "/v1/chat/completions", c, &cod); free(c);
    cJSON *j = r ? cJSON_Parse(r) : NULL, *t = cJSON_GetObjectItem(j, "timings"), *a = cJSON_GetObjectItem(t, "prompt_per_second"), *b = cJSON_GetObjectItem(t, "predicted_per_second"); free(r); int ok = cod == 200 && cJSON_IsNumber(a) && cJSON_IsNumber(b);
    if (ok) printf("MEDIDO %.1f %.1f\n", guardado ? 0 : a->valuedouble, b->valuedouble);        /* si el menú ya venía leído, la velocidad de lectura no se puede medir: vale la anterior */
    cJSON_Delete(j);
    if (ok && !guardado) {                                             /* queda uno solo: el de este modelo y este menú */
        char d[200]; ruta_datos(d, sizeof d, "cerebro-cache"); DIR *x = opendir(d); struct dirent *e; while (x && (e = readdir(x))) if (!strncmp(e->d_name, "menu-", 5)) { char p[500]; snprintf(p, sizeof p, "%s/%s", d, e->d_name); unlink(p); } if (x) closedir(x);
        free(http("POST", "/slots/0?action=save", q, &cod)); }
    return !ok;
}

/* ---------- cerebros: los comandos del dueño (el trabajo lo hace octo-cerebro) ---------- */
static const char *bin_cerebro(void) { const char *b = getenv("OCTO_CEREBRO_BIN"); return b && b[0] ? b : "/octopus/bin/octo-cerebro"; }
static int cerebros_o_saber(const char *const *sab, const char *a, const char *b, char *o, size_t n) {  /* corre y junta lo que dice; el avance de la bajada va a la pantalla */
    int p[2]; if (pipe(p)) return -1;
    pid_t h = fork(); if (h == 0) { dup2(p[1], 1); dup2(p[1], 2); close(p[0]); if (sab) exec_saber(sab); execl(bin_cerebro(), "octo-cerebro", a, b, (char *)0); _exit(127); }
    close(p[1]); FILE *f = fdopen(p[0], "r"); char l[600]; size_t k = 0; long x, y, ant = -1; o[0] = 0;
    while (f && fgets(l, sizeof l, f)) {
        if (sscanf(l, "AVANCE %ld %ld", &x, &y) == 2) { long pc = y ? x * 100 / y : 0; if (pc > 100) pc = 100; if (pc != ant) { char t[120]; snprintf(t, sizeof t, "Bajando %s: %ld de %ld MB (%ld%%)", sab ? "la enciclopedia" : "el cerebro", x, y, pc); fase(t); ant = pc; } if (!access(FRENO, F_OK)) { unlink(FRENO); kill(h, SIGTERM); k += (size_t)snprintf(o + k, n - k, "Frené la bajada. Lo que ya bajó queda: pedímelo de nuevo y sigo desde ahí.\n"); } continue; }
        if (!strncmp(l, "COMPROBANDO", 11)) { fase("Comprobando que haya llegado entero…"); continue; }
        if (k < n) k += (size_t)snprintf(o + k, n - k, "%s", l);
    }
    if (f) fclose(f);
    int st = 0; waitpid(h, &st, 0); while (k && k < n && o[k - 1] == '\n') o[--k] = 0;
    return WIFEXITED(st) ? WEXITSTATUS(st) : 1;
}
static int cerebros(const char *a, const char *b, char *o, size_t n) { return cerebros_o_saber(NULL, a, b, o, n); }
static const char *raiz_datos(void);
static int preguntar_por(const char *tipo, const char *dato, const char *texto);
static int cmd_enciclopedia(const char *q) {                           /* "" = qué hay · "bajar [grande]" · "borrar ARCHIVO" */
    char o[4000], m[700]; const char *L[] = {"lista", raiz_datos(), NULL};
    if (!*q) { saber(o, sizeof o, L); printf("%s\n", o); return 0; }
    if (!strncmp(q, "borrar ", 7)) { snprintf(m, sizeof m, "Borro «%.200s» de la biblioteca de este equipo. ¿Lo borro?", q + 7); return preguntar_por("borrar_enciclopedia", q + 7, m); }
    int g = strstr(q, "grande") || strstr(q, "completa"); if (!persistente()) { printf("No hay dónde guardarla: hace falta un pendrive con OCTODATA o tener OCTOPUS instalado en el disco.\n"); return 1; }
    if (!hay_red()) { printf("Para bajarla hace falta internet esta única vez. Conectate al Wi-Fi y pedímelo de nuevo.\n"); return 1; }
    snprintf(m, sizeof m, "Bajo Wikipedia en español %s de la página de Kiwix, y compruebo su huella. Si se corta, sigue desde donde quedó. Después la busco siempre sin internet. ¿La bajo?", g ? "completa y sin fotos (1,1 GB)" : "resumida (217 MB: los artículos más leídos, con su introducción)");
    return preguntar_por("bajar_enciclopedia", g ? "grande" : "mini", m);
}
static int cmd_bajar_cerebro(const char *id) {
    char o[1200], m[1700], *g, *i, *mb, *pa, *ya; while (*id == ' ') id++;
    if (cerebros("cual", *id ? id : NULL, o, sizeof o)) { printf("%s\n", o); return 1; }
    i = strtok_r(o, "\t", &g); mb = strtok_r(NULL, "\t", &g); pa = strtok_r(NULL, "\t", &g); ya = strtok_r(NULL, "\t", &g); if (!ya) return 1;
    if (ya[0] == '1') { printf("El cerebro «%s» ya está en este equipo. Escribí: cerebros\n", i); return 0; }
    if (!hay_red()) { printf("Para bajarlo hace falta internet esta única vez. Conectate al Wi-Fi y pedímelo de nuevo.\n"); return 1; }
    snprintf(m, sizeof m, "Bajo el cerebro «%s» (%s). Son %s MB, de Hugging Face, y compruebo que llegue sin cambios. Después funciona siempre sin internet. ¿Lo bajo?", i, pa, mb); return preguntar_por("bajar_cerebro", i, m);
}
