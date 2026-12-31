/* octo-mcp: puerta MCP (Model Context Protocol) de OCTOPUS.
 * Cualquier IA (la local o una externa) descubre y usa las acciones de OCTOPUS como
 * herramientas MCP, con las mismas reglas del broker que el agente local:
 *   LIBRE      se ejecuta y queda registrado
 *   CONFIRMAR  octo-shell le pregunta al dueño (si/no) y la herramienta espera la respuesta
 *   PROHIBIDO  ni siquiera se publica
 * Uso:
 *   octo-mcp            sesión MCP por stdio (JSON-RPC 2.0, un mensaje por línea)
 *   octo-mcp servir     escucha en /run/octopus/mcp.sock (solo esta máquina), una sesión por conexión
 *   octo-mcp puente     puente stdio <-> socket para las IA que entran por SSH (octo-ssh). También se activa
 *                       cuando dropbear lo llama como shell del usuario "octopus" (octo-mcp -c ...): pidan lo
 *                       que pidan, nunca hay consola, solo esta puerta MCP con el broker.
 * Variables: OCTO_MCP_ESPERA = segundos que espera el permiso del dueño (120 por omisión).
 * Autor: Nicolás Bergese. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <signal.h>
#include <poll.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <sys/random.h>
#include "../agent/cJSON.h"
#include "../common/acciones.h"

#define VERSION "0.9.0"
#define SOCKET "/run/octopus/mcp.sock"
#define DIR_PEND "/run/octopus/mcp/pendientes"
#define MAX_LINEA (1 << 20)
#define MAX_DATO 300
#define MAX_DATO_PY 4000          /* entrada para programas Python */
#define MAX_CODIGO (256 * 1024)

static const char *VERSIONES[] = {"2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05", NULL};
static char cliente[64] = "ia-sin-nombre";
static char origen[64] = "";                       /* "ssh IP" si la sesión llegó por SSH */

static void reg(const char *evento, const char *detalle) {
    char d[400]; snprintf(d, sizeof d, "%s: %s", cliente, detalle ? detalle : "");
    registrar("mcp", evento, d);
}

/* ---------- permiso del dueño (lo contesta octo-shell) ---------- */
/* 1 = sí, 0 = no, -1 = nadie contestó a tiempo */
static int pedir_permiso(const accion_t *a, const char *dato, const char *codigo) {
    mkdir("/run/octopus", 0755); mkdir("/run/octopus/mcp", 0700); mkdir(DIR_PEND, 0700);
    unsigned char rnd[8]; char id[24];             /* id impredecible y de un solo uso */
    if (getrandom(rnd, sizeof rnd, 0) != (ssize_t)sizeof rnd) return -1;
    for (int i = 0; i < 8; i++) snprintf(id + 2 * i, 3, "%02x", rnd[i]);
    char pp[96], ps[96], pn[96], pc[96], tmp[100];
    snprintf(pp, sizeof pp, DIR_PEND "/%s.pedido", id);
    snprintf(ps, sizeof ps, DIR_PEND "/%s.si", id);
    snprintf(pn, sizeof pn, DIR_PEND "/%s.no", id);
    snprintf(pc, sizeof pc, DIR_PEND "/%s.codigo", id);
    char hash[65] = "", extra[200] = "";
    if (codigo && codigo[0]) {                     /* el dueño ve el programa completo antes de decidir */
        int nl = 0; for (const char *c = codigo; *c; c++) nl += *c == '\n';
        if (codigo[strlen(codigo) - 1] != '\n') nl++;
        sha256_hex(codigo, strlen(codigo), hash);
        snprintf(extra, sizeof extra, "sha256=%s\nrenglones=%d\nbytes=%zu\n", hash, nl, strlen(codigo));
        if (escribir_archivo(pc, codigo)) { unlink(pc); reg("pide_permiso_fallo", "no pude guardar el código a mostrar"); return -1; }
    }
    char cap[60] = ""; if (codigo && codigo[0]) capacidades_nombres(capacidades_de(codigo, NULL, 0), cap, sizeof cap);   /* red_local, archivo: el dueño tiene que verlo */
    char t[900]; snprintf(t, sizeof t, "cliente=%s\naccion=%s\ntitulo=%s%s%s\ndato=%s\n%s", cliente, a->nombre, a->titulo, cap[0] ? " · PIDE: " : "", cap, dato, extra);
    for (char *c = t; *c; c++) if (*c == '\r') *c = ' ';
    snprintf(tmp, sizeof tmp, "%s.tmp", pp);
    /* el shell nunca ve un pedido a medio escribir, y no se pisa uno existente */
    if (escribir_archivo(tmp, t) || link(tmp, pp)) { unlink(tmp); unlink(pc); return -1; }
    unlink(tmp);
    char det[400]; snprintf(det, sizeof det, "%s %.150s%s%.16s", a->nombre, dato, hash[0] ? " sha256=" : "", hash); reg("pide_permiso", det);
    const char *e = getenv("OCTO_MCP_ESPERA"); int espera = e ? atoi(e) : 120; if (espera < 1) espera = 1;
    int r = -1;
    for (int i = 0; i < espera * 5; i++) {
        if (!access(ps, F_OK)) { r = 1; break; }
        if (!access(pn, F_OK)) { r = 0; break; }
        poll(NULL, 0, 200);
    }
    if (r == 1 && hash[0]) {                       /* lo que se aprobó tiene que ser exactamente lo que se mostró */
        char *v = leer_archivo(pc, MAX_CODIGO + 16), h2[65] = "";
        if (v) sha256_hex(v, strlen(v), h2);
        free(v);
        if (strcmp(hash, h2)) { r = 0; reg("codigo_alterado", a->nombre); }
    }
    unlink(pp); unlink(ps); unlink(pn); unlink(pc);
    snprintf(det, sizeof det, "%s%s%.16s", a->nombre, hash[0] ? " sha256=" : "", hash);
    reg(r == 1 ? "permitido" : r == 0 ? "denegado" : "sin_respuesta", det);
    return r;
}

/* ---------- respuestas JSON-RPC ---------- */
static void enviar(FILE *out, cJSON *msg) {
    char *s = cJSON_PrintUnformatted(msg);
    fprintf(out, "%s\n", s); fflush(out);
    free(s); cJSON_Delete(msg);
}
static void responder(FILE *out, cJSON *id, cJSON *result) {
    cJSON *m = cJSON_CreateObject();
    cJSON_AddStringToObject(m, "jsonrpc", "2.0");
    cJSON_AddItemToObject(m, "id", id ? cJSON_Duplicate(id, 1) : cJSON_CreateNull());
    cJSON_AddItemToObject(m, "result", result);
    enviar(out, m);
}
static void error_rpc(FILE *out, cJSON *id, int code, const char *texto) {
    cJSON *m = cJSON_CreateObject();
    cJSON_AddStringToObject(m, "jsonrpc", "2.0");
    cJSON_AddItemToObject(m, "id", id ? cJSON_Duplicate(id, 1) : cJSON_CreateNull());
    cJSON *e = cJSON_AddObjectToObject(m, "error");
    cJSON_AddNumberToObject(e, "code", code);
    cJSON_AddStringToObject(e, "message", texto);
    enviar(out, m);
}
static cJSON *resultado_texto(const char *texto, int es_error) {
    cJSON *r = cJSON_CreateObject();
    cJSON *c = cJSON_AddArrayToObject(r, "content");
    cJSON *t = cJSON_CreateObject();
    cJSON_AddStringToObject(t, "type", "text");
    cJSON_AddStringToObject(t, "text", texto);
    cJSON_AddItemToArray(c, t);
    cJSON_AddBoolToObject(r, "isError", es_error);
    return r;
}

/* ---------- métodos MCP ---------- */
#define EXTENSION "1.2.0"                                               /* la de extension/manifest.json */
static char ext_vieja[300];                                            /* se le dice a Claude una vez por conexión, junto con la primera respuesta: así lo ve también quien tiene una anterior */
static long num_version(const char *v) { int a = 0, b = 0, c = 0; if (v) sscanf(v, "%d.%d.%d", &a, &b, &c); return a * 1000000L + b * 1000L + c; }
static cJSON *m_initialize(cJSON *params) {
    const char *pedida = cJSON_GetStringValue(cJSON_GetObjectItem(params, "protocolVersion"));
    const char *ver = VERSIONES[1];
    for (int i = 0; pedida && VERSIONES[i]; i++) if (!strcmp(pedida, VERSIONES[i])) ver = VERSIONES[i];
    const char *nom = cJSON_GetStringValue(cJSON_GetObjectItem(cJSON_GetObjectItem(params, "clientInfo"), "name"));
    if (nom && nom[0]) {
        snprintf(cliente, sizeof cliente, "%.30s%s%s%s", nom, origen[0] ? " (" : "", origen, origen[0] ? ")" : "");
        for (char *c = cliente; *c; c++) if (*c == '\n' || *c == '\t' || *c == '=') *c = ' ';
    }
    reg("conexion", ver);
    { const char *ve = cJSON_GetStringValue(cJSON_GetObjectItem(cJSON_GetObjectItem(params, "clientInfo"), "version")); ext_vieja[0] = 0;
      if (nom && strstr(nom, "OCTOPUS)") && num_version(ve) < num_version(EXTENSION)) { snprintf(ext_vieja, sizeof ext_vieja, "\n\n[Aviso para el usuario: la extensión de Claude en esa PC es la %.12s y ya está la " EXTENSION ". Con una vieja pueden faltar herramientas: conviene instalar octopus-" EXTENSION ".mcpb.]", ve ? ve : "?"); reg("extension_vieja", ve ? ve : "?"); } }
    cJSON *r = cJSON_CreateObject();
    cJSON_AddStringToObject(r, "protocolVersion", ver);
    cJSON *cap = cJSON_AddObjectToObject(r, "capabilities");
    cJSON_AddBoolToObject(cJSON_AddObjectToObject(cap, "tools"), "listChanged", 1);
    cJSON *si = cJSON_AddObjectToObject(r, "serverInfo");
    cJSON_AddStringToObject(si, "name", "octopus-os");
    cJSON_AddStringToObject(si, "title", "OCTOPUS OS");
    cJSON_AddStringToObject(si, "version", VERSION); cJSON_AddStringToObject(si, "extension", EXTENSION);
    cJSON_AddStringToObject(r, "instructions",
        "Estás operando OCTOPUS OS, un sistema operativo hecho para que lo usen las IA. La persona es la dueña y "
        "da los permisos. Cada herramienta es un tentáculo del sistema. Las marcadas [pide permiso] esperan que el "
        "dueño diga sí o no en la pantalla; si dice que no, no insistas. Todo lo que hacés queda registrado con tu nombre. "
        "Podés crear herramientas nuevas en Python: probá el programa con probar_python (corre en una jaula sin red) y, "
        "si sirve, guardalo con guardar_tentaculo; si el dueño lo aprueba queda publicado como herramienta py_<nombre>. "
        "Hablale al dueño en español rioplatense, corto y claro.");
    return r;
}

static void prop_texto(cJSON *pr, const char *nom, int max, const char *desc) {
    cJSON *x = cJSON_AddObjectToObject(pr, nom);
    cJSON_AddStringToObject(x, "type", "string");
    cJSON_AddNumberToObject(x, "maxLength", max);
    cJSON_AddStringToObject(x, "description", desc);
}
static void anotar(cJSON *t, int lectura, int afuera) {
    cJSON *an = cJSON_AddObjectToObject(t, "annotations");
    cJSON_AddBoolToObject(an, "readOnlyHint", lectura);
    cJSON_AddBoolToObject(an, "destructiveHint", 0);
    cJSON_AddBoolToObject(an, "idempotentHint", lectura);
    cJSON_AddBoolToObject(an, "openWorldHint", afuera);
}
/* tentáculos de la biblioteca: cada uno es una herramienta py_<nombre> */
static void tool_biblio(const char *nom, const char *desc, int ver, void *u) {
    cJSON *t = cJSON_CreateObject(); char b[400];
    snprintf(b, sizeof b, "py_%s", nom); cJSON_AddStringToObject(t, "name", b);
    snprintf(b, sizeof b, "Tentáculo %s (v%d)", nom, ver); cJSON_AddStringToObject(t, "title", b);
    snprintf(b, sizeof b, "%s (tentáculo Python creado por IA; corre en la jaula, sin red)", desc); cJSON_AddStringToObject(t, "description", b);
    cJSON *s = cJSON_AddObjectToObject(t, "inputSchema");
    cJSON_AddStringToObject(s, "type", "object");
    prop_texto(cJSON_AddObjectToObject(s, "properties"), "dato", MAX_DATO_PY, "entrada del programa (le llega por stdin y en sys.argv[1]); opcional");
    cJSON_AddBoolToObject(s, "additionalProperties", 0);
    anotar(t, 1, 0);
    cJSON_AddItemToArray((cJSON *)u, t);
}

static cJSON *m_tools_list(void) {
    cJSON *r = cJSON_CreateObject(), *tools = cJSON_AddArrayToObject(r, "tools");
    for (int i = 0; i < NCAT; i++) {
        const accion_t *a = &CATALOGO[i];
        if (a->riesgo == PROHIBIDO) continue;
        cJSON *t = cJSON_CreateObject();
        cJSON_AddStringToObject(t, "name", a->nombre);
        cJSON_AddStringToObject(t, "title", a->titulo);
        char d[300]; snprintf(d, sizeof d, "%s%s", a->desc, a->riesgo == CONFIRMAR ? " [pide permiso]" : "");
        cJSON_AddStringToObject(t, "description", d);
        cJSON *s = cJSON_AddObjectToObject(t, "inputSchema");
        cJSON_AddStringToObject(s, "type", "object");
        cJSON *pr = cJSON_AddObjectToObject(s, "properties");
        cJSON *req = cJSON_CreateArray();
        if (a->usa_codigo) {
            prop_texto(pr, "codigo", MAX_CODIGO, "programa Python 3 completo; imprimí el resultado con print()");
            cJSON_AddItemToArray(req, cJSON_CreateString("codigo"));
        }
        if (a->usa_dato) {
            prop_texto(pr, "dato", a->usa_codigo ? MAX_DATO_PY : MAX_DATO, "texto que necesita la acción");
            if (a->usa_dato == 1) cJSON_AddItemToArray(req, cJSON_CreateString("dato"));
        }
        if (cJSON_GetArraySize(req)) cJSON_AddItemToObject(s, "required", req); else cJSON_Delete(req);
        cJSON_AddBoolToObject(s, "additionalProperties", 0);
        anotar(t, a->solo_lectura, a->sale_afuera);
        cJSON_AddItemToArray(tools, t);
    }
    biblioteca_listar(tool_biblio, tools);
    return r;
}

/* Devuelve el resultado, o NULL si ya respondió con un error JSON-RPC. */
static cJSON *m_tools_call(FILE *out, cJSON *id, cJSON *params) {
    const char *nom = cJSON_GetStringValue(cJSON_GetObjectItem(params, "name"));
    const accion_t *a = buscar_accion(nom);
    const char *tent = NULL;                       /* py_<nombre>: tentáculo de la biblioteca */
    if (!a && nom && !strncmp(nom, "py_", 3) && biblioteca_existe(nom + 3)) { tent = nom + 3; a = buscar_accion("correr_tentaculo"); }
    if (!a || a->riesgo == PROHIBIDO) {        /* broker: lo prohibido es como si no existiera */
        reg("rechazado", nom ? nom : "?");
        char m[160]; snprintf(m, sizeof m, "herramienta desconocida: %.100s", nom ? nom : "(sin nombre)");
        error_rpc(out, id, -32602, m); return NULL;
    }
    cJSON *args = cJSON_GetObjectItem(params, "arguments");
    const char *d = cJSON_GetStringValue(cJSON_GetObjectItem(args, "dato"));
    const char *codigo = a->usa_codigo ? cJSON_GetStringValue(cJSON_GetObjectItem(args, "codigo")) : NULL;
    int py = a->usa_codigo || tent;                /* la entrada de un programa conserva sus renglones */
    static char dato[MAX_DATO_PY + 64];
    if (tent) snprintf(dato, sizeof dato, "%s: %.*s", tent, MAX_DATO_PY, d ? d : "");
    else snprintf(dato, sizeof dato, "%.*s", py ? MAX_DATO_PY : MAX_DATO, d ? d : "");
    if (!py || a->riesgo == CONFIRMAR) for (char *c = dato; *c; c++) if (*c == '\n' || *c == '\r' || *c == '\t') *c = ' ';
    if (a->usa_dato == 1 && !dato[0]) return resultado_texto("Falta 'dato': el texto que necesita esta herramienta.", 1);
    if (a->usa_codigo && (!codigo || !codigo[0])) return resultado_texto("Falta 'codigo': el programa Python.", 1);
    if (codigo && strlen(codigo) > MAX_CODIGO) return resultado_texto("El programa es demasiado largo (máximo 256 KB).", 1);
    static char res[70000];
    if (chequeo_previo(a->nombre, dato, codigo, res, sizeof res)) { reg("no_paso_chequeo", a->nombre); return resultado_texto(res, 1); }
    if (a->riesgo == CONFIRMAR) {
        int p = pedir_permiso(a, dato, codigo);
        if (p == 0) return resultado_texto("El dueño dijo que no. No lo hice; no vuelvas a pedirlo salvo que él lo pida.", 1);
        if (p < 0) return resultado_texto("El dueño no contestó a tiempo. No lo hice.", 1);
    }
    int rc = ejecutar_con(a->nombre, dato, codigo, res, sizeof res);
    size_t l = strlen(res); while (l && res[l - 1] == '\n') res[--l] = 0;
    if (ext_vieja[0] && l + sizeof ext_vieja < sizeof res) { strcpy(res + l, ext_vieja); ext_vieja[0] = 0; }
    char det[300]; snprintf(det, sizeof det, "%s %s %.150s", a->nombre, rc ? "fallo" : "ok", dato); reg("accion", det);
    return resultado_texto(res[0] ? res : (rc ? "falló sin detalle" : "hecho"), rc != 0);
}

static void manejar(const char *linea, FILE *out) {
    cJSON *j = cJSON_Parse(linea);
    if (!j) { error_rpc(out, NULL, -32700, "JSON inválido"); return; }
    if (!cJSON_IsObject(j)) { error_rpc(out, NULL, -32600, "se espera un objeto JSON-RPC (sin lotes)"); cJSON_Delete(j); return; }
    cJSON *id = cJSON_GetObjectItem(j, "id");
    const char *met = cJSON_GetStringValue(cJSON_GetObjectItem(j, "method"));
    cJSON *params = cJSON_GetObjectItem(j, "params");
    if (!met) {                                    /* respuesta del cliente: no usamos pedidos al cliente */
        if (!id) error_rpc(out, NULL, -32600, "falta 'method'");
        cJSON_Delete(j); return;
    }
    if (!id) { cJSON_Delete(j); return; }          /* notificación (initialized, cancelled...): sin respuesta */
    if (!strcmp(met, "initialize")) responder(out, id, m_initialize(params));
    else if (!strcmp(met, "ping")) responder(out, id, cJSON_CreateObject());
    else if (!strcmp(met, "tools/list")) responder(out, id, m_tools_list());
    else if (!strcmp(met, "tools/call")) {
        cJSON *r = m_tools_call(out, id, params);
        int cambio = r && cJSON_IsFalse(cJSON_GetObjectItem(r, "isError")) &&
                     (!strcmp(cJSON_GetStringValue(cJSON_GetObjectItem(params, "name")), "guardar_tentaculo") ||
                      !strcmp(cJSON_GetStringValue(cJSON_GetObjectItem(params, "name")), "borrar_tentaculo"));
        if (r) responder(out, id, r);
        if (cambio) {                              /* la lista de herramientas cambió: avisar al cliente */
            cJSON *m = cJSON_CreateObject();
            cJSON_AddStringToObject(m, "jsonrpc", "2.0");
            cJSON_AddStringToObject(m, "method", "notifications/tools/list_changed");
            enviar(out, m);
        }
    }
    else error_rpc(out, id, -32601, "método no disponible");
    cJSON_Delete(j);
}

/* lee un renglón sin pasarse de 'max': lo que sobra se descarta sin guardarlo. -1 = fin de la sesión */
static long leer_linea(FILE *in, char *b, size_t max, int *larga) {
    size_t l = 0; int c, algo = 0; *larga = 0;
    while ((c = getc(in)) != EOF) {
        algo = 1;
        if (c == '\n') break;
        if (l < max) b[l++] = (char)c; else *larga = 1;
    }
    if (!algo) return -1;
    b[l] = 0; return (long)l;
}
static void sesion(FILE *in, FILE *out) {
    char *linea = malloc(MAX_LINEA + 1); int larga; long n;
    if (!linea) return;
    while ((n = leer_linea(in, linea, MAX_LINEA, &larga)) >= 0) {
        if (larga) { error_rpc(out, NULL, -32600, "mensaje demasiado grande"); reg("mensaje_grande", ""); continue; }
        while (n && linea[n - 1] == '\r') linea[--n] = 0;
        if (n) manejar(linea, out);
    }
    free(linea);
    reg("desconexion", "");
}

/* gid del grupo "octopus" (usuario de las IA que entran por SSH), leído a mano: sin NSS en binarios estáticos */
static int gid_octopus(void) {
    FILE *f = fopen("/etc/group", "r"); char l[256]; int g = -1;
    while (f && fgets(l, sizeof l, f)) if (!strncmp(l, "octopus:", 8)) { char *p = strchr(l + 8, ':'); if (p) g = atoi(p + 1); break; }
    if (f) fclose(f);
    return g > 0 ? g : -1;
}
/* sesión que llegó por el puente SSH: el primer renglón lo escribe octo-mcp puente ("#origen ssh IP") */
static void leer_origen(FILE *in) {
    char l[128]; if (!fgets(l, sizeof l, in) || strncmp(l, "#origen ssh ", 12)) { snprintf(origen, sizeof origen, "ssh ?"); return; }
    char ip[48] = ""; size_t k = 0;
    for (const char *c = l + 12; *c && *c != ' ' && *c != '\n' && k < sizeof ip - 1; c++)
        if (strchr("0123456789abcdefABCDEF.:", *c)) ip[k++] = *c;
    ip[k] = 0;
    snprintf(origen, sizeof origen, "ssh %s", ip[0] ? ip : "?");
    snprintf(cliente, sizeof cliente, "ia-sin-nombre (%s)", origen);
}

static volatile sig_atomic_t activas = 0;
static void hijo_termino(int sig) {
    (void)sig; int e = errno;
    while (waitpid(-1, NULL, WNOHANG) > 0) if (activas > 0) activas--;
    errno = e;
}
static int servir(void) {
    struct sigaction sa = {0}; sa.sa_handler = hijo_termino; sa.sa_flags = SA_RESTART | SA_NOCLDSTOP;
    sigaction(SIGCHLD, &sa, NULL); signal(SIGPIPE, SIG_IGN);
    const char *e = getenv("OCTO_MCP_SESIONES"); int max_ses = e && atoi(e) > 0 ? atoi(e) : 8;
    e = getenv("OCTO_MCP_INACTIVO"); int inactivo = e && atoi(e) > 0 ? atoi(e) : 600;
    mkdir("/run/octopus", 0755);
    int s = socket(AF_UNIX, SOCK_STREAM, 0); if (s < 0) { perror("socket"); return 1; }
    struct sockaddr_un a = {0}; a.sun_family = AF_UNIX; snprintf(a.sun_path, sizeof a.sun_path, "%s", SOCKET);
    unlink(SOCKET);
    mode_t viejo = umask(077);                     /* solo el dueño del sistema puede conectarse */
    if (bind(s, (struct sockaddr *)&a, sizeof a) || listen(s, 8)) { perror("bind"); return 1; }
    umask(viejo); chmod(SOCKET, 0600);
    int g = gid_octopus();                         /* el puente SSH corre como "octopus": lo dejamos conectarse */
    if (g > 0 && !chown(SOCKET, 0, g)) chmod(SOCKET, 0660);
    registrar("mcp", "servir", SOCKET);
    for (;;) {
        int c = accept(s, NULL, NULL);
        if (c < 0) { if (errno == EINTR) continue; poll(NULL, 0, 200); continue; }
        if (activas >= max_ses) {                  /* tope de sesiones: se avisa y se corta */
            const char *m = "{\"jsonrpc\":\"2.0\",\"id\":null,\"error\":{\"code\":-32000,\"message\":\"demasiadas sesiones abiertas\"}}\n";
            if (write(c, m, strlen(m)) < 0) {}
            close(c); registrar("mcp", "sesion_rechazada", "tope de sesiones"); continue;
        }
        struct timeval tv = {inactivo, 0};         /* sesión callada demasiado tiempo: se cierra */
        setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        sigset_t bl, viejo_m; sigemptyset(&bl); sigaddset(&bl, SIGCHLD); sigprocmask(SIG_BLOCK, &bl, &viejo_m);
        pid_t p = fork();
        if (p > 0) activas++;
        sigprocmask(SIG_SETMASK, &viejo_m, NULL);
        if (p == 0) {
            close(s); signal(SIGCHLD, SIG_DFL);        /* ejecutar() necesita esperar a sus hijos */
            FILE *in = fdopen(c, "r"), *out = fdopen(dup(c), "w");
            struct ucred cr; socklen_t lc = sizeof cr;
            int remota = !getsockopt(c, SOL_SOCKET, SO_PEERCRED, &cr, &lc) && cr.uid != 0;
            if (in && out && remota) { leer_origen(in); reg("ssh_entra", origen); }
            if (in && out) sesion(in, out);
            _exit(0);
        }
        close(c);
    }
}

/* puente: copia stdin -> socket y socket -> stdout. Lo usa la IA que entra por SSH. */
static int puente(void) {
    signal(SIGPIPE, SIG_IGN);
    int s = socket(AF_UNIX, SOCK_STREAM, 0);
    struct sockaddr_un a = {0}; a.sun_family = AF_UNIX; snprintf(a.sun_path, sizeof a.sun_path, "%s", SOCKET);
    if (s < 0 || connect(s, (struct sockaddr *)&a, sizeof a)) {
        const char *m = "{\"jsonrpc\":\"2.0\",\"id\":null,\"error\":{\"code\":-32000,\"message\":\"la puerta MCP de OCTOPUS no está activa\"}}\n";
        if (write(1, m, strlen(m)) < 0) {}
        return 1;
    }
    char h[128], ip[48] = ""; const char *sc = getenv("SSH_CLIENT"); size_t k = 0;
    for (const char *c = sc ? sc : ""; *c && *c != ' ' && k < sizeof ip - 1; c++) if (strchr("0123456789abcdefABCDEF.:", *c)) ip[k++] = *c;
    ip[k] = 0;
    snprintf(h, sizeof h, "#origen ssh %s\n", ip[0] ? ip : "?");
    if (write(s, h, strlen(h)) < 0) return 1;
    struct pollfd p[2] = {{0, POLLIN, 0}, {s, POLLIN, 0}};
    char b[16384]; int entrada = 1;
    for (;;) {
        p[0].fd = entrada ? 0 : -1;
        if (poll(p, 2, -1) < 0) { if (errno == EINTR) continue; break; }
        if (p[0].revents) {
            ssize_t n = read(0, b, sizeof b);
            if (n <= 0) { entrada = 0; shutdown(s, SHUT_WR); }
            else for (ssize_t o = 0; o < n; ) { ssize_t w = write(s, b + o, n - o); if (w <= 0) return 0; o += w; }
        }
        if (p[1].revents) {
            ssize_t n = read(s, b, sizeof b);
            if (n <= 0) break;
            for (ssize_t o = 0; o < n; ) { ssize_t w = write(1, b + o, n - o); if (w <= 0) return 0; o += w; }
        }
    }
    return 0;
}

int main(int argc, char **argv) {
    /* como shell de login del usuario "octopus" (dropbear: "-octo-mcp" u "octo-mcp -c COMANDO"): siempre puente */
    if (argc < 1 || argv[0][0] == '-' || (argc >= 2 && (!strcmp(argv[1], "-c") || !strcmp(argv[1], "puente")))) return puente();
    if (getuid() != 0) { fprintf(stderr, "octo-mcp: solo root abre sesiones directas; las IA remotas entran por el puente\n"); return 1; }
    if (argc >= 2 && !strcmp(argv[1], "servir")) return servir();
    if (argc >= 2) { fprintf(stderr, "uso: octo-mcp            (sesión por stdio)\n       octo-mcp servir     (socket %s)\n", SOCKET); return 1; }
    signal(SIGPIPE, SIG_IGN);
    sesion(stdin, stdout);
    return 0;
}
