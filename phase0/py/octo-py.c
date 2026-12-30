/* octo-py: tentáculo Python de OCTOPUS. Portero de una jaula armada con Bubblewrap (bwrap):
 *   - bwrap aísla: sin red, sin ver procesos, discos ni el pendrive; raíz de solo lectura; solo se escribe en
 *     /trabajo y /tmp, con tamaño limitado; corre como nobody (nunca root), sin capacidades ni namespaces anidados
 *   - octo-py pone los límites (CPU, RAM, archivos, procesos, tiempo, salida), el filtro seccomp y el registro
 *   - tiempo máximo: al vencer se mata la jaula entera
 *   - RAM y procesos limitados para TODA la jaula (cgroup v2), no solo por proceso
 * Si el kernel no permite armar la jaula completa, NO corre el código.
 * Uso:
 *   octo-py probar ARCHIVO.py [DATO]   corre el programa; DATO llega por stdin y como sys.argv[1]
 *   octo-py revisar ARCHIVO.py         solo revisa la sintaxis (también dentro de la jaula)
 *   octo-py estado                     dice si la jaula y el runtime están listos
 * Variables: OCTO_PY_RAIZ (runtime, /octopus/python), OCTO_PY_TIEMPO (s, 20), OCTO_PY_CPU (s, 10),
 *            OCTO_PY_RAM_MB (512), OCTO_PY_DISCO_MB (32), OCTO_PY_CGROUP (/sys/fs/cgroup),
 *            OCTO_PY_BWRAP (/usr/bin/bwrap), OCTO_PY_SALIDA (carpeta donde copiar los archivos que cree el programa).
 *            OCTO_PY_CAPS (capacidades aprobadas por el dueño: red_local,archivo), OCTO_PY_ARCHIVO (archivo que eligió el dueño),
 *            OCTO_PY_EXTRA (bibliotecas que el dueño bajó de PyPI, /var/lib/octopus/extra; se ven de solo lectura en /extra),
 *            OCTO_PY_SIN_DNS (1 = probando: tampoco puerto 53).
 * red_local: el programa solo llega a la red privada propia (la /24 del adaptador). Lo corta el kernel con dos filtros BPF atados
 *   al cgroup de esta jaula (conexión y cada paquete): ni internet, ni este mismo equipo, ni IPv6. Sin filtro no hay red.
 * archivo: una copia en RAM del archivo elegido, de solo lectura, en /archivo (ruta en OCTO_ARCHIVO).
 * Compilado con -DOCTO_DESARROLLO acepta correr sin cgroup v2 (solo para pruebas en la PC de desarrollo).
 * Salida: lo que imprime el programa; código de salida del programa, 124 si se cortó por tiempo,
 *         3 si no se pudo armar la jaula.
 * Autor: Nicolás Bergese. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <dirent.h>
#include <poll.h>
#include <signal.h>
#include <stddef.h>
#include <time.h>
#include <unistd.h>
#include <grp.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <linux/audit.h>
#include <linux/bpf.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <ifaddrs.h>
#include "../common/acciones.h"

#define NADIE 65534
#define MAX_CODIGO (256 * 1024)
#define MAX_DATO (32 * 1024)
#define MAX_SALIDA (64 * 1024)

static int num(const char *var, int def) { const char *e = getenv(var); int v = e ? atoi(e) : 0; return v > 0 ? v : def; }
static const char *bin_bwrap(void) { const char *e = getenv("OCTO_PY_BWRAP"); return e && e[0] ? e : "/usr/bin/bwrap"; }
static const char *raiz_py(void) { const char *e = getenv("OCTO_PY_RAIZ"); return e && e[0] ? e : "/octopus/python"; }

/* ---------- capacidades aprobadas: red local y archivo elegido ---------- */
static int cap_red, red_dns;                   /* 1 si la jaula tiene la red propia; red_dns = puerto 53 permitido */
static unsigned red_ip, red_base;              /* este equipo y su /24, en orden de máquina */
static char archivo_en[160], dir_arch[72];     /* el archivo elegido, visto desde la jaula, y su carpeta en RAM */
static int tiene_cap(const char *c) {
    const char *e = getenv("OCTO_PY_CAPS"); size_t l = strlen(c);
    for (const char *p = e; p && *p; p = strchr(p, ',') ? strchr(p, ',') + 1 : NULL) if (!strncmp(p, c, l) && (!p[l] || p[l] == ',')) return 1;
    return 0;
}
static int privada(unsigned h) { return (h >> 24) == 10 || (h >> 20) == 0xAC1 || (h >> 16) == 0xC0A8; }
static int red_propia(void) {                  /* primero el adaptador que sale al router; si no, el primero con red privada */
    char rt[IFNAMSIZ + 1] = "", l[256]; FILE *f = fopen("/proc/net/route", "r");
    while (f && fgets(l, sizeof l, f)) { char n[IFNAMSIZ + 1]; unsigned long d; if (sscanf(l, "%16s %lx", n, &d) == 2 && !d && strcmp(n, "Iface")) { snprintf(rt, sizeof rt, "%s", n); break; } }
    if (f) fclose(f);
    struct ifaddrs *a = NULL, *x; if (getifaddrs(&a)) return 0;
    for (int v = 0; v < 2 && !red_ip; v++) for (x = a; x && !red_ip; x = x->ifa_next) {
        if (!x->ifa_addr || x->ifa_addr->sa_family != AF_INET || (x->ifa_flags & IFF_LOOPBACK) || !(x->ifa_flags & IFF_UP) || (!v && strcmp(x->ifa_name, rt))) continue;
        unsigned h = ntohl(((struct sockaddr_in *)x->ifa_addr)->sin_addr.s_addr); if (privada(h)) red_ip = h;
    }
    freeifaddrs(a); red_base = red_ip & 0xFFFFFF00u; return red_ip != 0;
}
#define BI(c, d, s, o, i) ((struct bpf_insn){.code = (c), .dst_reg = (d), .src_reg = (s), .off = (o), .imm = (int)(i)})
static int bpf_poner(int fcg, int tipo, int donde, const struct bpf_insn *p, int n) {
    union bpf_attr a; memset(&a, 0, sizeof a);
    a.prog_type = tipo; a.expected_attach_type = donde; a.insns = (unsigned long)p; a.insn_cnt = n; a.license = (unsigned long)"GPL";
    int fd = (int)syscall(__NR_bpf, BPF_PROG_LOAD, &a, sizeof a); if (fd < 0) return -1;
    memset(&a, 0, sizeof a); a.target_fd = fcg; a.attach_bpf_fd = fd; a.attach_type = donde;
    int r = (int)syscall(__NR_bpf, BPF_PROG_ATTACH, &a, sizeof a); close(fd); return r;
}
/* solo la /24 propia, sin este equipo; probando, tampoco DNS. Devuelve 0 si los dos filtros quedaron puestos. */
static int cercar_red(const char *cgr) {
    int fcg = open(cgr, O_RDONLY | O_DIRECTORY | O_CLOEXEC); if (fcg < 0) return -1;
    enum { J32 = BPF_JMP32 | BPF_JNE | BPF_K, E32 = BPF_JMP32 | BPF_JEQ | BPF_K, SI = 1000, NO = 1001,      /* saltos a "pasa" y "se corta" */
           MR = BPF_ALU64 | BPF_MOV | BPF_X, MK = BPF_ALU64 | BPF_MOV | BPF_K, AK = BPF_ALU64 | BPF_ADD | BPF_K, CAB = -24, LEER = 26 /* bpf_skb_load_bytes */ };
    struct bpf_insn sale[] = {                 /* cada paquete que sale (TCP, UDP, lo que sea): se copia la cabecera IP a la pila y se mira */
        BI(MR, 6, 1, 0, 0), BI(MK, 2, 0, 0, 0), BI(MR, 3, 10, 0, 0), BI(AK, 3, 0, 0, CAB), BI(MK, 4, 0, 0, 20), BI(BPF_JMP | BPF_CALL, 0, 0, 0, LEER),
        BI(BPF_JMP | BPF_JNE | BPF_K, 0, 0, NO, 0),
        BI(BPF_LDX | BPF_MEM | BPF_B, 0, 10, CAB, 0), BI(BPF_ALU | BPF_RSH | BPF_K, 0, 0, 0, 4), BI(J32, 0, 0, NO, 4),      /* solo IPv4 */
        BI(BPF_LDX | BPF_MEM | BPF_W, 0, 10, CAB + 16, 0), BI(BPF_ALU | BPF_END | BPF_TO_BE, 0, 0, 0, 32), BI(E32, 0, 0, NO, red_ip),   /* este equipo no */
        BI(BPF_ALU | BPF_AND | BPF_K, 0, 0, 0, 0xFFFFFF00u), BI(J32, 0, 0, NO, red_base),                                    /* la /24 propia */
        BI(MK, 7, 0, 0, red_dns), BI(E32, 7, 0, SI, 1),
        BI(BPF_LDX | BPF_MEM | BPF_B, 0, 10, CAB + 9, 0), BI(E32, 0, 0, 1, 17), BI(J32, 0, 0, SI, 6),                        /* UDP o TCP: ¿puerto 53? */
        BI(BPF_LDX | BPF_MEM | BPF_B, 2, 10, CAB, 0), BI(BPF_ALU | BPF_AND | BPF_K, 2, 0, 0, 15), BI(BPF_ALU | BPF_LSH | BPF_K, 2, 0, 0, 2), BI(AK, 2, 0, 0, 2),
        BI(MR, 1, 6, 0, 0), BI(MR, 3, 10, 0, 0), BI(AK, 3, 0, 0, -4), BI(MK, 4, 0, 0, 2), BI(BPF_JMP | BPF_CALL, 0, 0, 0, LEER), BI(BPF_JMP | BPF_JNE | BPF_K, 0, 0, NO, 0),
        BI(BPF_LDX | BPF_MEM | BPF_H, 0, 10, -4, 0), BI(BPF_ALU | BPF_END | BPF_TO_BE, 0, 0, 0, 16), BI(E32, 0, 0, NO, 53),
        BI(MK, 0, 0, 0, 1), BI(BPF_JMP | BPF_EXIT, 0, 0, 0, 0), BI(MK, 0, 0, 0, 0), BI(BPF_JMP | BPF_EXIT, 0, 0, 0, 0)};
    struct bpf_insn conecta[] = {              /* connect(): el error llega enseguida en vez de esperar */
        BI(BPF_LDX | BPF_MEM | BPF_W, 2, 1, offsetof(struct bpf_sock_addr, user_ip4), 0), BI(BPF_ALU | BPF_END | BPF_TO_BE, 2, 0, 0, 32),
        BI(E32, 2, 0, NO, red_ip), BI(BPF_ALU | BPF_AND | BPF_K, 2, 0, 0, 0xFFFFFF00u), BI(J32, 2, 0, NO, red_base),
        BI(MK, 0, 0, 0, 1), BI(BPF_JMP | BPF_EXIT, 0, 0, 0, 0), BI(MK, 0, 0, 0, 0), BI(BPF_JMP | BPF_EXIT, 0, 0, 0, 0)};
    struct { struct bpf_insn *p; int n; } L[] = {{sale, sizeof sale / sizeof *sale}, {conecta, sizeof conecta / sizeof *conecta}};
    for (int k = 0; k < 2; k++) for (int i = 0; i < L[k].n; i++)               /* las dos últimas parejas son "pasa" y "se corta" */
        if (L[k].p[i].off == SI) L[k].p[i].off = (short)(L[k].n - 4 - i - 1); else if (L[k].p[i].off == NO) L[k].p[i].off = (short)(L[k].n - 2 - i - 1);
    int r = bpf_poner(fcg, BPF_PROG_TYPE_CGROUP_SKB, BPF_CGROUP_INET_EGRESS, sale, sizeof sale / sizeof *sale) ||
            bpf_poner(fcg, BPF_PROG_TYPE_CGROUP_SOCK_ADDR, BPF_CGROUP_INET4_CONNECT, conecta, sizeof conecta / sizeof *conecta);
    int e = errno; close(fcg); errno = e; return r ? -1 : 0;
}

static void muere(const char *que) {           /* corre dentro de la jaula en armado: avisa por la salida y sale */
    fprintf(stderr, "[octo-py] no pude armar la jaula (%s: %s)\n", que, strerror(errno));
    _exit(3);
}

/* ---------- seccomp: llamadas que ningún programa de la jaula necesita ---------- */
static int filtro_seccomp(int fd) {      /* escribe el filtro en fd; bwrap lo carga justo antes de Python */
#if defined(__x86_64__)
#define ARCH AUDIT_ARCH_X86_64
#elif defined(__i386__)
#define ARCH AUDIT_ARCH_I386
#endif
    static const int prohibidas[] = {
#ifdef __NR_ptrace
        __NR_ptrace,
#endif
#ifdef __NR_process_vm_readv
        __NR_process_vm_readv, __NR_process_vm_writev,
#endif
#ifdef __NR_listen
        __NR_listen,                           /* ningún programa espera conexiones de afuera */
#endif
        __NR_mount, __NR_umount2, __NR_pivot_root, __NR_chroot, __NR_unshare, __NR_setns,
#ifdef __NR_bpf
        __NR_bpf,
#endif
#ifdef __NR_perf_event_open
        __NR_perf_event_open,
#endif
        __NR_keyctl, __NR_add_key, __NR_request_key, __NR_kexec_load, __NR_init_module,
        __NR_finit_module, __NR_delete_module, __NR_reboot, __NR_swapon, __NR_swapoff,
#ifdef __NR_userfaultfd
        __NR_userfaultfd,
#endif
#ifdef __NR_io_uring_setup
        __NR_io_uring_setup,
#endif
#ifdef __NR_open_by_handle_at
        __NR_open_by_handle_at,
#endif
#ifdef __NR_fsopen
        __NR_fsopen, __NR_fsmount, __NR_move_mount, __NR_open_tree,
#endif
        __NR_acct, __NR_settimeofday, __NR_sethostname, __NR_setdomainname,
#ifdef __NR_pidfd_getfd
        __NR_pidfd_getfd,
#endif
#ifdef __NR_kcmp
        __NR_kcmp,
#endif
#ifdef __NR_process_madvise
        __NR_process_madvise,
#endif
#ifdef __NR_process_mrelease
        __NR_process_mrelease,
#endif
#ifdef __NR_fanotify_init
        __NR_fanotify_init, __NR_fanotify_mark,
#endif
#ifdef __NR_name_to_handle_at
        __NR_name_to_handle_at,
#endif
    };
    enum { N = sizeof prohibidas / sizeof *prohibidas };
    struct sock_filter f[20 + 2 * N];
    int i = 0;
    f[i++] = (struct sock_filter)BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, arch));
    f[i++] = (struct sock_filter)BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, ARCH, 1, 0);
    f[i++] = (struct sock_filter)BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_KILL_PROCESS);
    f[i++] = (struct sock_filter)BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, nr));
#if defined(__x86_64__)
    f[i++] = (struct sock_filter)BPF_JUMP(BPF_JMP | BPF_JGE | BPF_K, 0x40000000, 0, 1);   /* x32: afuera */
    f[i++] = (struct sock_filter)BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | EPERM);
#endif
    /* sockets: solo locales (AF_UNIX); ni internet ni paquetes crudos ni netlink */
    static const int con_dominio[] = {__NR_socket, __NR_socketpair};
    for (int k = 0; k < 2; k++) {
        f[i++] = (struct sock_filter)BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, (unsigned)con_dominio[k], 0, 4);
        f[i++] = (struct sock_filter)BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, args[0]));
        /* con red local: IPv4 en vez de sockets locales (los abstractos del sistema se verían); el destino lo cerca el kernel (BPF) */
        f[i++] = (struct sock_filter)BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, cap_red && !k ? AF_INET : AF_UNIX, 0, 1);
        f[i++] = (struct sock_filter)BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW);
        f[i++] = (struct sock_filter)BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | EPERM);
    }
    for (int k = 0; k < N; k++) {
        f[i++] = (struct sock_filter)BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, (unsigned)prohibidas[k], 0, 1);
        f[i++] = (struct sock_filter)BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | EPERM);
    }
    f[i++] = (struct sock_filter)BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW);
    ssize_t t = (ssize_t)(sizeof *f * (size_t)i);
    return write(fd, f, (size_t)t) == t ? 0 : -1;
}

/* ---------- cgroup v2: RAM y procesos para toda la jaula ---------- */
static char cg[256];                           /* cgroup de esta ejecución ("" = sin cgroup, solo en desarrollo) */
static const char *raiz_cg(void) { const char *e = getenv("OCTO_PY_CGROUP"); return e && e[0] ? e : "/sys/fs/cgroup"; }
static int escribir_cg(const char *dir, const char *arch, const char *val) {
    char p[320]; snprintf(p, sizeof p, "%s/%s", dir, arch);
    int fd = open(p, O_WRONLY | O_CLOEXEC); if (fd < 0) return -1;
    int r = write(fd, val, strlen(val)) == (ssize_t)strlen(val) ? 0 : -1; close(fd); return r;
}
static int crear_cgroup(char *motivo, size_t nm) {
    const char *r = raiz_cg(); char p[256], v[64];
    snprintf(p, sizeof p, "%s/cgroup.controllers", r);
    char *c = leer_archivo(p, 400);
    int ok = c && strstr(c, "memory") && strstr(c, "pids"); free(c);
    if (!ok) { snprintf(motivo, nm, "no hay cgroup v2 con memoria y pids en %s", r); return -1; }
    escribir_cg(r, "cgroup.subtree_control", "+memory +pids");
    snprintf(p, sizeof p, "%s/octo-py", r);
    if (mkdir(p, 0755) && errno != EEXIST) { snprintf(motivo, nm, "no pude crear %s", p); return -1; }
    if (escribir_cg(p, "cgroup.subtree_control", "+memory +pids")) { snprintf(motivo, nm, "no pude habilitar memoria/pids en %s", p); return -1; }
    snprintf(cg, sizeof cg, "%s/octo-py/%d", r, (int)getpid());
    if (mkdir(cg, 0755) && errno != EEXIST) { snprintf(motivo, nm, "no pude crear %s", cg); cg[0] = 0; return -1; }
    snprintf(v, sizeof v, "%ld", (long)num("OCTO_PY_RAM_MB", 512) << 20);
    if (escribir_cg(cg, "memory.max", v) || escribir_cg(cg, "pids.max", cap_red ? "96" : "32")) {
        snprintf(motivo, nm, "no pude poner los límites en %s", cg); rmdir(cg); cg[0] = 0; return -1;
    }
    escribir_cg(cg, "memory.swap.max", "0");     /* sin swap configurado no existe: está bien */
    return 0;
}
static int sin_ram_cg(void) {                  /* 1 si el kernel mató algo de la jaula por falta de RAM */
    char p[300]; snprintf(p, sizeof p, "%s/memory.events", cg);
    char *b = leer_archivo(p, 2000), *s; int n = 0;
    if (b && (s = strstr(b, "oom_kill "))) n = atoi(s + 9);
    free(b); return n > 0;
}
static void borrar_cgroup(void) {
    if (!cg[0]) return;
    for (int i = 0; i < 40 && rmdir(cg) && errno == EBUSY; i++) poll(NULL, 0, 50);
}

/* ---------- la jaula: límites propios + Bubblewrap ---------- */
static int memoria(const char *nombre, const void *datos, size_t n) {   /* archivo en RAM para pasarle a bwrap */
    int fd = memfd_create(nombre, 0); if (fd < 0) return -1;
    if (n && write(fd, datos, n) != (ssize_t)n) { close(fd); return -1; }
    lseek(fd, 0, SEEK_SET); return fd;
}
#define TRABAJO "/run/octopus/py-trabajo"
static char trabajo[64];                       /* tmpfs con tamaño fijo que la jaula ve como /trabajo */
static int crear_trabajo(void) {
    char o[96]; mkdir("/run/octopus", 0755); mkdir(TRABAJO, 0755);
    snprintf(trabajo, sizeof trabajo, TRABAJO "/%d", (int)getpid());
    if (mkdir(trabajo, 0755) && errno != EEXIST) return -1;
    snprintf(o, sizeof o, "size=%dm,nr_inodes=4096,mode=700,uid=%d,gid=%d", num("OCTO_PY_DISCO_MB", 32), NADIE, NADIE);
    return mount("trabajo", trabajo, "tmpfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, o);
}
/* copia en RAM del archivo que eligió el dueño: la jaula ve solo esa copia, de solo lectura y con su nombre */
static int traer_archivo(const char *ruta, char *motivo, size_t nm) {
    int in = open(ruta, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC); struct stat st;
    if (in < 0 || fstat(in, &st) || !S_ISREG(st.st_mode)) { snprintf(motivo, nm, "no pude abrir el archivo elegido"); if (in >= 0) close(in); return -1; }
    long libre = 0; char l[128]; FILE *f = fopen("/proc/meminfo", "r");
    while (f && fgets(l, sizeof l, f)) sscanf(l, "MemAvailable: %ld", &libre);
    if (f) fclose(f);
    long tope = libre / 4096; if (tope > 256) tope = 256;                          /* en MB: un cuarto de la RAM libre, hasta 256 */
    if (st.st_size > (off_t)tope << 20) { snprintf(motivo, nm, "el archivo es demasiado grande para este equipo (más de %ld MB)", tope); close(in); return -1; }
    char o[96], p[240], n[100] = "archivo"; const char *b = strrchr(ruta, '/'); b = b ? b + 1 : ruta; int bien = strlen(b) < sizeof n && b[0] != '-' && b[0] != '.';
    for (const char *c = b; *c; c++) if ((unsigned char)*c < 32 || *c == 127) bien = 0;
    if (bien) snprintf(n, sizeof n, "%s", b);
    snprintf(dir_arch, sizeof dir_arch, "%s-a", trabajo);
    if (mkdir(dir_arch, 0755) && errno != EEXIST) { dir_arch[0] = 0; close(in); return -1; }
    snprintf(o, sizeof o, "size=%ldk,mode=755", (long)(st.st_size / 1024) + 64);
    if (mount("archivo", dir_arch, "tmpfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, o)) { rmdir(dir_arch); dir_arch[0] = 0; close(in); return -1; }
    snprintf(p, sizeof p, "%s/%s", dir_arch, n); int out = open(p, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0444), ok = out >= 0; static char t[65536]; ssize_t k;
    while (ok && (k = read(in, t, sizeof t)) > 0) if (write(out, t, (size_t)k) != k) ok = 0;
    if (out >= 0) { fchmod(out, 0444); close(out); }
    close(in); if (!ok) { snprintf(motivo, nm, "no pude copiar el archivo elegido"); return -1; }
    snprintf(archivo_en, sizeof archivo_en, "/archivo/%s", n); return 0;
}
static void borrar_trabajo(void) { if (dir_arch[0]) { umount2(dir_arch, MNT_DETACH); rmdir(dir_arch); }
    if (trabajo[0]) { umount2(trabajo, MNT_DETACH); rmdir(trabajo); } }

/* Copia a OCTO_PY_SALIDA los archivos que dejó el programa en /trabajo. Solo archivos comunes del primer nivel (nunca
 * enlaces), con nombre simple, sin pisar nada y sin permiso de ejecución. Los entrega al dueño de la carpeta. */
static void entregar(void) {
    const char *sal = getenv("OCTO_PY_SALIDA"); if (!sal || !sal[0]) return;
    int ds = open(sal, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC); struct stat sd;
    DIR *d = opendir(trabajo); struct dirent *e;
    if (ds < 0 || fstat(ds, &sd) || !d) { if (ds >= 0) close(ds); if (d) closedir(d); return; }
    for (int n = 0; n < 20 && (e = readdir(d)); ) {
        const char *x = e->d_name; int mal = x[0] == '.' || x[0] == '-' || strlen(x) > 100;
        for (const char *c = x; *c; c++) if ((unsigned char)*c < 32 || *c == 127) mal = 1;
        if (mal) continue;
        int in = openat(dirfd(d), x, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC); struct stat st;
        if (in < 0) continue;
        if (fstat(in, &st) || !S_ISREG(st.st_mode)) { close(in); continue; }
        char fin[140]; const char *p = strrchr(x, '.'); int base = p ? (int)(p - x) : (int)strlen(x), out = -1;
        for (int k = 1; k < 1000 && out < 0; k++) {
            if (k == 1) snprintf(fin, sizeof fin, "%s", x); else snprintf(fin, sizeof fin, "%.*s (%d)%s", base, x, k, p ? p : "");
            out = openat(ds, fin, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0644);
            if (out < 0 && errno != EEXIST) break;
        }
        int ok = out >= 0; char b[65536]; ssize_t k;
        while (ok && (k = read(in, b, sizeof b)) > 0) if (write(out, b, (size_t)k) != k) ok = 0;
        if (out >= 0) { if (fchown(out, sd.st_uid, sd.st_gid)) {} if (close(out)) ok = 0; if (!ok) unlinkat(ds, fin, 0); }
        close(in); n++;
        if (ok) printf("[archivo creado: %s/%s]\n", sal, fin); else printf("[octo-py] no pude guardar %s\n", x);
    }
    closedir(d); close(ds);
}

/* hijo: entra al cgroup, pone los límites, deja de ser root y se convierte en bwrap */
static void lanzar(int in, int out, int info, const char *codigo, size_t lcod, const char *dato, int con_dato, int revisar) {
    static const char PASSWD[] = "nobody:x:65534:65534:jaula:/trabajo:/bin/false\n", GRUPO[] = "nogroup:x:65534:\n";
    const char *r = raiz_py();
    int fp = memoria("programa", codigo, lcod), fu = memoria("passwd", PASSWD, sizeof PASSWD - 1), fg = memoria("group", GRUPO, sizeof GRUPO - 1), fs = memoria("seccomp", NULL, 0);
    if (fp < 0 || fu < 0 || fg < 0 || fs < 0 || filtro_seccomp(fs)) muere("preparar");
    lseek(fs, 0, SEEK_SET);
    dup2(in, 0); dup2(out, 1); dup2(out, 2);
    /* descriptores fijos: 3 programa, 4 passwd, 5 group, 6 seccomp, 7 informe; el resto se cierra */
    int de[5] = {fp, fu, fg, fs, info};
    for (int i = 0; i < 5; i++) if ((de[i] = fcntl(de[i], F_DUPFD, 100)) < 0) muere("descriptores");
    for (int i = 0; i < 5; i++) if (dup2(de[i], 3 + i) < 0) muere("descriptores");
#ifdef __NR_close_range
    if (syscall(__NR_close_range, 8u, ~0u, 0u))
#endif
    { long m = sysconf(_SC_OPEN_MAX); if (m < 1024 || m > 1 << 20) m = 1 << 16; for (long fd = 8; fd < m; fd++) close((int)fd); }
    struct rlimit l;
    l.rlim_cur = l.rlim_max = num("OCTO_PY_CPU", 10); if (setrlimit(RLIMIT_CPU, &l)) muere("límite de CPU");
    l.rlim_cur = l.rlim_max = (rlim_t)num("OCTO_PY_RAM_MB", 512) << 20; if (setrlimit(RLIMIT_AS, &l)) muere("límite de RAM");
    l.rlim_cur = l.rlim_max = 16u << 20; if (setrlimit(RLIMIT_FSIZE, &l)) muere("límite de archivo");
    l.rlim_cur = l.rlim_max = cap_red ? 512 : 64; if (setrlimit(RLIMIT_NOFILE, &l)) muere("límite de descriptores");
    l.rlim_cur = l.rlim_max = 0; if (setrlimit(RLIMIT_CORE, &l)) muere("límite de volcado");
    l.rlim_cur = l.rlim_max = cap_red ? 128 : 64; if (setrlimit(RLIMIT_NPROC, &l)) muere("límite de procesos");
    if (chdir("/") || setgroups(0, NULL) || setgid(NADIE) || setuid(NADIE)) muere("nobody");
    if (setuid(0) == 0 || getuid() != NADIE) { errno = EPERM; muere("privilegios"); }
    if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0)) muere("no_new_privs");

    char u[512], li[512], l64[512], tam[32]; const char *a[96]; int n = 0;
    snprintf(u, sizeof u, "%s/usr", r); snprintf(li, sizeof li, "%s/lib", r); snprintf(l64, sizeof l64, "%s/lib64", r);
    snprintf(tam, sizeof tam, "%ld", (long)num("OCTO_PY_DISCO_MB", 32) << 20);
#define A(...) do { const char *v_[] = {__VA_ARGS__}; for (size_t i_ = 0; i_ < sizeof v_ / sizeof *v_; i_++) a[n++] = v_[i_]; } while (0)
    A("bwrap", "--unshare-user", "--unshare-ipc", "--unshare-pid", "--unshare-uts", "--unshare-cgroup-try", "--disable-userns");
    char red[40]; struct in_addr ia = {htonl(red_base)}; snprintf(red, sizeof red, "%s/24", inet_ntoa(ia));
    if (cap_red) A("--setenv", "OCTO_RED", red); else A("--unshare-net");
    if (archivo_en[0]) A("--ro-bind", dir_arch, "/archivo", "--setenv", "OCTO_ARCHIVO", archivo_en);
    A("--die-with-parent", "--new-session", "--hostname", "jaula", "--cap-drop", "ALL", "--json-status-fd", "7", "--seccomp", "6");
    A("--setenv", "LD_LIBRARY_PATH", "/lib/x86_64-linux-gnu");   /* solo adentro: no mezclar con las bibliotecas del sistema */
    A("--ro-bind", u, "/usr", "--ro-bind", li, "/lib", "--ro-bind", l64, "/lib64");
    const char *ex = getenv("OCTO_PY_EXTRA"); ex = ex && ex[0] ? ex : "/var/lib/octopus/extra"; if (!access(ex, R_OK | X_OK)) A("--ro-bind", ex, "/extra");      /* octo.pth las suma al final del camino */
    A("--dir", "/dev", "--dev-bind", "/dev/null", "/dev/null", "--dev-bind", "/dev/zero", "/dev/zero");
    A("--dev-bind", "/dev/urandom", "/dev/urandom", "--dev-bind", "/dev/random", "/dev/random");
    A("--ro-bind-data", "4", "/etc/passwd", "--ro-bind-data", "5", "/etc/group", "--perms", "0444", "--ro-bind-data", "3", "/programa.py");
    A("--bind", trabajo, "/trabajo", "--size", tam, "--tmpfs", "/tmp", "--remount-ro", "/", "--chdir", "/trabajo");
    A("--", "/usr/bin/python3", "-I", "-B");
    if (revisar) A("-c", "src = open('/programa.py', encoding='utf-8').read()\ncompile(src, 'programa.py', 'exec')\nprint('sintaxis ok')");
    else { A("/programa.py"); if (con_dato) A(dato); }
    a[n] = NULL;
#undef A
    /* hora del equipo: en la jaula no está /etc/localtime, va como diferencia fija con UTC ("<-03>3") */
    char tz[40]; time_t ya = time(0); struct tm lt; localtime_r(&ya, &lt); int mi = (int)(lt.tm_gmtoff / 60), am = abs(mi);
    snprintf(tz, sizeof tz, "TZ=<%c%02d>%s%d:%02d", mi < 0 ? '-' : '+', am / 60, mi < 0 ? "" : "-", am / 60, am % 60);
    char *env[] = {tz, "PATH=/usr/bin", "HOME=/trabajo", "TMPDIR=/tmp", "LANG=C.UTF-8", "PYTHONIOENCODING=utf-8",
                   "PYTHONDONTWRITEBYTECODE=1", "OPENBLAS_NUM_THREADS=1", "OMP_NUM_THREADS=1", "MPLBACKEND=Agg", "MPLCONFIGDIR=/tmp",
                   /* sin AVX (Sempron, Celeron viejos) OpenBLAS a veces adivina mal el procesador y numpy muere: se lo decimos */
                   __builtin_cpu_supports("avx") ? NULL : "OPENBLAS_CORETYPE=Prescott", NULL};
    execve(bin_bwrap(), (char *const *)a, env);
    muere("bwrap");
}

static int probar(const char *archivo, const char *dato, int revisar) {
    char *codigo = leer_archivo(archivo, MAX_CODIGO + 1);
    if (!codigo) { fprintf(stderr, "[octo-py] no pude leer %s\n", archivo); return 2; }
    size_t lcod = strlen(codigo);
    if (lcod > MAX_CODIGO) { fprintf(stderr, "[octo-py] el programa supera %d KB\n", MAX_CODIGO / 1024); free(codigo); return 2; }
    size_t ldat = dato ? strlen(dato) : 0;
    if (ldat > MAX_DATO) { fprintf(stderr, "[octo-py] el dato supera %d KB\n", MAX_DATO / 1024); free(codigo); return 2; }
    char py[512]; snprintf(py, sizeof py, "%s/usr/bin/python3", raiz_py());
    if (access(py, X_OK)) { fprintf(stderr, "[octo-py] no hay runtime de Python en %s\n", raiz_py()); free(codigo); return 3; }

    if (access(bin_bwrap(), X_OK)) { fprintf(stderr, "[octo-py] falta Bubblewrap (%s): no corro código sin jaula\n", bin_bwrap()); registrar("python", "sin_jaula", "falta bwrap"); free(codigo); return 3; }
    /* si falta cualquier protección, no se corre */
    char motivo[300] = "";
    int quiere_red = !revisar && tiene_cap("red_local"); const char *arch = !revisar && tiene_cap("archivo") ? getenv("OCTO_PY_ARCHIVO") : NULL;
    if (quiere_red) { cap_red = red_propia(); red_dns = !getenv("OCTO_PY_SIN_DNS"); }      /* sin red privada: corre, pero aislado */
    if (crear_cgroup(motivo, sizeof motivo)) {
#ifdef OCTO_DESARROLLO
        registrar("python", "desarrollo_sin_cgroup", motivo);   /* solo en la PC de desarrollo */
#else
        fprintf(stderr, "[octo-py] no puedo limitar la RAM de la jaula (%s): no corro código sin límites\n", motivo);
        registrar("python", "sin_jaula", motivo); free(codigo); return 3;
#endif
    }
    if (crear_trabajo()) {
        fprintf(stderr, "[octo-py] no pude armar la carpeta de trabajo (%s)\n", strerror(errno)); free(codigo); borrar_trabajo(); borrar_cgroup(); return 3;
    }
    if (cap_red && (!cg[0] || cercar_red(cg))) {                                /* sin cerco no hay red: no se corre */
        fprintf(stderr, "[octo-py] no puedo cercar la red de la jaula (%s): no corro programas con red local\n", cg[0] ? strerror(errno) : "sin cgroup");
        registrar("python", "sin_cerco_de_red", cg[0] ? strerror(errno) : "sin cgroup"); free(codigo); borrar_trabajo(); borrar_cgroup(); return 3;
    }
    if (arch && arch[0] && traer_archivo(arch, motivo, sizeof motivo)) {
        fprintf(stderr, "[octo-py] %s\n", motivo[0] ? motivo : strerror(errno)); free(codigo); borrar_trabajo(); borrar_cgroup(); return 2;
    }
    int po[2], pi[2], pj[2];
    if (pipe2(po, O_CLOEXEC) || pipe2(pi, O_CLOEXEC) || pipe2(pj, O_CLOEXEC)) { perror("pipe"); borrar_trabajo(); borrar_cgroup(); return 3; }
    signal(SIGPIPE, SIG_IGN);
    pid_t pid = fork();
    if (pid < 0) { perror("fork"); borrar_trabajo(); borrar_cgroup(); return 3; }
    if (pid == 0) {
        close(po[0]); close(pi[1]); close(pj[0]); signal(SIGPIPE, SIG_DFL);
        if (cg[0] && escribir_cg(cg, "cgroup.procs", "0")) muere("cgroup");   /* todo lo que lance queda adentro */
        lanzar(pi[0], po[1], pj[1], codigo, lcod, dato ? dato : "", dato != NULL, revisar);
    }
    close(pj[1]);
    close(po[1]); close(pi[0]); free(codigo);
    if (ldat && write(pi[1], dato, ldat) < 0) {}
    close(pi[1]);

    int tiempo = num("OCTO_PY_TIEMPO", cap_red ? 60 : 20);
    struct timespec t0; clock_gettime(CLOCK_MONOTONIC, &t0);
    static char sal[MAX_SALIDA + 1]; size_t ls = 0; int cortado = 0, recortada = 0, st = 0;
    for (;;) {
        struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
        long resta = (t0.tv_sec + tiempo - t.tv_sec) * 1000 + (t0.tv_nsec - t.tv_nsec) / 1000000;
        if (resta <= 0) { cortado = 1; break; }
        struct pollfd p = {po[0], POLLIN, 0};
        if (poll(&p, 1, resta > 500 ? 500 : (int)resta) <= 0) continue;
        char b[4096]; ssize_t k = read(po[0], b, sizeof b);
        if (k <= 0) break;
        size_t c = (size_t)k; if (ls + c > MAX_SALIDA) { c = MAX_SALIDA - ls; recortada = 1; }
        memcpy(sal + ls, b, c); ls += c;
    }
    close(po[0]);
    if (cortado) { if (cg[0]) escribir_cg(cg, "cgroup.kill", "1"); kill(pid, SIGKILL); }
    waitpid(pid, &st, 0);
    if (cg[0]) escribir_cg(cg, "cgroup.kill", "1");                           /* que no quede nada vivo */
    char inf[1024]; ssize_t li = 0, kj; fcntl(pj[0], F_SETFL, O_NONBLOCK);     /* informe de bwrap: ¿llegó a correr el programa? */
    while (li < (ssize_t)sizeof inf - 1 && (kj = read(pj[0], inf + li, sizeof inf - 1 - (size_t)li)) > 0) li += kj;
    inf[li] = 0; close(pj[0]);
    int corrio = strstr(inf, "\"exit-code\"") != NULL;
    int oom = cg[0] && sin_ram_cg();
    borrar_cgroup();
    sal[ls] = 0;
    fwrite(sal, 1, ls, stdout);
    if (ls && sal[ls - 1] != '\n') putchar('\n');
    int rc;
    if (recortada) printf("[octo-py] la salida se recortó en %d KB\n", MAX_SALIDA / 1024);
    if (oom) printf("[octo-py] la jaula se quedó sin RAM (límite %d MB para todo el programa)\n", num("OCTO_PY_RAM_MB", 512));
    if (cortado) { printf("[octo-py] cortado: pasó el tiempo límite (%d s)\n", tiempo); rc = 124; }
    else if (!oom && !corrio) { printf("[octo-py] Bubblewrap no pudo armar la jaula: no corrí el programa\n"); registrar("python", "sin_jaula", sal); rc = 3; }
    else if (WIFSIGNALED(st) || WEXITSTATUS(st) > 128) {                        /* bwrap informa 128 + señal */
        int s = WIFSIGNALED(st) ? WTERMSIG(st) : WEXITSTATUS(st) - 128;
        printf("[octo-py] el programa terminó por %s\n", s == SIGXCPU || s == SIGKILL ? "pasarse del límite de CPU" : s == SIGSYS ? "usar una llamada prohibida" : strsignal(s));
        rc = 128 + s;
    } else rc = WEXITSTATUS(st);
    if (rc && quiere_red) {
        struct in_addr ia = {htonl(red_base)};
        if (cap_red) printf("[octo-py] la jaula llega solo a los equipos de %s/24%s: el resto (internet, este equipo) está cortado\n", inet_ntoa(ia), red_dns ? "" : ", sin buscar nombres (DNS)");
        else printf("[octo-py] este equipo no está en una red privada: el programa corrió sin red\n");
    }
    if (rc == 0 && !revisar) entregar();
    borrar_trabajo();
    char det[300]; snprintf(det, sizeof det, "%s rc=%d", archivo, rc); registrar("python", revisar ? "revisar" : "probar", det);
    return rc;
}

int main(int argc, char **argv) {
    __builtin_cpu_init();
    if (argc >= 3 && !strcmp(argv[1], "probar")) return probar(argv[2], argc >= 4 ? argv[3] : NULL, 0);
    if (argc == 3 && !strcmp(argv[1], "revisar")) return probar(argv[2], NULL, 1);
    if (argc == 2 && !strcmp(argv[1], "estado")) {
        char py[512]; snprintf(py, sizeof py, "%s/usr/lib/octo-python-version", raiz_py());
        char *v = leer_archivo(py, 32);
        if (!v) { printf("Python: no instalado en %s\n", raiz_py()); return 1; }
        v[strcspn(v, "\n")] = 0; printf("Python %s listo en %s (corre en jaula sin red)\n", v, raiz_py()); free(v); return 0;
    }
    fprintf(stderr, "uso: octo-py probar ARCHIVO.py [DATO]\n       octo-py revisar ARCHIVO.py\n       octo-py estado\n");
    return 1;
}
