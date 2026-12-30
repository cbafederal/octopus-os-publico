/* octo-scan: tentáculo de auditoría de red de OCTOPUS OS.
 * Herramientas de OBSERVACIÓN para TU PROPIA red. El usuario dirige; la IA puede
 * consultar documentación en la web para interpretar los resultados.
 *   red            : descubre equipos activos en tu subred local (TCP + tabla ARP)
 *   puertos IP     : escanea puertos TCP comunes de un equipo y nombra el servicio
 * Solo hace conexiones TCP normales (connect), como cualquier cliente. No explota
 * vulnerabilidades ni descifra nada. Por defecto se limita a la subred local.
 * Salida: stdout (texto) + /run/octopus/scan.txt (último resultado). */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <net/if.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

typedef struct { int port; const char *name; } svc_t;
static const svc_t SVC[] = {
    {21, "FTP"}, {22, "SSH"}, {23, "Telnet (inseguro)"}, {25, "SMTP"}, {53, "DNS"},
    {80, "HTTP (web)"}, {110, "POP3"}, {139, "NetBIOS"}, {143, "IMAP"}, {443, "HTTPS (web segura)"},
    {445, "SMB (archivos Windows)"}, {465, "SMTPS"}, {515, "impresora"}, {554, "RTSP (cámaras)"},
    {587, "SMTP"}, {631, "impresora IPP"}, {993, "IMAPS"}, {995, "POP3S"}, {1883, "MQTT (IoT)"},
    {3000, "web app"}, {3306, "MySQL"}, {3389, "Escritorio remoto"}, {5000, "web/UPnP"}, {5432, "PostgreSQL"},
    {5900, "VNC (escritorio)"}, {6379, "Redis"}, {8080, "web (proxy/panel)"}, {8443, "web segura (panel)"},
    {8888, "web app"}, {9000, "web app"}, {53, "DNS"}, {1900, "UPnP"}, {49152, "router (UPnP)"}, {0, NULL}};
static const char *svc_name(int p) { for (int i = 0; SVC[i].port; i++) if (SVC[i].port == p) return SVC[i].name; return "desconocido"; }

/* Puertos usados para descubrir equipos (los más comunes en una LAN hogareña) */
static const int DISCO[] = {80, 443, 22, 445, 139, 8080, 53, 23, 3389, 631, 9100, 0};

static uint32_t my_ip, my_mask, gw_ip;
/* solo redes privadas (casa u oficina): 10/8, 172.16/12, 192.168/16 */
static int privada(uint32_t ip) { uint32_t h = ntohl(ip); return (h >> 24) == 10 || (h >> 20) == 0xAC1 || (h >> 16) == 0xC0A8; }
static char my_if[IFNAMSIZ];

static int local_net(void) {
    struct ifconf ic; struct ifreq ifr[16];
    int s = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    ic.ifc_len = sizeof ifr; ic.ifc_req = ifr;
    if (ioctl(s, SIOCGIFCONF, &ic)) { close(s); return -1; }
    int n = ic.ifc_len / (int)sizeof(struct ifreq);
    for (int i = 0; i < n; i++) {
        if (!strcmp(ifr[i].ifr_name, "lo")) continue;
        struct sockaddr_in *a = (struct sockaddr_in *)&ifr[i].ifr_addr;
        uint32_t ip = a->sin_addr.s_addr;
        if (!ip || !privada(ip)) continue;
        struct ifreq m; snprintf(m.ifr_name, IFNAMSIZ, "%s", ifr[i].ifr_name);
        if (ioctl(s, SIOCGIFNETMASK, &m)) continue;
        my_ip = ip; my_mask = ((struct sockaddr_in *)&m.ifr_addr)->sin_addr.s_addr;
        snprintf(my_if, sizeof my_if, "%s", ifr[i].ifr_name);
        close(s);
        char l[256]; FILE *f = fopen("/proc/net/route", "r");      /* puerta de enlace: Destination 0, mismo adaptador */
        while (f && fgets(l, sizeof l, f)) { char nm[32]; unsigned d, g; if (sscanf(l, "%31s %x %x", nm, &d, &g) == 3 && d == 0 && g && !strcmp(nm, my_if)) gw_ip = g; }
        if (f) fclose(f);
        return 0;
    }
    close(s);
    return -1;
}
static int in_local(uint32_t ip) { return (ip & my_mask) == (my_ip & my_mask); }

/* connect no bloqueante; devuelve fd en curso o -1 */
static int start_connect(uint32_t ip, int port) {
    int fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (fd < 0) return -1;
    struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons((uint16_t)port), .sin_addr.s_addr = ip};
    int r = connect(fd, (struct sockaddr *)&to, sizeof to);
    if (r == 0 || errno == EINPROGRESS) return fd;
    close(fd);
    return -1;
}
/* espera el tiempo entero: poll() vuelve con el primero que contesta y los demás quedaban como caídos */
static void esperar(struct pollfd *pf, int nf, int ms) {
    struct timespec t0, t; clock_gettime(CLOCK_MONOTONIC, &t0);
    for (int i = 0; i < nf; i++) pf[i].revents = 0;
    for (;;) {
        clock_gettime(CLOCK_MONOTONIC, &t);
        int pasado = (int)((t.tv_sec - t0.tv_sec) * 1000 + (t.tv_nsec - t0.tv_nsec) / 1000000), listos = 0;
        for (int i = 0; i < nf; i++) if (pf[i].revents) listos++;
        if (pasado >= ms || listos == nf) return;
        struct pollfd q[256]; int nq = 0, idx[256];
        for (int i = 0; i < nf && nq < 256; i++) if (!pf[i].revents) { q[nq].fd = pf[i].fd; q[nq].events = POLLOUT; q[nq].revents = 0; idx[nq++] = i; }
        if (poll(q, (nfds_t)nq, ms - pasado) <= 0) return;
        for (int k = 0; k < nq; k++) if (q[k].revents) pf[idx[k]].revents = q[k].revents;
    }
}
static int conn_ok(int fd) { int e = 1; socklen_t l = sizeof e; getsockopt(fd, SOL_SOCKET, SO_ERROR, &e, &l); return e == 0; }

/* lee la MAC de una IP desde la tabla ARP del kernel */
static int arp_mac(uint32_t ip, char *mac, size_t n) {
    char l[256]; FILE *f = fopen("/proc/net/arp", "r");
    if (!f) return -1;
    if (fgets(l, sizeof l, f)) {}
    char ips[32]; snprintf(ips, sizeof ips, "%s", inet_ntoa(*(struct in_addr *)&ip));
    while (fgets(l, sizeof l, f)) {
        char a[64], hw[32], m[32];
        if (sscanf(l, "%63s %*s %*s %31s", a, m) >= 2 && !strcmp(a, ips) && strcmp(m, "00:00:00:00:00:00")) { snprintf(mac, n, "%s", m); fclose(f); return 0; }
        (void)hw;
    }
    fclose(f);
    return -1;
}
/* fabricante por prefijo OUI (lista corta de los más comunes en el hogar) */
static const char *vendor_oui(const char *mac) {
    struct { const char *p; const char *v; } O[] = {
        {"00:1a:2b", "router"}, {"b8:27:eb", "Raspberry Pi"}, {"dc:a6:32", "Raspberry Pi"},
        {"00:50:56", "VMware"}, {"52:54:00", "QEMU/KVM"}, {"00:0c:29", "VMware"},
        {"3c:5a:b4", "Google"}, {"44:65:0d", "Amazon"}, {"fc:65:de", "Amazon"},
        {"d0:03:4b", "Apple"}, {"a4:83:e7", "Apple"}, {"f0:9f:c2", "Ubiquiti"},
        {"00:1d:aa", "D-Link"}, {"c0:a0:bb", "D-Link"}, {"00:24:01", "TP-Link"}, {"50:c7:bf", "TP-Link"},
        {"88:ae:1d", "placa de red"}, {0, 0}};
    char p[9]; snprintf(p, sizeof p, "%.8s", mac);
    for (int i = 0; p[i]; i++) p[i] = (char)tolower((unsigned char)p[i]);
    for (int i = 0; O[i].p; i++) if (!strncmp(p, O[i].p, 8)) return O[i].v;
    return "";
}

static void scan_red(void) {
    FILE *out = fopen("/run/octopus/scan.txt", "w");
    #define P(...) do { printf(__VA_ARGS__); if (out) fprintf(out, __VA_ARGS__); } while (0)
    if (local_net()) { P("No escaneo: no encontré una conexión a una red privada (casa u oficina). Solo se escanea la red propia.\n"); if (out) fclose(out); return; }
    uint32_t net = my_ip & my_mask, host0 = ntohl(net);
    uint32_t count = ~ntohl(my_mask);
    if (count > 1022) count = 254; /* limitar a /22; en /24 son 254 */
    P("Equipos en tu red (%s/%d por la interfaz %s):\n", inet_ntoa(*(struct in_addr *)&net), __builtin_popcount(my_mask), my_if);
    P("Tu equipo: %s\n", inet_ntoa(*(struct in_addr *)&my_ip));
    int found = 0; uint32_t vivos[256]; int nv = 0;
    /* barrido en lotes de IP, probando varios puertos de descubrimiento en paralelo */
    for (uint32_t h = 1; h <= count; ) {
        struct pollfd pf[256]; uint32_t ipof[256]; int nf = 0;
        for (int b = 0; b < 32 && h <= count; b++, h++) {
            uint32_t ip = htonl(host0 + h);
            if (ip == my_ip) continue;
            for (int d = 0; DISCO[d] && nf < 256; d++) { int fd = start_connect(ip, DISCO[d]); if (fd >= 0) { pf[nf].fd = fd; pf[nf].events = POLLOUT; ipof[nf] = ip; nf++; } }
        }
        if (!nf) continue;
        esperar(pf, nf, 700);
        uint32_t seen[32]; int ns = 0;
        for (int i = 0; i < nf; i++) {
            int up = (pf[i].revents & POLLOUT) && conn_ok(pf[i].fd);
            close(pf[i].fd);
            if (!up) continue;
            int dup = 0; for (int k = 0; k < ns; k++) if (seen[k] == ipof[i]) dup = 1;
            if (dup || ns >= 32) continue;
            seen[ns++] = ipof[i];
        }
        for (int i = 0; i < ns; i++) {
            char mac[32] = "", vend[32] = "";
            if (!arp_mac(seen[i], mac, sizeof mac)) snprintf(vend, sizeof vend, "%s", vendor_oui(mac));
            const char *tag = seen[i] == gw_ip ? " (router)" : "";
            P("  %-15s %s %s%s\n", inet_ntoa(*(struct in_addr *)&seen[i]), mac[0] ? mac : "", vend, tag);
            found++; if (nv < 256) vivos[nv++] = seen[i];
        }
    }
    /* los que el equipo ya vio en la red (tabla ARP) aunque no abran puertos, y el router */
    char l[256]; FILE *fa = fopen("/proc/net/arp", "r");
    if (fa && fgets(l, sizeof l, fa)) {}
    while (fa && fgets(l, sizeof l, fa)) {
        char a[64], fl[16], m[32]; uint32_t ip;
        if (sscanf(l, "%63s %*s %15s %31s", a, fl, m) != 3 || inet_pton(AF_INET, a, &ip) != 1 || !strcmp(fl, "0x0") || !in_local(ip) || ip == my_ip) continue;
        int dup = 0; for (int k = 0; k < nv; k++) if (vivos[k] == ip) dup = 1;
        if (dup || nv >= 256) continue;
        vivos[nv++] = ip; found++;
        P("  %-15s %s %s%s (responde en la red, sin puertos comunes abiertos)\n", a, m, vendor_oui(m), ip == gw_ip ? " (router)" : "");
    }
    if (fa) fclose(fa);
    if (!found) P("  No encontré otros equipos activos (o no responden a puertos comunes).\n");
    else {                                                  /* puertos abiertos de cada uno (solo conectar, como cualquier programa) */
        P("Puertos abiertos:\n");
        for (int v = 0; v < nv && v < 64; v++) {
            struct pollfd pf[64]; int portof[64], nf = 0;
            for (int i = 0; SVC[i].port && nf < 64; i++) {
                int dup = 0; for (int k = 0; k < nf; k++) if (portof[k] == SVC[i].port) dup = 1;
                int fd = dup ? -1 : start_connect(vivos[v], SVC[i].port);
                if (fd >= 0) { pf[nf].fd = fd; pf[nf].events = POLLOUT; portof[nf] = SVC[i].port; nf++; }
            }
            esperar(pf, nf, 900);
            char lin[600]; int k = snprintf(lin, sizeof lin, "  %-15s", inet_ntoa(*(struct in_addr *)&vivos[v])), hay = 0;
            for (int i = 0; i < nf; i++) {
                if ((pf[i].revents & POLLOUT) && conn_ok(pf[i].fd) && k < (int)sizeof lin - 40) { k += snprintf(lin + k, sizeof lin - k, "%s %d %s", hay ? "," : "", portof[i], svc_name(portof[i])); hay++; }
                close(pf[i].fd);
            }
            P("%s%s\n", lin, hay ? "" : " ninguno de los comunes");
            if (vivos[v] == gw_ip && hay) P("    (es el router: Telnet, UPnP o un panel web expuesto son riesgos conocidos)\n");
        }
    }
    P("%d equipo(s) además de este. Solo se miró: no se tocó nada.\n", found);
    if (out) fclose(out);
}

static void scan_puertos(const char *ipstr) {
    FILE *out = fopen("/run/octopus/scan.txt", "w");
    uint32_t ip;
    if (inet_pton(AF_INET, ipstr, &ip) != 1) { P("Dirección inválida: %s\n", ipstr); if (out) fclose(out); return; }
    local_net();
    if (my_ip && !in_local(ip)) { P("ADVERTENCIA: %s no está en tu red local. Escanear equipos ajenos sin permiso puede ser ilegal. Cancelado.\n", ipstr); if (out) fclose(out); return; }
    P("Puertos abiertos en %s:\n", ipstr);
    struct pollfd pf[64]; int portof[64], nf = 0;
    for (int i = 0; SVC[i].port; i++) {
        int dup = 0; for (int k = 0; k < nf; k++) if (portof[k] == SVC[i].port) dup = 1;
        if (dup || nf >= 64) continue;
        int fd = start_connect(ip, SVC[i].port);
        if (fd >= 0) { pf[nf].fd = fd; pf[nf].events = POLLOUT; portof[nf] = SVC[i].port; nf++; }
    }
    esperar(pf, nf, 1500);
    int open = 0;
    for (int i = 0; i < nf; i++) {
        int up = (pf[i].revents & POLLOUT) && conn_ok(pf[i].fd);
        close(pf[i].fd);
        if (up) { P("  %5d  %s\n", portof[i], svc_name(portof[i])); open++; }
    }
    if (!open) P("  Ningún puerto común abierto (el equipo puede tener un firewall).\n");
    else P("%d puerto(s) abierto(s). Pedime que te explique los riesgos, o escribí: resumir riesgos\n", open);
    if (gw_ip && ip == gw_ip) P("Nota: este es tu router. Telnet (23), UPnP o un panel web expuesto son riesgos conocidos.\n");
    if (out) fclose(out);
}

/* ---------- impresoras de la red: pregunta mDNS (la que usan los celulares) desde un puerto cualquiera, así contestan directo ---------- */
static int dns_nombre(const unsigned char *b, int n, int p, char *o, size_t no) {      /* devuelve dónde sigue; -1 si está mal */
    int fin = -1, vueltas = 0; size_t l = 0; o[0] = 0;
    for (;;) {
        if (p >= n || vueltas++ > 60) return -1;
        int k = b[p];
        if (!k) { if (fin < 0) fin = p + 1; return fin; }
        if ((k & 0xC0) == 0xC0) { if (p + 1 >= n) return -1; if (fin < 0) fin = p + 2; p = (k & 63) << 8 | b[p + 1]; continue; }
        if (p + 1 + k > n) return -1;
        if (l && l + 1 < no) o[l++] = '.';
        for (int i = 0; i < k && l + 1 < no; i++) o[l++] = (char)b[p + 1 + i];
        o[l] = 0; p += k + 1;
    }
}
typedef struct { char uri[200], modelo[120], habla[160]; uint32_t ip; int ipp; } imp_t;
static void limpio(char *s) { for (; *s; s++) if ((unsigned char)*s < 32 || *s == 127) *s = ' '; }      /* lo escribe otro equipo: sin controles */
static int leer_mdns(const unsigned char *b, int n, uint32_t ip, imp_t *v, int nv, int max) {
    if (n < 12) return nv;
    int q = b[4] << 8 | b[5], r = (b[6] << 8 | b[7]) + (b[8] << 8 | b[9]) + (b[10] << 8 | b[11]), p = 12; char nom[256];
    for (int i = 0; i < q; i++) { p = dns_nombre(b, n, p, nom, sizeof nom); if (p < 0 || (p += 4) > n) return nv; }
    int puerto = 0, tipo = 0; char ty[120] = "", rp[100] = "", pdl[160] = "";
    for (int i = 0; i < r; i++) {
        p = dns_nombre(b, n, p, nom, sizeof nom); if (p < 0 || p + 10 > n) break;
        int t = b[p] << 8 | b[p + 1], l = b[p + 8] << 8 | b[p + 9]; p += 10; if (p + l > n) break;
        int es = strstr(nom, "_ipp._tcp") ? 1 : strstr(nom, "_pdl-datastream._tcp") ? 2 : 0;
        if (es && (!tipo || es < tipo)) { tipo = es; if (t != 33) puerto = 0; }
        if (t == 33 && l > 6 && es == tipo) puerto = b[p + 4] << 8 | b[p + 5];
        if (t == 16) for (int k = 0; k < l; k += b[p + k] + 1) {
            int m = b[p + k]; const char *c = (const char *)b + p + k + 1; if (k + 1 + m > l) break;
            if (m > 3 && !strncasecmp(c, "ty=", 3)) snprintf(ty, sizeof ty, "%.*s", m - 3, c + 3);
            if (m > 3 && !strncasecmp(c, "rp=", 3)) snprintf(rp, sizeof rp, "%.*s", m - 3, c + 3);
            if (m > 4 && !strncasecmp(c, "pdl=", 4)) snprintf(pdl, sizeof pdl, "%.*s", m - 4, c + 4);
        }
        p += l;
    }
    if (!tipo || !puerto) return nv;
    for (const char *c = rp; *c; c++) if (!isalnum((unsigned char)*c) && !strchr("/._-", *c)) return nv;      /* va adentro de una dirección */
    int i = 0; while (i < nv && v[i].ip != ip) i++;
    if (i == nv) { if (nv >= max) return nv; memset(&v[nv], 0, sizeof *v); v[nv++].ip = ip; } else if (v[i].ipp && tipo != 1) return nv;
    char ips[16]; inet_ntop(AF_INET, &ip, ips, sizeof ips); v[i].ipp = tipo == 1;
    if (tipo == 1) snprintf(v[i].uri, sizeof v[i].uri, "ipp://%s:%d/%s", ips, puerto, rp[0] ? rp : "ipp/print"); else snprintf(v[i].uri, sizeof v[i].uri, "socket://%s:%d", ips, puerto);
    limpio(ty); limpio(pdl); snprintf(v[i].modelo, sizeof v[i].modelo, "%s", ty[0] ? ty : "Impresora de red"); snprintf(v[i].habla, sizeof v[i].habla, "%s", pdl);
    return nv;
}
static void scan_impresoras(void) {                                 /* URI <TAB> modelo <TAB> formatos, una por renglón */
    if (local_net()) return;
    int s = socket(AF_INET, SOCK_DGRAM, 0), ttl = 255; struct in_addr mi = {my_ip}; imp_t v[16]; int nv = 0;
    setsockopt(s, IPPROTO_IP, IP_MULTICAST_IF, &mi, sizeof mi); setsockopt(s, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof ttl);
    struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons(5353)}; inet_pton(AF_INET, "224.0.0.251", &to.sin_addr);
    static const unsigned char Q[2][48] = {"\0\0\0\0\0\1\0\0\0\0\0\0\4_ipp\4_tcp\5local\0\0\14\x80\1", "\0\0\0\0\0\1\0\0\0\0\0\0\17_pdl-datastream\4_tcp\5local\0\0\14\x80\1"};
    static const int L[2] = {33, 44};
    for (int t = 0; t < 3; t++) {
        for (int i = 0; i < 2; i++) sendto(s, Q[i], (size_t)L[i], 0, (struct sockaddr *)&to, sizeof to);
        for (struct pollfd pf = {s, POLLIN, 0}; poll(&pf, 1, 1200) > 0; ) {
            unsigned char b[4096]; struct sockaddr_in de; socklen_t ld = sizeof de; ssize_t n = recvfrom(s, b, sizeof b, 0, (struct sockaddr *)&de, &ld);
            if (n > 0 && in_local(de.sin_addr.s_addr) && privada(de.sin_addr.s_addr)) nv = leer_mdns(b, (int)n, de.sin_addr.s_addr, v, nv, 16);
        }
    }
    close(s); for (int i = 0; i < nv; i++) printf("%s\t%s\t%s\n", v[i].uri, v[i].modelo, v[i].habla);
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc >= 2 && !strcmp(argv[1], "red")) { scan_red(); return 0; }
    if (argc >= 2 && !strcmp(argv[1], "impresoras")) { scan_impresoras(); return 0; }
    if (argc >= 3 && !strcmp(argv[1], "puertos")) { scan_puertos(argv[2]); return 0; }
    fprintf(stderr, "uso: octo-scan red | puertos IP\n");
    return 2;
}
