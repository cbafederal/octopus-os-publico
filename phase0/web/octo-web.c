/* octo-web: tentáculo de navegación web de OCTOPUS OS (navegador de texto).
 * get URL      : trae una página (http/https), la convierte a texto legible y numera sus enlaces.
 * buscar TEXTO : busca en la web (DuckDuckGo lite) y muestra los resultados como enlaces.
 * investigar TEXTO        : para la IA: busca y devuelve título, dirección y resumen de cada resultado, numerados
 * leer URL [QUÉ BUSCA]    : para la IA: baja una página (nunca de la red de la casa) y devuelve solo las partes que tienen que ver;
 *                           si es un PDF lo deja en /run/octopus/web-doc.pdf y sale con 10
 * filtrar QUÉ BUSCA       : lo mismo, sobre lo que ya está en /run/octopus/web-text.txt
 * Salidas:
 *   stdout                       -> texto para mostrar en la interfaz
 *   /run/octopus/web-links.txt   -> "N<TAB>url" por cada enlace (para el comando "ir N")
 *   /run/octopus/web-text.txt    -> texto plano de la página (para "resumir" con la IA)
 *   /run/octopus/web-url.txt     -> URL final (tras redirecciones) */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "bearssl.h"
#include "ta.h"

/* ---------- DNS + TCP (igual que octo-cloud) ---------- */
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
    if (inet_pton(AF_INET, host, ip) == 1) return 0;
    char l[128]; uint32_t s[3] = {0}; int n = 0;
    FILE *f = fopen("/etc/resolv.conf", "r");
    while (f && n < 1 && fgets(l, sizeof l, f)) { char a[64]; if (sscanf(l, "nameserver %63s", a) == 1) inet_pton(AF_INET, a, &s[n++]); }
    if (f) fclose(f);
    inet_pton(AF_INET, "1.1.1.1", &s[1]); inet_pton(AF_INET, "8.8.8.8", &s[2]);
    for (int i = 0; i < 3; i++) if (s[i] && !dns_a(s[i], host, ip)) return 0;
    return -1;
}
static int solo_publica;          /* leer para la IA: una página de afuera no puede mandarla a mirar el router ni esta máquina */
static int de_casa(uint32_t ip) { uint32_t h = ntohl(ip); return !(h >> 24) || (h >> 24) == 10 || (h >> 24) == 127 || (h >> 20) == 0xAC1 || (h >> 16) == 0xC0A8 || (h >> 16) == 0xA9FE || (h >> 22) == 0x191 || (h >> 28) >= 14; }
static int tcp_connect(const char *host, int port) {
    uint32_t ip;
    if (resolve(host, &ip)) return -1;
    if (solo_publica && de_casa(ip) && !getenv("OCTO_WEB_PRUEBA")) return -3;
    int s = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    struct timeval tv = {20, 0};
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons((uint16_t)port), .sin_addr.s_addr = ip};
    if (connect(s, (struct sockaddr *)&to, sizeof to)) { close(s); return -2; }
    return s;
}

/* ---------- parseo de URL ---------- */
typedef struct { int https; char host[256]; int port; char path[2048]; } url_t;
static int parse_url(const char *u, url_t *o) {
    memset(o, 0, sizeof *o);
    o->https = 1; o->port = 443;
    if (!strncmp(u, "http://", 7)) { o->https = 0; o->port = 80; u += 7; }
    else if (!strncmp(u, "https://", 8)) u += 8;
    else if (strstr(u, "://")) return -1;
    const char *slash = strchr(u, '/'), *colon = strchr(u, ':');
    const char *hend = slash ? slash : u + strlen(u);
    if (colon && colon < hend) { o->port = atoi(colon + 1); snprintf(o->host, sizeof o->host, "%.*s", (int)(colon - u), u); }
    else snprintf(o->host, sizeof o->host, "%.*s", (int)(hend - u), u);
    snprintf(o->path, sizeof o->path, "%s", slash ? slash : "/");
    return o->host[0] ? 0 : -1;
}
static void authority(const url_t *u, char *out, size_t n) {
    if ((u->https && u->port == 443) || (!u->https && u->port == 80)) snprintf(out, n, "%s", u->host);
    else snprintf(out, n, "%s:%d", u->host, u->port);
}
/* Resuelve href (posiblemente relativo) contra la página base */
static void resolve_href(const url_t *base, const char *href, char *out, size_t n) {
    char auth[280]; authority(base, auth, sizeof auth);
    while (*href == ' ') href++;
    if (!strncmp(href, "http://", 7) || !strncmp(href, "https://", 8)) { snprintf(out, n, "%s", href); return; }
    if (!strncmp(href, "//", 2)) { snprintf(out, n, "%s:%s", base->https ? "https" : "http", href); return; }
    const char *sch = base->https ? "https" : "http";
    if (href[0] == '/') { snprintf(out, n, "%s://%s%s", sch, auth, href); return; }
    if (href[0] == '#' || href[0] == 0) { snprintf(out, n, "%s://%s%s", sch, auth, base->path); return; }
    if (!strncmp(href, "mailto:", 7) || !strncmp(href, "javascript:", 11)) { snprintf(out, n, "%s", href); return; }
    char dir[2048]; snprintf(dir, sizeof dir, "%s", base->path);
    char *q = strpbrk(dir, "?#"); if (q) *q = 0;
    char *ls = strrchr(dir, '/'); if (ls) ls[1] = 0; else { dir[0] = '/'; dir[1] = 0; }
    snprintf(out, n, "%s://%s%s%s", sch, auth, dir, href);
}

/* ---------- descarga (sigue redirecciones) ---------- */
static char *g_resp; static size_t g_len, g_cuerpo;
static int fetch_once(const url_t *u, char *err, size_t errn) {
    int fd = tcp_connect(u->host, u->port);
    if (fd < 0) { snprintf(err, errn, fd == -1 ? "no pude encontrar %s" : fd == -3 ? "%s es de la red de la casa y eso no lo abro desde internet" : "no pude conectar con %s", u->host); return -1; }
    char req[4096];
    int rn = snprintf(req, sizeof req, "GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: OCTOPUS-OS/0.4 (navegador de texto)\r\nAccept: text/html,text/plain,application/pdf\r\nAccept-Language: es\r\nConnection: close\r\n\r\n", u->path, u->host);
    size_t cap = 1 << 16; g_resp = malloc(cap); g_len = 0;
    if (u->https) {
        static br_ssl_client_context sc; static br_x509_minimal_context xc; static unsigned char iobuf[BR_SSL_BUFSIZE_BIDI];
        br_ssl_client_init_full(&sc, &xc, TAs, TAs_NUM);
        br_ssl_engine_set_buffer(&sc.eng, iobuf, sizeof iobuf, 1);
        br_ssl_client_reset(&sc, u->host, 0);
        br_sslio_context io; br_sslio_init(&io, &sc.eng, (int (*)(void *, unsigned char *, size_t))read, &fd, (int (*)(void *, const unsigned char *, size_t))write, &fd);
        if (br_sslio_write_all(&io, req, (size_t)rn) || br_sslio_flush(&io)) { close(fd); int e = br_ssl_engine_last_error(&sc.eng); snprintf(err, errn, "conexión segura falló (código %d%s)", e, e == BR_ERR_X509_EXPIRED ? ": revisá fecha y hora" : ""); return -1; }
        for (;;) { if (g_len + 4096 > cap) { cap *= 2; g_resp = realloc(g_resp, cap); } int r = br_sslio_read(&io, g_resp + g_len, 4096); if (r < 0) break; g_len += (size_t)r; }
        int e = br_ssl_engine_last_error(&sc.eng);
        if (g_len == 0 && e) { close(fd); snprintf(err, errn, "conexión segura falló (código %d%s)", e, e == BR_ERR_X509_NOT_TRUSTED ? ": certificado no confiable" : ""); return -1; }
    } else {
        if (write(fd, req, (size_t)rn) < 0) { close(fd); snprintf(err, errn, "error de envío"); return -1; }
        for (;;) { if (g_len + 4096 > cap) { cap *= 2; g_resp = realloc(g_resp, cap); } ssize_t r = read(fd, g_resp + g_len, 4096); if (r <= 0) break; g_len += (size_t)r; }
    }
    close(fd);
    g_resp[g_len] = 0;
    return 0;
}
static int fetch(const char *start, url_t *final, char **body, char *err, size_t errn) {
    char cur[2560]; snprintf(cur, sizeof cur, "%s", start);
    for (int hop = 0; hop < 6; hop++) {
        if (parse_url(cur, final)) { snprintf(err, errn, "dirección inválida"); return -1; }
        if (fetch_once(final, err, errn)) return -1;
        int code = 0; sscanf(g_resp, "HTTP/1.%*d %d", &code);
        char *loc = strcasestr(g_resp, "\nlocation:");
        if (code >= 300 && code < 400 && loc) {
            loc += 10; while (*loc == ' ') loc++;
            char raw[2048]; snprintf(raw, sizeof raw, "%.*s", (int)strcspn(loc, "\r\n"), loc);
            resolve_href(final, raw, cur, sizeof cur);
            free(g_resp);
            continue;
        }
        char *b = strstr(g_resp, "\r\n\r\n");
        if (!b) { snprintf(err, errn, "respuesta vacía"); return -1; }
        *b = 0; b += 4; g_cuerpo = g_len - (size_t)(b - g_resp);
        if (strcasestr(g_resp, "transfer-encoding: chunked")) {
            char *in = b, *out = b;
            for (;;) { unsigned long nn = strtoul(in, &in, 16); in = strstr(in, "\r\n"); if (!in || !nn) break; in += 2; if (nn > g_len - (size_t)(in - g_resp)) nn = g_len - (size_t)(in - g_resp); memmove(out, in, nn); out += nn; in += nn + 2; }
            *out = 0; g_cuerpo = (size_t)(out - b);
        }
        if (code != 200) { snprintf(err, errn, "el sitio respondió %d", code); /* igual mostramos el cuerpo si hay */ }
        *body = b;
        return code == 200 ? 0 : 1;
    }
    snprintf(err, errn, "demasiadas redirecciones");
    return -1;
}

/* ---------- entidades HTML ---------- */
static int put_utf8(unsigned cp, char *o) {
    if (cp < 0x80) { o[0] = (char)cp; return 1; }
    if (cp < 0x800) { o[0] = (char)(0xC0 | cp >> 6); o[1] = (char)(0x80 | (cp & 63)); return 2; }
    if (cp < 0x10000) { o[0] = (char)(0xE0 | cp >> 12); o[1] = (char)(0x80 | (cp >> 6 & 63)); o[2] = (char)(0x80 | (cp & 63)); return 3; }
    o[0] = (char)(0xF0 | cp >> 18); o[1] = (char)(0x80 | (cp >> 12 & 63)); o[2] = (char)(0x80 | (cp >> 6 & 63)); o[3] = (char)(0x80 | (cp & 63)); return 4;
}
static int entity(const char *s, char *out, int *adv) {
    static const struct { const char *n; unsigned cp; } E[] = {
        {"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''}, {"nbsp", ' '},
        {"aacute", 0xE1}, {"eacute", 0xE9}, {"iacute", 0xED}, {"oacute", 0xF3}, {"uacute", 0xFA},
        {"Aacute", 0xC1}, {"Eacute", 0xC9}, {"Iacute", 0xCD}, {"Oacute", 0xD3}, {"Uacute", 0xDA},
        {"ntilde", 0xF1}, {"Ntilde", 0xD1}, {"uuml", 0xFC}, {"Uuml", 0xDC}, {"iquest", 0xBF}, {"iexcl", 0xA1},
        {"ndash", 0x2013}, {"mdash", 0x2014}, {"hellip", 0x2026}, {"laquo", 0xAB}, {"raquo", 0xBB},
        {"copy", 0xA9}, {"reg", 0xAE}, {"deg", 0xB0}, {"euro", 0x20AC}, {"middot", 0xB7}, {"bull", 0x2022},
        {"ldquo", 0x201C}, {"rdquo", 0x201D}, {"lsquo", 0x2018}, {"rsquo", 0x2019}, {"times", 0xD7}, {0, 0}};
    if (s[0] == '#') {
        unsigned cp = s[1] == 'x' || s[1] == 'X' ? (unsigned)strtoul(s + 2, 0, 16) : (unsigned)strtoul(s + 1, 0, 10);
        const char *semi = strchr(s, ';');
        if (!cp || !semi || semi - s > 9) return 0;
        *adv = (int)(semi - s) + 1;
        return put_utf8(cp, out);
    }
    for (int i = 0; E[i].n; i++) { size_t l = strlen(E[i].n); if (!strncmp(s, E[i].n, l) && s[l] == ';') { *adv = (int)l + 1; return put_utf8(E[i].cp, out); } }
    return 0;
}

/* Decodifica entidades de una cadena corta (para el título) */
static void decode_str(const char *in, char *out, size_t n) {
    size_t k = 0;
    for (const char *p = in; *p && k + 5 < n; ) {
        if (*p == '&') { char buf[8]; int adv = 0, nb = entity(p + 1, buf, &adv); if (nb) { for (int i = 0; i < nb && k + 1 < n; i++) out[k++] = buf[i]; p += 1 + adv; continue; } }
        out[k++] = *p++;
    }
    out[k] = 0;
}

/* ---------- HTML -> texto + enlaces ---------- */
static int tageq(const char *p, const char *name) { size_t l = strlen(name); return !strncasecmp(p, name, l) && !isalnum((unsigned char)p[l]); }

static void render(const char *html, const url_t *base) {
    FILE *links = fopen("/run/octopus/web-links.txt", "w");
    FILE *txt = fopen("/run/octopus/web-text.txt", "w");
    char title[300] = "";
    const char *p = html;
    int nl = 0, linkno = 0, space = 0;
    char linkbuf[300]; int inlink = 0, lb = 0; char linkhref[2560] = "";
    #define EMIT(c) do { putchar(c); if (txt) fputc(c, txt); } while (0)
    #define NEWLINE() do { if (nl < 2) { EMIT('\n'); nl++; } space = 0; } while (0)
    #define TEXTCH(c) do {         if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {             if (inlink) { if (lb > 0 && linkbuf[lb - 1] != ' ' && lb < 290) linkbuf[lb++] = ' '; }             else if (!space && nl == 0) { EMIT(' '); space = 1; }         } else { if (inlink) { if (lb < 290) linkbuf[lb++] = (char)c; } else { EMIT(c); } nl = 0; space = 0; }     } while (0)

    while (*p) {
        if (*p == '<') {
            const char *t = p + 1;
            int close = *t == '/'; if (close) t++;
            if (tageq(t, "script") || tageq(t, "style") || tageq(t, "noscript")) {
                char end[16]; snprintf(end, sizeof end, "</%.*s", (int)strcspn(t, " >\t"), t);
                const char *e = strcasestr(p, end);
                const char *gt = e ? strchr(e, '>') : NULL;
                p = gt ? gt + 1 : p + strlen(p);
                continue;
            }
            if (tageq(t, "title") && !close) {
                const char *gt = strchr(p, '>'); const char *e = strcasestr(p, "</title");
                if (gt && e && e > gt) snprintf(title, sizeof title, "%.*s", (int)(e - gt - 1), gt + 1);
                const char *ec = e ? strchr(e, '>') : NULL;
                p = ec ? ec + 1 : (gt ? gt + 1 : html + strlen(html));
                continue;
            }
            if (tageq(t, "a")) {
                if (!close) {
                    const char *h = strcasestr(p, "href");
                    linkhref[0] = 0;
                    if (h && h < strchr(p, '>')) { h = strchr(h, '='); if (h) { h++; while (*h == ' ' || *h == '"' || *h == '\'') h++; snprintf(linkhref, sizeof linkhref, "%.*s", (int)strcspn(h, "\"'> \t"), h); } }
                    inlink = 1; lb = 0;
                } else if (inlink) {
                    linkbuf[lb] = 0; inlink = 0;
                    char *w = linkbuf; while (*w == ' ') w++;
                    if (*w && linkhref[0] && strncmp(linkhref, "javascript:", 11) && linkhref[0] != '#') {
                        char abs[2560]; resolve_href(base, linkhref, abs, sizeof abs);
                        linkno++;
                        printf("%s[%d]", w, linkno);
                        if (txt) fprintf(txt, "%s", w);
                        if (links) fprintf(links, "%d\t%s\n", linkno, abs);
                        nl = 0; space = 0;
                    } else if (*w) { for (char *c = w; *c; c++) EMIT(*c); nl = 0; }
                }
                { const char *gt = strchr(p, '>'); if (!gt) break; p = gt + 1; } continue;
            }
            if (tageq(t, "br")) { NEWLINE(); { const char *gt = strchr(p, '>'); if (!gt) break; p = gt + 1; } continue; }
            if (tageq(t, "p") || tageq(t, "div") || tageq(t, "tr") || tageq(t, "h1") || tageq(t, "h2") || tageq(t, "h3") || tageq(t, "h4") || tageq(t, "h5") || tageq(t, "h6") || tageq(t, "ul") || tageq(t, "ol") || tageq(t, "section") || tageq(t, "article") || tageq(t, "header") || tageq(t, "footer") || tageq(t, "table") || tageq(t, "form") || tageq(t, "blockquote") || tageq(t, "pre")) { NEWLINE(); { const char *gt = strchr(p, '>'); if (!gt) break; p = gt + 1; } continue; }
            if (tageq(t, "li") && !close) { NEWLINE(); if (!inlink) { EMIT(' '); EMIT('-'); EMIT(' '); } { const char *gt = strchr(p, '>'); if (!gt) break; p = gt + 1; } continue; }
            const char *gt = strchr(p, '>');
            p = gt ? gt + 1 : p + strlen(p);
            continue;
        }
        if (*p == '&') { char buf[8]; int adv = 0, nb = entity(p + 1, buf, &adv); if (nb) { for (int i = 0; i < nb; i++) TEXTCH(buf[i]); p += 1 + adv; continue; } }
        TEXTCH(*p); p++;
    }
    if (links) fclose(links);
    if (txt) fclose(txt);
    FILE *uf = fopen("/run/octopus/web-url.txt", "w");
    if (uf) { char auth[280]; authority(base, auth, sizeof auth); fprintf(uf, "%s://%s%s\n", base->https ? "https" : "http", auth, base->path); fclose(uf); }
    if (title[0]) { /* el título se imprime arriba desde el shell usando web-title */ FILE *tf = fopen("/run/octopus/web-title.txt", "w"); if (tf) { char dec[300]; decode_str(title, dec, sizeof dec); char *w = dec; while (*w == ' ' || *w == '\n' || *w == '\t') w++; fprintf(tf, "%s", w); fclose(tf); } }
    printf("\n");
    if (linkno) printf("\n%d enlaces. Seguí uno con: ir N\n", linkno);
}

/* ---------- para la IA: solo lo que tiene que ver ---------- */
static int sin_ac(const char *t, char *o, size_t n) {
    size_t k = 0; for (const unsigned char *c = (const unsigned char *)t; *c && k + 1 < n; c++) {
        if (*c == 0xC3 && c[1]) { c++; unsigned char x = *c | 0x20; o[k++] = x == 0xA1 ? 'a' : x == 0xA9 ? 'e' : x == 0xAD ? 'i' : x == 0xB3 ? 'o' : x == 0xBA || x == 0xBC ? 'u' : x == 0xB1 ? 'n' : ' '; }
        else o[k++] = (char)tolower(*c); }
    o[k] = 0; return (int)k;
}
static int filtrar(const char *que, size_t tope) {
    FILE *f = fopen("/run/octopus/web-text.txt", "r"); if (!f) return 1;
    static char t[400000]; size_t n = fread(t, 1, sizeof t - 1, f); fclose(f); t[n] = 0;
    for (size_t i = 0; i < n; i++) if (((unsigned char)t[i] < 32 && t[i] != '\n') || t[i] == 127) t[i] = ' ';
    char q[600], *w[16]; int nw = 0; char *sv; sin_ac(que, q, sizeof q); for (char *c = q; *c; c++) if (!isalnum((unsigned char)*c)) *c = ' ';
    for (char *x = strtok_r(q, " ", &sv); x && nw < 16; x = strtok_r(NULL, " ", &sv)) if (strlen(x) > 2 && strcmp(x, "que") && strcmp(x, "como") && strcmp(x, "para") && strcmp(x, "the") && strcmp(x, "and") && strcmp(x, "con")) w[nw++] = x;
    typedef struct { char *p; int l, pt; } par_t; static par_t v[6000]; int nv = 0;                /* párrafos de hasta ~500 letras */
    for (char *p = t; *p && nv < 6000; ) { while (*p == '\n' || *p == ' ') p++; if (!*p) break; char *e = strchr(p, '\n'); int l = e ? (int)(e - p) : (int)strlen(p); if (l > 500) { l = 500; while (l > 400 && p[l] != ' ') l--; } if (l > 2) { v[nv].p = p; v[nv++].l = l; } p += l; }
    for (int i = 0; i < nv; i++) { char b[520], a[520]; snprintf(b, sizeof b, "%.*s", v[i].l, v[i].p); sin_ac(b, a, sizeof a); for (int k = 0; k < nw; k++) if (strstr(a, w[k])) v[i].pt += 3 + (int)strlen(w[k]) / 4; if (strpbrk(b, "/=_") && v[i].pt) v[i].pt += 2; }
    static char usar[6000]; size_t tot = 0; int hubo = 0;
    for (;;) {                                                    /* los mejores párrafos, con su vecino de abajo (suele estar el comando), en el orden de la página */
        int m = -1; for (int i = 0; i < nv; i++) if (!usar[i] && v[i].pt > 0 && (m < 0 || v[i].pt > v[m].pt)) m = i;
        if (m < 0 || tot + (size_t)v[m].l > tope) break;
        usar[m] = 1; tot += (size_t)v[m].l; hubo = 1; for (int k = m + 1; k <= m + 2 && k < nv && tot + (size_t)v[k].l < tope; k++) if (!usar[k]) { usar[k] = 1; tot += (size_t)v[k].l; }
    }
    if (!hubo) for (int i = 0; i < nv && tot + (size_t)v[i].l < tope / 2; i++) { usar[i] = 1; tot += (size_t)v[i].l; }        /* nada coincide: el principio */
    for (int i = 0, u = -1; i < nv; i++) if (usar[i]) { if (u >= 0 && u != i - 1) printf("[…]\n"); printf("%.*s\n", v[i].l, v[i].p); u = i; }
    if (!nv) printf("(la página no tiene texto)\n"); else if (!hubo) printf("(no encontré nada de «%s»: esto es el principio)\n", que);
    return 0;
}
static void destapar(char *u, size_t n) {          /* los buscadores envuelven la dirección: //duckduckgo.com/l/?uddg=https%3A%2F%2F… */
    char *p = strstr(u, "uddg="); if (!p) return;
    char o[2600]; size_t k = 0; for (p += 5; *p && *p != '&' && k + 1 < sizeof o; p++) { int h; if (*p == '%' && sscanf(p + 1, "%2x", &h) == 1 && h > 31) { o[k++] = (char)h; p += 2; } else o[k++] = *p; }
    o[k] = 0; snprintf(u, n, "%s", o);
}
static int investigar(const char *html, const url_t *base) {      /* cada resultado: enlace + el texto que le sigue */
    const char *p = html; int n = 0; FILE *l = fopen("/run/octopus/web-links.txt", "w");
    while (n < 10 && (p = strcasestr(p, "<a "))) {
        const char *gt = strchr(p, '>'), *fin = gt ? strcasestr(gt, "</a>") : NULL, *h = strcasestr(p, "href="); if (!gt || !fin) break;
        if (!h || h > gt) { p = gt; continue; }
        char c = h[5]; const char *q = h + 5 + (c == '"' || c == '\''); char u[2600], a[2600], tx[300] = "", sn[700] = "";
        snprintf(a, sizeof a, "%.*s", (int)(c == '"' || c == '\'' ? strchr(q, c) ? strchr(q, c) - q : 0 : (long)strcspn(q, " >")), q); decode_str(a, u, sizeof u); resolve_href(base, u, a, sizeof a); destapar(a, sizeof a); p = fin + 4;
        if (strncmp(a, "http", 4) || strstr(a, "duckduckgo.com") || strstr(a, base->host)) continue;
        const char *sig = strcasestr(p, "<a "); size_t kt = 0, ks = 0; int tag = 0;
        for (const char *x = gt + 1; x < fin; x++) { if (*x == '<') tag = 1; else if (*x == '>') tag = 0; else if (!tag && kt + 1 < sizeof tx) tx[kt++] = *x == '\n' ? ' ' : *x; }
        tag = 0; for (const char *x = p; *x && (!sig || x < sig); x++) { if (*x == '<') tag = 1; else if (*x == '>') { tag = 0; if (ks && sn[ks - 1] != ' ') sn[ks++] = ' '; } else if (!tag && ks + 1 < sizeof sn - 1) { char z = *x < 33 && *x > 0 ? ' ' : *x; if (z != ' ' || (ks && sn[ks - 1] != ' ')) sn[ks++] = z; } }
        tx[kt] = sn[ks] = 0; if (!kt) continue;
        char t2[300], s2[700]; decode_str(tx, t2, sizeof t2); decode_str(sn, s2, sizeof s2); n++; if (l) fprintf(l, "%d\t%s\n", n, a);
        printf("%d. %s\n   %.200s\n   %.300s\n", n, t2, a, s2);
    }
    if (l) fclose(l);
    if (!n) printf("La búsqueda no devolvió nada.\n");
    return n ? 0 : 1;
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc < 3) { fprintf(stderr, "uso: octo-web get URL | buscar TEXTO\n"); return 2; }
    char start[2600]; int ia = !strcmp(argv[1], "investigar"), leer = !strcmp(argv[1], "leer");
    if (!strcmp(argv[1], "filtrar")) return filtrar(argv[2], 3500);
    solo_publica = leer || ia;
    if (!strcmp(argv[1], "buscar") || ia) {
        char q[2048] = ""; size_t k = 0;
        for (int i = 2; i < argc && k < sizeof q - 4; i++) { for (const char *c = argv[i]; *c && k < sizeof q - 4; c++) { if (isalnum((unsigned char)*c)) q[k++] = *c; else k += (size_t)snprintf(q + k, 4, "%%%02X", (unsigned char)*c); } if (i + 1 < argc) q[k++] = '+'; }
        const char *bq = getenv("OCTO_BUSCADOR"); snprintf(start, sizeof start, "%s%s", bq && bq[0] ? bq : "https://lite.duckduckgo.com/lite/?q=", q);
    } else {
        const char *u = argv[2];
        if (strncmp(u, "http://", 7) && strncmp(u, "https://", 8)) snprintf(start, sizeof start, "https://%s", u);
        else snprintf(start, sizeof start, "%s", u);
    }
    url_t final; char *body = NULL; char err[200] = "";
    int rc = fetch(start, &final, &body, err, sizeof err);
    if (rc < 0) { printf("No pude abrir la página: %s.\n", err); return 1; }
    if (ia) return investigar(body, &final);
    if (leer) {
        if (rc == 1) { printf("La página no se pudo leer: %s.\n", err); return 1; }
        if (!memcmp(body, "%PDF", 4)) { FILE *f = fopen("/run/octopus/web-doc.pdf", "w"); if (!f || g_cuerpo > (24u << 20)) { if (f) fclose(f); printf("El PDF es demasiado grande.\n"); return 1; } fwrite(body, 1, g_cuerpo, f); fclose(f); return 10; }
        int fd = dup(1); FILE *nada = freopen("/dev/null", "w", stdout); (void)nada; render(body, &final); fflush(stdout); dup2(fd, 1); clearerr(stdout);
        char t[300] = ""; FILE *f = fopen("/run/octopus/web-title.txt", "r"); if (f) { if (fgets(t, sizeof t, f)) t[strcspn(t, "\n")] = 0; fclose(f); }
        printf("De %s — %s\n", final.host, t); return filtrar(argc > 3 && argv[3][0] ? argv[3] : t, 3500);
    }
    render(body, &final);
    if (rc == 1 && err[0]) printf("(aviso: %s)\n", err);
    return 0;
}
