/* octo-cloud: tentáculo nube de OCTOPUS OS (opcional).
 * - ask:       envía una conversación a una IA externa compatible con OpenAI (Groq, OpenRouter, propia)
 * - notificar: envía un aviso a ntfy.sh (gratis, sin cuenta)
 * - hora:      ajusta el reloj si el de la BIOS está muy atrasado (necesario para validar HTTPS)
 * Todo sale cifrado por HTTPS (BearSSL) y validado contra los certificados raíz de la imagen.
 * Configuración: /run/octopus/config.txt (clave=valor), escrita por octo-shell.
 * Entrada de ask (stdin): bloques "@@system", "@@user", "@@assistant" seguidos de su texto. */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include "bearssl.h"
#include "ta.h"

static char cfg[32][2][256];
static int ncfg;
static const char *get(const char *k, const char *def) {
    for (int i = 0; i < ncfg; i++) if (!strcmp(cfg[i][0], k) && cfg[i][1][0]) return cfg[i][1];
    return def;
}
static void load_cfg(void) {
    FILE *f = fopen("/run/octopus/config.txt", "r"); char l[600];
    while (f && ncfg < 32 && fgets(l, sizeof l, f)) {
        l[strcspn(l, "\r\n")] = 0;
        char *e = strchr(l, '='); if (!e) continue; *e = 0;
        snprintf(cfg[ncfg][0], 256, "%s", l); snprintf(cfg[ncfg][1], 256, "%s", e + 1); ncfg++;
    }
    if (f) fclose(f);
}

/* ---------- DNS (mismo método que octo-net) ---------- */
static int dns_a(uint32_t server, const char *host, uint32_t *out) {
    uint8_t q[512] = {0}, r[1500];
    q[0] = 0x4f; q[1] = 0x43; q[2] = 1; q[5] = 1;
    int n = 12; char h[256]; snprintf(h, sizeof h, "%s", host);
    char *sv; for (char *s = strtok_r(h, ".", &sv); s; s = strtok_r(0, ".", &sv)) { size_t l = strlen(s); q[n++] = (uint8_t)l; memcpy(q + n, s, l); n += (int)l; }
    q[n++] = 0; q[n++] = 0; q[n++] = 1; q[n++] = 0; q[n++] = 1;
    for (int t = 0; t < 2; t++) {
        int s = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
        struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons(53), .sin_addr.s_addr = server};
        sendto(s, q, (size_t)n, 0, (struct sockaddr *)&to, sizeof to);
        struct pollfd pf = {s, POLLIN, 0};
        if (poll(&pf, 1, 2500) <= 0) { close(s); continue; }
        ssize_t m = recv(s, r, sizeof r, 0); close(s);
        if (m < 12 || (r[3] & 15)) return -1;
        int an = r[6] << 8 | r[7], p = n;
        for (int i = 0; i < an && p + 12 <= m; i++) {
            if ((r[p] & 0xC0) == 0xC0) p += 2; else { while (p < m && r[p]) p += r[p] + 1; p++; }
            int type = r[p] << 8 | r[p + 1], len = r[p + 8] << 8 | r[p + 9];
            p += 10;
            if (type == 1 && len == 4) { memcpy(out, r + p, 4); return 0; }
            p += len;
        }
        return -1;
    }
    return -1;
}
static int resolve(const char *host, uint32_t *ip) {
    char l[128]; uint32_t s[3] = {0}; int n = 0;
    FILE *f = fopen("/etc/resolv.conf", "r");
    while (f && n < 1 && fgets(l, sizeof l, f)) { char a[64]; if (sscanf(l, "nameserver %63s", a) == 1) inet_pton(AF_INET, a, &s[n++]); }
    if (f) fclose(f);
    inet_pton(AF_INET, "1.1.1.1", &s[1]); inet_pton(AF_INET, "8.8.8.8", &s[2]);
    for (int i = 0; i < 3; i++) if (s[i] && !dns_a(s[i], host, ip)) return 0;
    return -1;
}
static int tcp_connect(const char *host, int port) {
    uint32_t ip;
    if (resolve(host, &ip)) return -1;
    int s = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    struct timeval tv = {20, 0};
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons((uint16_t)port), .sin_addr.s_addr = ip};
    if (connect(s, (struct sockaddr *)&to, sizeof to)) { close(s); return -2; }
    return s;
}

/* ---------- HTTPS ---------- */
static int sock_read(void *ctx, unsigned char *b, size_t n) { for (;;) { ssize_t r = read(*(int *)ctx, b, n); if (r <= 0) { if (r < 0 && errno == EINTR) continue; return -1; } return (int)r; } }
static int sock_write(void *ctx, const unsigned char *b, size_t n) { for (;;) { ssize_t r = write(*(int *)ctx, b, n); if (r <= 0) { if (r < 0 && errno == EINTR) continue; return -1; } return (int)r; } }

static char *resp;
static size_t resp_len;
static int https(const char *host, const char *req, size_t req_len, char *err, size_t errn) {
    int fd = tcp_connect(host, 443);
    if (fd < 0) { snprintf(err, errn, fd == -1 ? "no pude resolver %s (¿hay Internet?)" : "no pude conectar con %s", host); return -1; }
    static br_ssl_client_context sc; static br_x509_minimal_context xc; static unsigned char iobuf[BR_SSL_BUFSIZE_BIDI];
    br_ssl_client_init_full(&sc, &xc, TAs, TAs_NUM);
    br_ssl_engine_set_buffer(&sc.eng, iobuf, sizeof iobuf, 1);
    br_ssl_client_reset(&sc, host, 0);
    br_sslio_context io;
    br_sslio_init(&io, &sc.eng, sock_read, &fd, sock_write, &fd);
    if (br_sslio_write_all(&io, req, req_len) || br_sslio_flush(&io)) goto fail;
    size_t cap = 1 << 16; resp = malloc(cap); resp_len = 0;
    for (;;) {
        if (resp_len + 4096 > cap) { cap *= 2; resp = realloc(resp, cap); }
        int r = br_sslio_read(&io, resp + resp_len, 4096);
        if (r < 0) break;
        resp_len += (size_t)r;
    }
    resp[resp_len] = 0;
    close(fd);
    int e = br_ssl_engine_last_error(&sc.eng);
    if (resp_len == 0) { snprintf(err, errn, "la conexión segura falló (código %d%s)", e, e == BR_ERR_X509_EXPIRED ? ": revisá la fecha y hora" : ""); return -1; }
    return 0;
fail:
    close(fd);
    e = br_ssl_engine_last_error(&sc.eng);
    snprintf(err, errn, "la conexión segura falló (código %d%s)", e, e == BR_ERR_X509_EXPIRED ? ": revisá la fecha y hora" : e == BR_ERR_X509_NOT_TRUSTED ? ": certificado no confiable" : "");
    return -1;
}
/* Separa encabezados y cuerpo; resuelve "chunked". Devuelve el código HTTP. */
static int http_body(char **body) {
    char *b = strstr(resp, "\r\n\r\n");
    int code = 0;
    sscanf(resp, "HTTP/1.%*d %d", &code);
    if (!b) { *body = resp + resp_len; return code; }
    *b = 0; b += 4;
    if (strcasestr(resp, "transfer-encoding: chunked")) {
        char *in = b, *out = b;
        for (;;) {
            unsigned long n = strtoul(in, &in, 16);
            in = strstr(in, "\r\n"); if (!in || !n) break;
            in += 2; memmove(out, in, n); out += n; in += n + 2;
        }
        *out = 0;
    }
    *body = b;
    return code;
}

/* ---------- JSON mínimo ---------- */
static void jesc(FILE *o, const char *s) {
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') fprintf(o, "\\%c", c);
        else if (c == '\n') fputs("\\n", o);
        else if (c == '\r') {}
        else if (c == '\t') fputs("\\t", o);
        else if (c < 0x20) fprintf(o, "\\u%04x", c);
        else fputc(c, o);
    }
}
/* Busca "clave":"..." después de 'from' y lo decodifica a UTF-8 en out. */
static int jstr(const char *from, const char *key, char *out, size_t n) {
    char pat[64]; snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *p = strstr(from, pat);
    if (!p) return -1;
    p += strlen(pat);
    while (*p == ' ' || *p == ':' || *p == '\n' || *p == '\r' || *p == '\t') p++;
    if (*p != '"') return -1;
    p++;
    size_t k = 0;
    while (*p && *p != '"' && k + 4 < n) {
        if (*p == '\\') {
            p++;
            if (*p == 'n') out[k++] = '\n'; else if (*p == 't') out[k++] = ' ';
            else if (*p == 'u') {
                unsigned cp = (unsigned)strtoul((char[5]){p[1], p[2], p[3], p[4], 0}, 0, 16); p += 4;
                if (cp >= 0xD800 && cp < 0xDC00 && p[1] == '\\' && p[2] == 'u') { unsigned lo = (unsigned)strtoul((char[5]){p[3], p[4], p[5], p[6], 0}, 0, 16); cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00); p += 6; }
                if (cp < 0x80) out[k++] = (char)cp;
                else if (cp < 0x800) { out[k++] = (char)(0xC0 | cp >> 6); out[k++] = (char)(0x80 | (cp & 63)); }
                else if (cp < 0x10000) { out[k++] = (char)(0xE0 | cp >> 12); out[k++] = (char)(0x80 | (cp >> 6 & 63)); out[k++] = (char)(0x80 | (cp & 63)); }
                else out[k++] = '?';
            } else if (*p == 'r') {} else out[k++] = *p;
            p++;
        } else out[k++] = *p++;
    }
    out[k] = 0;
    return 0;
}

/* ---------- comandos ---------- */
static int ask(void) {
    const char *prov = get("ia_proveedor", "groq");
    const char *host = "api.groq.com", *path = "/openai/v1/chat/completions", *model = "openai/gpt-oss-20b";
    if (!strcmp(prov, "openrouter")) { host = "openrouter.ai"; path = "/api/v1/chat/completions"; model = "openrouter/free"; }
    else if (!strcmp(prov, "nvidia") || !strcmp(prov, "nemotron")) { host = "integrate.api.nvidia.com"; path = "/v1/chat/completions"; model = "nvidia/nvidia-nemotron-nano-9b-v2"; }
    host = get("ia_host", host); path = get("ia_ruta", path); model = get("ia_modelo", model);
    const char *key = get("ia_clave", "");
    if (!key[0]) { printf("No hay clave de IA configurada. Escribí: ia clave TU_CLAVE\n"); return 2; }
    char *body = NULL; size_t blen = 0;
    FILE *o = open_memstream(&body, &blen);
    const char *js = getenv("OCTO_CLOUD_JSON"), *mx = getenv("OCTO_CLOUD_MAX");   /* octo-agent: respuesta en JSON */
    fprintf(o, "{\"model\":\""); jesc(o, model); fprintf(o, "\",\"max_tokens\":%s,", mx && mx[0] ? mx : get("ia_max_tokens", "1200"));
    if (js && js[0] == '1') { fprintf(o, "\"response_format\":{\"type\":\"json_object\"},\"temperature\":0.2,"); if (strstr(model, "gpt-oss")) fprintf(o, "\"reasoning_effort\":\"low\","); }
    fprintf(o, "\"messages\":[");
    char line[4096], role[16] = ""; int first = 1, open = 0;
    while (fgets(line, sizeof line, stdin)) {
        if (!strncmp(line, "@@", 2)) {
            if (open) fprintf(o, "\"}");
            snprintf(role, sizeof role, "%.*s", (int)strcspn(line + 2, "\r\n"), line + 2);
            fprintf(o, "%s{\"role\":\"%s\",\"content\":\"", first ? "" : ",", role);
            first = 0; open = 1;
            continue;
        }
        if (open) jesc(o, line);
    }
    if (open) fprintf(o, "\"}");
    fprintf(o, "]}");
    fclose(o);
    char *req = NULL; size_t rlen = 0;
    o = open_memstream(&req, &rlen);
    fprintf(o, "POST %s HTTP/1.1\r\nHost: %s\r\nAuthorization: Bearer %s\r\nContent-Type: application/json\r\nUser-Agent: OCTOPUS-OS/0.3\r\nAccept: application/json\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n%s", path, host, key, blen, body);
    fclose(o);
    char err[200];
    if (https(host, req, rlen, err, sizeof err)) { printf("No pude consultar la IA: %s.\n", err); return 1; }
    char *b; int code = http_body(&b);
    static char out[196608];   /* una ventana HTML entera entra */
    const char *msg = strstr(b, "\"message\"");
    if (code == 200 && msg && !jstr(msg, "content", out, sizeof out) && out[0]) { printf("%s\n", out); return 0; }
    if (!jstr(b, "message", out, sizeof out)) printf("La IA respondió con error %d: %s\n", code, out);
    else printf("La IA respondió con error %d.\n", code);
    return 1;
}

static int notificar(const char *text) {
    const char *topic = get("ntfy_tema", "");
    if (!topic[0]) { printf("Configurá primero un tema: notificar tema NOMBRE-SECRETO\n"); return 2; }
    const char *mail = get("ntfy_mail", "");
    char req[4096];
    int n = snprintf(req, sizeof req, "POST /%s HTTP/1.1\r\nHost: ntfy.sh\r\nTitle: OCTOPUS\r\nTags: octopus\r\nUser-Agent: OCTOPUS-OS/0.3\r\n%s%s%sContent-Length: %zu\r\nConnection: close\r\n\r\n%s",
                     topic, mail[0] ? "Email: " : "", mail, mail[0] ? "\r\n" : "", strlen(text), text);
    char err[200];
    if (https("ntfy.sh", req, (size_t)n, err, sizeof err)) { printf("No pude notificar: %s.\n", err); return 1; }
    char *b; int code = http_body(&b);
    if (code == 200) { printf("Aviso enviado al tema %s.\n", topic); return 0; }
    printf("ntfy respondió con error %d.\n", code);
    return 1;
}

/* Hora desde el encabezado Date de una web (HTTP simple): si el reloj está antes de 2025, al pedirla («hora ya») o al conectarse («hora auto», que solo toca si está corrido más de un minuto).
 * Windows guarda la hora LOCAL en el reloj de la placa y OCTOPUS la lee como universal: queda corrida justo la zona horaria. Eso se anota en reloj-local para acomodarlo al arrancar, sin internet.
 * Al reloj de la placa no se le escribe: en una PC con Windows, Windows quedaría corrido. */
static int hora_ya, hora_auto;
static void anotar_corrimiento(time_t bien, time_t tenia) {
    struct tm l; localtime_r(&bien, &l); long z = l.tm_gmtoff, d = (long)(tenia - bien); const char *D = access("/data/octopus", F_OK) ? "/run/octopus" : "/data/octopus"; char p[80]; snprintf(p, sizeof p, "%s/reloj-local", D);
    if (z && labs(d - z) < 600) { FILE *f = fopen(p, "w"); if (f) { fputs("Windows guarda la hora local\n", f); fclose(f); } }
    else if (z && labs(d + z) < 600) unlink(p);                        /* ya estaba anotado y ahora sobra: el reloj pasó a hora universal */
}
static int hora(void) {
    time_t t = time(0);
    struct tm tm; gmtime_r(&t, &tm);
    if (!hora_ya && !hora_auto && tm.tm_year + 1900 >= 2025) return 0;
    int fd = tcp_connect("example.com", 80);
    if (fd < 0) { printf("No pude poner en hora el reloj: no hay Internet.\n"); return 1; }
    const char *r = "HEAD / HTTP/1.1\r\nHost: example.com\r\nConnection: close\r\n\r\n";
    if (write(fd, r, strlen(r)) < 0) { close(fd); return 1; }
    char b[2048] = ""; ssize_t n = read(fd, b, sizeof b - 1); close(fd);
    if (n <= 0) return 1;
    b[n] = 0;
    char *d = strcasestr(b, "\ndate:");
    if (!d) return 1;
    struct tm g = {0};
    if (!strptime(d + 6, " %a, %d %b %Y %H:%M:%S GMT", &g)) return 1;
    struct timeval tv = {timegm(&g), 0}; t = time(0);
    if (hora_auto && labs((long)(t - tv.tv_sec)) <= 60) return 0;
    anotar_corrimiento(tv.tv_sec, t);
    if (settimeofday(&tv, 0)) return 1;
    printf("Reloj corregido desde Internet.\n");
    return 0;
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    load_cfg();
    if (argc > 1 && !strcmp(argv[1], "ask")) { hora(); return ask(); }
    if (argc > 2 && !strcmp(argv[1], "notificar")) { hora(); return notificar(argv[2]); }
    if (argc > 1 && !strcmp(argv[1], "hora")) { hora_auto = argc > 2 && !strcmp(argv[2], "auto"); hora_ya = argc > 2 && !hora_auto; return hora(); }
    fprintf(stderr, "uso: octo-cloud ask | notificar TEXTO | hora\n");
    return 2;
}
