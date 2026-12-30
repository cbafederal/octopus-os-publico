/* octo-net: tentáculo de red de OCTOPUS OS.
 * Levanta las interfaces cableadas/USB, obtiene IP por DHCP (implementación propia)
 * y publica el estado en /run/octopus/red.txt.
 * Uso: octo-net daemon   vigila interfaces y renueva concesiones
 *      octo-net prueba   prueba DNS + conexión TCP a example.com:80 */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <net/if.h>
#include <net/route.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

typedef struct { char name[IFNAMSIZ], mac[18], drv[48], estado[32]; uint8_t hw[6]; uint32_t ip, mask, gw, dns, server; long lease, t0; int fails; long next_try; } iface_t;
static iface_t ifs[8];
static int nifs;

static int rd(const char *p, char *o, size_t n) { FILE *f = fopen(p, "r"); if (!f) { o[0] = 0; return -1; } if (!fgets(o, (int)n, f)) o[0] = 0; fclose(f); o[strcspn(o, "\n")] = 0; return 0; }
static long now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec; }

static void ifup(const char *n) {
    int s = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    struct ifreq r = {0}; snprintf(r.ifr_name, IFNAMSIZ, "%s", n);
    if (!ioctl(s, SIOCGIFFLAGS, &r) && !(r.ifr_flags & IFF_UP)) { r.ifr_flags |= IFF_UP; ioctl(s, SIOCSIFFLAGS, &r); }
    close(s);
}
static void set_addr(const char *n, uint32_t ip, uint32_t mask, uint32_t gw) {
    int s = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    struct ifreq r = {0}; snprintf(r.ifr_name, IFNAMSIZ, "%s", n);
    struct sockaddr_in *a = (struct sockaddr_in *)&r.ifr_addr;
    a->sin_family = AF_INET; a->sin_addr.s_addr = ip; ioctl(s, SIOCSIFADDR, &r);
    a->sin_addr.s_addr = mask; ioctl(s, SIOCSIFNETMASK, &r);
    if (gw) {
        struct rtentry rt = {0};
        struct sockaddr_in *d = (struct sockaddr_in *)&rt.rt_dst, *g = (struct sockaddr_in *)&rt.rt_gateway, *m = (struct sockaddr_in *)&rt.rt_genmask;
        d->sin_family = g->sin_family = m->sin_family = AF_INET;
        g->sin_addr.s_addr = gw;
        rt.rt_flags = RTF_UP | RTF_GATEWAY;
        rt.rt_dev = (char *)n;
        ioctl(s, SIOCDELRT, &rt);
        ioctl(s, SIOCADDRT, &rt);
    }
    close(s);
}

/* ---------- DHCP ---------- */
struct dhcp { uint8_t op, htype, hlen, hops; uint32_t xid; uint16_t secs, flags; uint32_t ciaddr, yiaddr, siaddr, giaddr; uint8_t chaddr[16], sname[64], file[128]; uint32_t magic; uint8_t opt[312]; } __attribute__((packed));

static int dhcp_send(int s, iface_t *f, uint32_t xid, int type, uint32_t req, uint32_t srv) {
    struct dhcp p = {0};
    p.op = 1; p.htype = 1; p.hlen = 6; p.xid = xid; p.flags = htons(0x8000);
    memcpy(p.chaddr, f->hw, 6); p.magic = htonl(0x63825363);
    uint8_t *o = p.opt;
    *o++ = 53; *o++ = 1; *o++ = (uint8_t)type;
    if (req) { *o++ = 50; *o++ = 4; memcpy(o, &req, 4); o += 4; }
    if (srv) { *o++ = 54; *o++ = 4; memcpy(o, &srv, 4); o += 4; }
    *o++ = 12; *o++ = 7; memcpy(o, "octopus", 7); o += 7;
    *o++ = 55; *o++ = 4; *o++ = 1; *o++ = 3; *o++ = 6; *o++ = 51;
    *o++ = 255;
    struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons(67), .sin_addr.s_addr = INADDR_BROADCAST};
    return (int)sendto(s, &p, sizeof p, 0, (struct sockaddr *)&to, sizeof to);
}
static int dhcp_recv(int s, uint32_t xid, int want, struct dhcp *p, int ms) {
    long end = now() * 1000 + ms;
    for (;;) {
        int left = (int)(end - now() * 1000);
        if (left <= 0) return -1;
        struct pollfd pf = {s, POLLIN, 0};
        if (poll(&pf, 1, left) <= 0) return -1;
        ssize_t n = recv(s, p, sizeof *p, 0);
        if (n < 240 || p->op != 2 || p->xid != xid || p->magic != htonl(0x63825363)) continue;
        for (uint8_t *o = p->opt; o < p->opt + sizeof p->opt && *o != 255; o += o[0] ? o[1] + 2 : 1)
            if (o[0] == 53) { if (o[2] == want) return 0; if (o[2] == 6) return -2; }
    }
}
static void dhcp_opts(struct dhcp *p, iface_t *f) {
    f->mask = htonl(0xFFFFFF00); f->gw = f->dns = 0; f->lease = 3600;
    for (uint8_t *o = p->opt; o < p->opt + sizeof p->opt && *o != 255; o += o[0] ? o[1] + 2 : 1) {
        if (!o[0]) continue;
        if (o[0] == 1) memcpy(&f->mask, o + 2, 4);
        if (o[0] == 3) memcpy(&f->gw, o + 2, 4);
        if (o[0] == 6) memcpy(&f->dns, o + 2, 4);
        if (o[0] == 54) memcpy(&f->server, o + 2, 4);
        if (o[0] == 51) { uint32_t l; memcpy(&l, o + 2, 4); f->lease = (long)ntohl(l); }
    }
}
static int dhcp(iface_t *f) {
    int s = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0), one = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    setsockopt(s, SOL_SOCKET, SO_BROADCAST, &one, sizeof one);
    setsockopt(s, SOL_SOCKET, SO_BINDTODEVICE, f->name, (socklen_t)strlen(f->name) + 1);
    struct sockaddr_in me = {.sin_family = AF_INET, .sin_port = htons(68)};
    if (bind(s, (struct sockaddr *)&me, sizeof me) < 0) { close(s); return -1; }
    struct dhcp p;
    uint32_t xid = (uint32_t)rand() ^ (uint32_t)time(0);
    int ok = -1;
    for (int tries = 0; tries < 3 && ok; tries++) {
        dhcp_send(s, f, xid, 1, 0, 0);
        if (dhcp_recv(s, xid, 2, &p, 4000)) continue;
        uint32_t offer = p.yiaddr; dhcp_opts(&p, f);
        dhcp_send(s, f, xid, 3, offer, f->server);
        if (dhcp_recv(s, xid, 5, &p, 4000)) continue;
        dhcp_opts(&p, f); f->ip = p.yiaddr; ok = 0;
    }
    close(s);
    if (ok) return -1;
    set_addr(f->name, f->ip, f->mask, f->gw);
    if (f->dns) { FILE *r = fopen("/etc/resolv.conf", "w"); if (r) { fprintf(r, "nameserver %s\n", inet_ntoa(*(struct in_addr *)&f->dns)); fclose(r); } }
    f->t0 = now();
    return 0;
}

static void publish(void) {
    FILE *o = fopen("/run/octopus/red.tmp", "w");
    if (!o) return;
    for (int i = 0; i < nifs; i++) {
        iface_t *f = &ifs[i];
        char ip[16] = "", gw[16] = "", dns[16] = "";
        if (f->ip) { snprintf(ip, 16, "%s", inet_ntoa(*(struct in_addr *)&f->ip)); snprintf(gw, 16, "%s", inet_ntoa(*(struct in_addr *)&f->gw)); snprintf(dns, 16, "%s", inet_ntoa(*(struct in_addr *)&f->dns)); }
        fprintf(o, "%s\t%s\t%s\t%s\t%s\t%s\t%s\n", f->name, f->drv, f->mac, f->estado, ip, gw, dns);
    }
    fclose(o);
    rename("/run/octopus/red.tmp", "/run/octopus/red.txt");
}

static void refresh(void) {
    DIR *d = opendir("/sys/class/net");
    struct dirent *e;
    while (d && (e = readdir(d))) {
        if (e->d_name[0] == '.' || !strcmp(e->d_name, "lo")) continue;
        char p[300], t[64];
        snprintf(p, sizeof p, "/sys/class/net/%s/wireless", e->d_name);
        struct stat st; int wifi = !stat(p, &st);   /* Wi-Fi: lo maneja iwd (base Alpine); acá solo se informa */
        snprintf(p, sizeof p, "/sys/class/net/%s/device", e->d_name);
        if (stat(p, &st)) continue; /* interfaces virtuales (sit0, tunl0...) */
        int k = -1;
        for (int i = 0; i < nifs; i++) if (!strcmp(ifs[i].name, e->d_name)) k = i;
        if (k < 0 && nifs < 8) {
            k = nifs++; memset(&ifs[k], 0, sizeof ifs[k]);
            snprintf(ifs[k].name, IFNAMSIZ, "%s", e->d_name);
            snprintf(p, sizeof p, "/sys/class/net/%s/address", e->d_name); rd(p, ifs[k].mac, sizeof ifs[k].mac);
            sscanf(ifs[k].mac, "%hhx:%hhx:%hhx:%hhx:%hhx:%hhx", &ifs[k].hw[0], &ifs[k].hw[1], &ifs[k].hw[2], &ifs[k].hw[3], &ifs[k].hw[4], &ifs[k].hw[5]);
            char drv[300] = ""; snprintf(p, sizeof p, "/sys/class/net/%s/device/driver", e->d_name);
            ssize_t n = readlink(p, drv, sizeof drv - 1);
            snprintf(ifs[k].drv, sizeof ifs[k].drv, "%s", n > 0 ? (drv[n] = 0, strrchr(drv, '/') + 1) : "?");
            if (!wifi) ifup(e->d_name);
            snprintf(ifs[k].estado, sizeof ifs[k].estado, wifi ? "wifi sin conectar" : "iniciando");
            continue;
        }
        if (k < 0) continue;
        iface_t *f = &ifs[k];
        if (wifi) {
            struct ifreq r = {0}; int sk = socket(AF_INET, SOCK_DGRAM, 0);
            snprintf(r.ifr_name, IFNAMSIZ, "%s", f->name);
            f->ip = sk >= 0 && !ioctl(sk, SIOCGIFADDR, &r) ? ((struct sockaddr_in *)&r.ifr_addr)->sin_addr.s_addr : 0;
            if (sk >= 0) close(sk);
            snprintf(f->estado, sizeof f->estado, f->ip ? "wifi conectado" : "wifi sin conectar");
            continue;
        }
        snprintf(p, sizeof p, "/sys/class/net/%s/carrier", e->d_name);
        rd(p, t, sizeof t);
        if (t[0] != '1') {
            if (f->ip) { set_addr(f->name, 0, 0, 0); f->ip = 0; }
            snprintf(f->estado, sizeof f->estado, "sin cable");
            continue;
        }
        if (f->ip && now() - f->t0 < f->lease / 2) continue;
        if (now() < f->next_try) continue;
        snprintf(f->estado, sizeof f->estado, "pidiendo IP");
        publish();
        if (dhcp(f) == 0) { snprintf(f->estado, sizeof f->estado, "conectado"); f->fails = 0; }
        else { f->ip = 0; f->fails++; f->next_try = now() + (f->fails < 5 ? 10 : 60); snprintf(f->estado, sizeof f->estado, "sin respuesta DHCP"); }
    }
    if (d) closedir(d);
    publish();
}

/* ---------- prueba de conectividad ---------- */
static int dns_a(uint32_t server, const char *host, uint32_t *out) {
    uint8_t q[512] = {0}, r[512];
    q[0] = 0x4f; q[1] = 0x43; q[2] = 1; q[5] = 1;
    int n = 12;
    char h[128]; snprintf(h, sizeof h, "%s", host);
    for (char *s = strtok(h, "."); s; s = strtok(0, ".")) { size_t l = strlen(s); q[n++] = (uint8_t)l; memcpy(q + n, s, l); n += (int)l; }
    q[n++] = 0; q[n++] = 0; q[n++] = 1; q[n++] = 0; q[n++] = 1;
    int s = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons(53), .sin_addr.s_addr = server};
    sendto(s, q, (size_t)n, 0, (struct sockaddr *)&to, sizeof to);
    struct pollfd pf = {s, POLLIN, 0};
    if (poll(&pf, 1, 2500) <= 0) { close(s); return -1; }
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
static int tcp_ok(uint32_t ip, int port, int ms) {
    int s = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons((uint16_t)port), .sin_addr.s_addr = ip};
    connect(s, (struct sockaddr *)&to, sizeof to);
    struct pollfd pf = {s, POLLOUT, 0};
    int err = 1; socklen_t el = sizeof err;
    if (poll(&pf, 1, ms) > 0) getsockopt(s, SOL_SOCKET, SO_ERROR, &err, &el);
    close(s);
    return err == 0;
}
static const char *ipstr(uint32_t ip) { static char b[4][16]; static int k; k = (k + 1) % 4; inet_ntop(AF_INET, &ip, b[k], 16); return b[k]; }

static int prueba(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    char l[128]; uint32_t dns = 0, gw = 0, pub1, pub2, ip;
    inet_pton(AF_INET, "1.1.1.1", &pub1); inet_pton(AF_INET, "8.8.8.8", &pub2);
    FILE *f = fopen("/etc/resolv.conf", "r");
    while (f && fgets(l, sizeof l, f)) { char a[64]; if (sscanf(l, "nameserver %63s", a) == 1) inet_pton(AF_INET, a, &dns); }
    if (f) fclose(f);
    f = fopen("/run/octopus/red.txt", "r");
    while (f && fgets(l, sizeof l, f)) { char n[32], d[48], m[20], e[40], i[20], g[20]; if (sscanf(l, "%31s %47s %19s %39s %19s %19s", n, d, m, e, i, g) == 6 && !strcmp(e, "conectado")) inet_pton(AF_INET, g, &gw); }
    if (f) fclose(f);
    if (!gw) { printf("Sin conexión: ninguna placa obtuvo IP.\n"); return 1; }
    printf("1. Router %s: %s\n", ipstr(gw), tcp_ok(gw, 80, 2000) || tcp_ok(gw, 443, 2000) ? "responde" : "no responde por web (puede ser normal)");
    int inet = tcp_ok(pub1, 443, 4000) || tcp_ok(pub2, 443, 4000);
    printf("2. Internet sin DNS (1.1.1.1 / 8.8.8.8): %s\n", inet ? "OK" : "sin salida");
    uint32_t servers[3] = {dns, pub1, pub2}, used = 0;
    for (int i = 0; i < 3 && !used; i++) {
        if (!servers[i]) continue;
        for (int t = 0; t < 2 && !used; t++) if (!dns_a(servers[i], "example.com", &ip)) used = servers[i];
        if (!used) printf("   DNS %s: sin respuesta\n", ipstr(servers[i]));
    }
    if (!used) { printf("3. DNS: ningún servidor respondió.\n"); return 1; }
    printf("3. DNS %s: example.com = %s\n", ipstr(used), ipstr(ip));
    if (used != dns) {
        FILE *r = fopen("/etc/resolv.conf", "w");
        if (r) { fprintf(r, "nameserver %s\n", ipstr(used)); fclose(r); printf("   El DNS del router no respondió: OCTOPUS usará %s.\n", ipstr(used)); }
    }
    int web = tcp_ok(ip, 80, 4000);
    printf("4. Web (example.com:80): %s\n", web ? "conexión correcta" : "sin conexión");
    printf(web ? "Resultado: OCTOPUS tiene Internet.\n" : "Resultado: hay red local pero no Internet completo.\n");
    return !web;
}

int main(int argc, char **argv) {
    if (argc > 1 && !strcmp(argv[1], "prueba")) return prueba();
    mkdir("/run/octopus", 0755);
    srand((unsigned)time(0) ^ (unsigned)getpid());
    ifup("lo");
    set_addr("lo", htonl(0x7F000001), htonl(0xFF000000), 0);
    for (;;) { refresh(); sleep(3); }
}
