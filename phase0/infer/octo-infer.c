/* octo-infer: elige y levanta el cerebro local según la máquina, y lo vigila.
 *   octo-infer iniciar   elige modelo, levanta llama-server en 127.0.0.1, mide la velocidad real y lo cuida (queda corriendo)
 *   octo-infer estado    muestra /run/octopus/ia-local.txt
 * Modelos: archivos .gguf en /data/modelos (OCTODATA o disco), /mnt/medio/modelos (la ISO), /octopus/modelos o /run/octopus/modelos.
 * Cómo elige (función 8): el más grande que entra con holgura en la RAM (o en la placa NVIDIA); después lo MIDE, y si en este procesador
 * escribe demasiado despacio, lo anota y pasa a uno más chico. El dueño puede fijar uno («cerebro usar NOMBRE»).
 *   nivel 1 = sin modelo · nivel 2 = chico (< 2 GB): entiende pedidos con un menú corto · nivel 3 = planifica, comprueba y programa
 * El motor de Alpine trae una variante por procesador, desde x86-64 básico (sin SSE4 ni AVX) hasta AVX-512: ya no hace falta AVX2.
 * Placa NVIDIA (función 10): con nouveau + NVK (Vulkan). Si no puede cargar ahí, prueba con menos capas y al final sin placa.
 * Autor: Nicolás Bergese. */
#include <stdio.h>
#include <time.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/ioctl.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <net/if.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define ESTADO "/run/octopus/ia-local.txt"
#define CAMBIAR "/run/octopus/ia-cambiar"          /* octo-cerebro lo deja cuando hay un modelo nuevo o el dueño eligió otro */
#define LENTO 1.2                                    /* pedacitos por segundo: con menos, contestar lleva minutos */
#define PUERTO 8080

static char hw[64][256]; static int nhw;
static const char *hwget(const char *k) {
    size_t l = strlen(k);
    for (int i = 0; i < nhw; i++) if (!strncmp(hw[i], k, l) && hw[i][l] == '=') return hw[i] + l + 1;
    return "";
}
static int vram; static double v_lee, v_escribe; static int compacto; static char modo[80] = "procesador";
static const char *servidor(void) {
    const char *e = getenv("OCTO_LLAMA"); if (e && e[0]) return e;
    return !access("/usr/bin/llama-server", X_OK) ? "/usr/bin/llama-server" : "/octopus/bin/llama-server";
}
static void estado(const char *est, int nivel, const char *modelo, long mb, const char *motivo) {
    FILE *f = fopen(ESTADO ".tmp", "w"); if (!f) return;
    fprintf(f, "estado=%s\nnivel=%d\nmodelo=%s\nmodelo_mb=%ld\nmotivo=%s\npuerto=%d\ncompacto=%d\nlee=%.1f\nescribe=%.1f\ndonde=%s\nvram_mb=%d\n", est, nivel, modelo, mb, motivo, PUERTO, compacto, v_lee, v_escribe, modo, vram);
    fclose(f); chmod(ESTADO ".tmp", 0644); rename(ESTADO ".tmp", ESTADO);
}
static int termina(const char *s, const char *suf) { size_t a = strlen(s), b = strlen(suf); return a >= b && !strcasecmp(s + a - b, suf); }
static const char *nombre(const char *r) { const char *b = strrchr(r, '/'); return b ? b + 1 : r; }

/* todos los modelos que hay, del más grande al más chico (los partidos cuentan una vez y solo si están todas las partes) */
typedef struct { char ruta[600]; long mb; } mod_t;
static mod_t M[40]; static int nm;
static int cmp_mod(const void *a, const void *b) { long x = ((const mod_t *)a)->mb, y = ((const mod_t *)b)->mb; return x < y ? 1 : x > y ? -1 : 0; }
#define BRAZOS "/run/octopus/brazos"
static int de_brazo(const char *r) { return !strncmp(r, BRAZOS "/", sizeof BRAZOS); }
static void listar_modelos(void) {
    static char br[12][200]; const char *e = getenv("OCTO_MODELOS"), *dirs[17] = {e && e[0] ? e : "/data/modelos", e && e[0] ? "/octopus/modelos" : "/mnt/medio/modelos", "/octopus/modelos", "/run/octopus/modelos"}; nm = 0;
    int nd = 4; DIR *b = opendir(BRAZOS); struct dirent *y;                     /* los pendrives del hub (octo_brazos.py), menos el que el dueño está por sacar */
    while (b && (y = readdir(b)) && nd < 16) { char no[200]; snprintf(no, sizeof no, BRAZOS "-no/%.60s", y->d_name); if (y->d_name[0] == '.' || !access(no, F_OK)) continue; snprintf(br[nd - 4], sizeof br[0], BRAZOS "/%.60s/OCTOPUS/cerebros", y->d_name); dirs[nd] = br[nd - 4]; nd++; }
    if (b) closedir(b);
    for (int d = 0; dirs[d]; d++) {
        DIR *dp = opendir(dirs[d]); struct dirent *x; if (!dp) continue;
        while ((x = readdir(dp)) && nm < 40) {
            if (!termina(x->d_name, ".gguf")) continue;
            char p[600]; snprintf(p, sizeof p, "%s/%s", dirs[d], x->d_name); struct stat st; if (stat(p, &st)) continue;
            long mb = (long)(st.st_size >> 20); const char *parte = strstr(x->d_name, "-of-");
            if (parte && parte - x->d_name >= 6) {
                int n = atoi(parte + 4), falta = 0; if (strncmp(parte - 5, "00001", 5) || n < 1 || n > 99) continue;
                for (int i = 2; i <= n; i++) { char q[620]; snprintf(q, sizeof q, "%s/%.*s%05d%s", dirs[d], (int)(parte - 5 - x->d_name), x->d_name, i, parte); if (stat(q, &st)) falta = 1; else mb += (long)(st.st_size >> 20); }
                if (falta) continue;
            }
            int rep = 0; for (int i = 0; i < nm; i++) rep |= !strcmp(nombre(M[i].ruta), x->d_name);
            if (!rep) { snprintf(M[nm].ruta, sizeof M[nm].ruta, "%s", p); M[nm++].mb = mb; }
        }
        closedir(dp);
    }
    qsort(M, (size_t)nm, sizeof M[0], cmp_mod);
}
/* lo medido en este equipo: "equipo<TAB>modelo<TAB>lee<TAB>escribe". En OCTODATA, así el próximo arranque ya sabe cuál anda bien acá */
static const char *datos(void) { return !access("/data/octopus", W_OK) ? "/data/octopus" : "/run/octopus"; }
static const char *equipo(void) { static char e[200]; if (!e[0]) snprintf(e, sizeof e, "%.90s %s MB", hwget("cpu"), hwget("ram_mb")); return e; }
static int medido(const char *mod, double *lee, double *esc) {
    char p[200], l[1000]; snprintf(p, sizeof p, "%s/cerebros-medidos.txt", datos()); FILE *f = fopen(p, "r"); int ok = 0;
    while (f && fgets(l, sizeof l, f)) { char *g, *q = strtok_r(l, "\t", &g), *m = strtok_r(NULL, "\t", &g), *a = strtok_r(NULL, "\t", &g), *b = strtok_r(NULL, "\t\n", &g); if (b && !strcmp(q, equipo()) && !strcmp(m, mod)) { *lee = atof(a); *esc = atof(b); ok = 1; } }
    if (f) fclose(f);
    return ok;
}
static void anotar(const char *mod, double lee, double esc) {
    char p[200], t[210], l[1000], c[400]; snprintf(p, sizeof p, "%s/cerebros-medidos.txt", datos()); snprintf(t, sizeof t, "%s.n", p); snprintf(c, sizeof c, "%s\t%s\t", equipo(), mod); FILE *f = fopen(p, "r"), *o = fopen(t, "w"); if (!o) { if (f) fclose(f); return; }
    int n = 0; while (f && n < 100 && fgets(l, sizeof l, f)) if (strncmp(l, c, strlen(c))) { fputs(l, o); n++; }
    if (f) fclose(f);
    fprintf(o, "%s%.1f\t%.1f\n", c, lee, esc); if (!fclose(o)) rename(t, p);
}
static int elegido(char *o, size_t n) { char p[200]; snprintf(p, sizeof p, "%s/cerebro-elegido.txt", datos()); FILE *f = fopen(p, "r"); o[0] = 0; if (f) { if (fgets(o, (int)n, f)) o[strcspn(o, "\r\n")] = 0; fclose(f); } return o[0] != 0; }
/* memoria de la placa NVIDIA que ve el motor (por NVK), en MB; 0 si no hay. Las de adentro del procesador no cuentan: comparten la RAM y en un Celeron son más lentas que él */
static int placa(char *disp, size_t n) {
    int nv = 0; DIR *d = opendir("/sys/bus/pci/devices"); struct dirent *e;
    while (d && (e = readdir(d))) { char p[300], v[16] = "", c[16] = ""; FILE *f; if (e->d_name[0] == '.') continue;
        snprintf(p, sizeof p, "/sys/bus/pci/devices/%s/vendor", e->d_name); if ((f = fopen(p, "r"))) { if (!fgets(v, sizeof v, f)) v[0] = 0; fclose(f); }
        snprintf(p, sizeof p, "/sys/bus/pci/devices/%s/class", e->d_name); if ((f = fopen(p, "r"))) { if (!fgets(c, sizeof c, f)) c[0] = 0; fclose(f); }
        if (!strncmp(v, "0x10de", 6) && !strncmp(c, "0x03", 4)) nv = 1; }
    if (d) closedir(d);
    if (!nv && !getenv("OCTO_PLACA_PRUEBA")) return 0;
    char cmd[300], l[400]; snprintf(cmd, sizeof cmd, "timeout 60 %s --list-devices 2>/dev/null", servidor()); FILE *f = popen(cmd, "r"); int mb = 0;
    while (f && fgets(l, sizeof l, f)) { char *q = l + strspn(l, " "), *dp = strchr(q, ':'), *u = NULL; if (strncmp(q, "Vulkan", 6) || !dp || !(strstr(dp, "NVIDIA") || strstr(dp, "NVK"))) continue;
        for (char *z = dp; (z = strstr(z, " (")); z += 2) { int v; if (sscanf(z, " (%d MiB", &v) == 1) { mb = v; u = z; } }
        if (u) { snprintf(disp, n, "%.*s", (int)(dp - q), q); break; } }
    if (f) pclose(f);
    return mb;
}
static void levantar_lo(void) {
    int s = socket(AF_INET, SOCK_DGRAM, 0); if (s < 0) return;
    struct ifreq r; memset(&r, 0, sizeof r); strcpy(r.ifr_name, "lo");
    if (!ioctl(s, SIOCGIFFLAGS, &r)) { r.ifr_flags |= IFF_UP | IFF_RUNNING; ioctl(s, SIOCSIFFLAGS, &r); }
    close(s);
}
static int salud(void) {
    int s = socket(AF_INET, SOCK_STREAM, 0); if (s < 0) return 0;
    struct timeval tv = {5, 0}; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    struct sockaddr_in a = {0}; a.sin_family = AF_INET; a.sin_port = htons(PUERTO); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int ok = 0;
    if (!connect(s, (struct sockaddr *)&a, sizeof a)) {
        const char *q = "GET /health HTTP/1.0\r\nHost: 127.0.0.1\r\n\r\n";
        char b[64] = ""; if (write(s, q, strlen(q)) > 0 && read(s, b, sizeof b - 1) > 0) ok = strstr(b, " 200") != NULL;
    }
    close(s); return ok;
}

/* calienta el cerebro con el menú de OCTOPUS (queda leído en memoria) y mide a qué velocidad lee y escribe de verdad: "MEDIDO lee escribe" */
static int calentar(void) {
    const char *b = getenv("OCTO_AGENT_BIN"); char cmd[300], l[300]; snprintf(cmd, sizeof cmd, "%s calentar 2>/dev/null", b && b[0] ? b : "/octopus/bin/octo-agent"); FILE *f = popen(cmd, "r"); int ok = 0;
    while (f && fgets(l, sizeof l, f)) if (sscanf(l, "MEDIDO %lf %lf", &v_lee, &v_escribe) == 2) ok = 1;
    if (f) pclose(f);
    return ok;
}
static pid_t hijo;
static void chau(int s) { (void)s; if (hijo > 0) kill(hijo, SIGKILL); _exit(0); }
/* espera a que cambie algo (modelo nuevo, otro elegido). Con proceso, también a que se cierre: devuelve 1 si cambió, 0 si se cayó */
#define TAREA "/run/octopus/ia-tarea"              /* octo-agent lo deja mientras escribe un programa: conviene el cerebro de programar. A los 10 minutos sin tocarlo, vuelve el de siempre */
static int en_tarea;
static int vigilar(pid_t p) { for (int st;;) { struct stat t; if (en_tarea && (stat(TAREA, &t) || time(NULL) - t.st_mtime > 600)) { unlink(TAREA); return 1; } if (!access(CAMBIAR, F_OK)) { unlink(CAMBIAR); return 1; } if (p > 0 && waitpid(p, &st, WNOHANG) == p) { hijo = 0; return 0; } sleep(2); } }
static void matar(void) { if (hijo > 0) { kill(hijo, SIGTERM); for (int i = 0; i < 50 && waitpid(hijo, NULL, WNOHANG) != hijo; i++) { if (i == 49) { kill(hijo, SIGKILL); waitpid(hijo, NULL, 0); } usleep(100000); } hijo = 0; } }

/* ¿hay otro más liviano que se pueda usar SOLO? El de programar no cuenta (solo va si el dueño lo elige): si contaba, una máquina lenta se quedaba sin ningún cerebro en la 0.25.4 */
static int hay_reemplazo(int i, const char *fallo) { for (int j = i + 1; j < nm; j++) if (strcmp(M[j].ruta, fallo) && !strstr(M[j].ruta, "coder-1.5b")) return 1; return 0; }

static int iniciar(void) {
    mkdir("/run/octopus", 0755); int tr = open("/run/octopus/ia-local.lock", O_RDWR | O_CREAT | O_CLOEXEC, 0600); if (tr >= 0 && flock(tr, LOCK_EX | LOCK_NB)) return 0;      /* ya hay uno */
    signal(SIGTERM, chau); signal(SIGINT, chau);
    const char *hf = getenv("OCTO_HW"); FILE *f = fopen(hf && hf[0] ? hf : "/run/octopus/hardware.txt", "r");
    while (f && nhw < 64 && fgets(hw[nhw], sizeof hw[0], f)) { hw[nhw][strcspn(hw[nhw], "\n")] = 0; nhw++; }
    if (f) fclose(f);
    long ram = atol(hwget("ram_mb"));
    if (strcmp(hwget("cpu_64bits"), "si") && strcmp(hwget("cpu_64bits"), "sí")) { estado("no_compatible", 1, "", 0, "procesador sin 64 bits: queda sin IA local"); return 0; }
    if (access(servidor(), X_OK)) { estado("sin_motor", 1, "", 0, "esta imagen no trae el motor de IA"); return 0; }
    levantar_lo(); int poca = ram < 6000; if (poca && !getenv("OCTO_LLAMA")) { sleep(12); for (int i = 0; i < 90 && access("/run/octopus/precargado", F_OK); i++) sleep(1); }       /* en máquinas chicas, primero que aparezca el escritorio y que OCTOPUS IA quede lista para abrir: leer 1 GB de cerebro a la vez trababa el disco */
    if (nice(15) < 0) {}                                                       /* la IA nunca le saca el procesador a lo que el dueño está usando */
    char disp[40] = "", fallo[600] = "", ps[8]; int caidas = 0; vram = placa(disp, sizeof disp); snprintf(ps, sizeof ps, "%d", PUERTO);
    for (;;) {
        listar_modelos(); char el[300]; int hay_el = elegido(el, sizeof el), k = -1; double a, b; v_lee = v_escribe = 0;
        long tope = ram * (poca ? 40 : 55) / 100, tope_v = vram > 2500 ? vram - 1300 : 0;      /* en la placa hay que dejar lugar para el contexto */
        en_tarea = 0; if (!hay_el && !access(TAREA, F_OK)) for (int i = 0; i < nm; i++) if (strstr(M[i].ruta, "coder-1.5b") && strcmp(M[i].ruta, fallo) && M[i].mb <= tope) { k = i; en_tarea = 1; break; }
        for (int i = 0; i < nm && !en_tarea; i++) {
            if (!strcmp(M[i].ruta, fallo)) continue;
            if (hay_el) { if (!strcmp(nombre(M[i].ruta), el)) { k = i; break; } continue; }
            if (M[i].mb > tope && M[i].mb > tope_v) continue;
            if (strstr(M[i].ruta, "coder-1.5b") && nm > 1) continue;                          /* el de programar chico conversa peor: solo si el dueño lo elige */
            int hay_menor = hay_reemplazo(i, fallo);
            if (hay_menor && medido(nombre(M[i].ruta), &a, &b) && b < LENTO) continue;         /* ya se midió acá: muy lento */
            k = i; break;
        }
        if (k < 0) {
            int elegido_mal = hay_el && nm; compacto = 0;
            if (elegido_mal) { char p[200]; snprintf(p, sizeof p, "%s/cerebro-elegido.txt", datos()); unlink(p); continue; }      /* el elegido no está o no anda: se vuelve a elegir solo */
            if (nm) estado("sin_modelo", 1, "", 0, fallo[0] ? "el modelo no se pudo cargar (¿archivo dañado o poca RAM?). Escribí: cerebros" : "el modelo que hay no entra en la RAM de esta máquina. Escribí: cerebros");
            else estado("sin_modelo", 1, "", 0, "todavía no hay un cerebro guardado. Con internet, escribí: bajar cerebro");
            vigilar(0); fallo[0] = 0; continue;
        }
        const char *ruta = M[k].ruta, *nom = nombre(ruta); long mb = M[k].mb; int nivel = mb >= 2000 ? 3 : 2, en_placa = tope_v && mb <= tope_v + 1500, listo = 0; char cache[220];
        snprintf(cache, sizeof cache, "%s/cerebro-cache/", datos()); mkdir(cache, 0700);
        for (int intento = en_placa ? 0 : 2; intento < 3 && !listo; intento++) {             /* 0 = todo en la placa, 1 = la mitad, 2 = solo procesador */
            snprintf(modo, sizeof modo, "%s", intento == 0 ? "placa NVIDIA" : intento == 1 ? "placa NVIDIA y procesador" : "procesador"); compacto = nivel == 2;
            estado("cargando", nivel, nom, mb, "leyendo el modelo (la primera vez puede tardar unos minutos)");
            hijo = fork();
            if (hijo == 0) {
                int nul = open("/dev/null", O_RDWR), reg = open("/run/octopus/ia-motor.log", O_WRONLY | O_CREAT | O_TRUNC, 0600); dup2(nul, 0); dup2(reg >= 0 ? reg : nul, 1); dup2(reg >= 0 ? reg : nul, 2);
                signal(SIGTERM, SIG_DFL); signal(SIGINT, SIG_DFL);
                char *v[40]; int n = 0; const char *A[] = {"llama-server", "-m", ruta, "--host", "127.0.0.1", "--port", ps, "-np", "1", "--no-webui", "--slot-save-path", cache, "--reasoning-budget", "0", "--chat-template-kwargs", "{\"enable_thinking\":false}",
                    "-c", nivel == 2 ? "4096" : ram < 12000 && !en_placa ? "8192" : "12288", "-fit", "off", NULL};
                for (int i = 0; A[i]; i++) v[n++] = (char *)A[i];
                if (intento == 2) { v[n++] = "-dev"; v[n++] = "none"; v[n++] = "-ngl"; v[n++] = "0"; if (nivel == 3) { v[n++] = "-ctk"; v[n++] = "q8_0"; v[n++] = "-ctv"; v[n++] = "q8_0"; } }
                if (de_brazo(ruta)) { v[n++] = "--load-mode"; v[n++] = "none"; }                                    /* entero en memoria: si sacan el pendrive, la IA sigue */
                if (intento != 2) { v[n++] = "-dev"; v[n++] = disp; v[n++] = "-ngl"; v[n++] = intento ? "16" : "99"; }
                v[n] = NULL; execv(servidor(), v); _exit(127);
            }
            if (hijo < 0) { hijo = 0; sleep(5); continue; }
            for (int i = 0, st; i < 900; i++) {                                              /* hasta 15 minutos de carga */
                if (waitpid(hijo, &st, WNOHANG) == hijo) { hijo = 0; break; }
                if (salud()) { listo = 1; break; }
                sleep(1);
            }
            if (!listo) matar();
        }
        if (!listo) { snprintf(fallo, sizeof fallo, "%s", ruta); continue; }
        estado("preparando", nivel, nom, mb, "ya cargó: está leyendo el menú de OCTOPUS y midiendo la velocidad");
        if (en_tarea) compacto = 1;
        int ok = en_tarea ? 0 : calentar();                                                /* para una tarea no hace falta leer el menú */
        if (ok) {
            if (v_lee < .1 && (!medido(nom, &a, &b) || (v_lee = a) < .1)) v_lee = v_escribe * 2;
            anotar(nom, v_lee, v_escribe); compacto = nivel == 2 || v_lee < 40;               /* con menos de 40 por segundo, leer las instrucciones completas lleva minutos: va el menú corto */
            int menor = hay_reemplazo(k, fallo);
            if (v_escribe < LENTO && menor && !hay_el) { matar(); continue; }                 /* el próximo giro ya lo saltea */
        }
        estado("lista", nivel, nom, mb, en_tarea ? "cerebro para programar, mientras dura la tarea" : nivel == 3 ? compacto ? "cerebro mediano en un procesador lento: usa el menú corto" : "planifica, comprueba y programa" : "cerebro chico: entiende y hace pedidos; no escribe programas");
        if (vigilar(hijo)) { matar(); caidas = 0; fallo[0] = 0; continue; }
        estado("caida", nivel, nom, mb, "el motor se cerró; lo vuelvo a levantar"); if (++caidas >= 3) { snprintf(fallo, sizeof fallo, "%s", ruta); caidas = 0; }
        sleep(2);
    }
}

int main(int argc, char **argv) {
    if (argc > 1 && !strcmp(argv[1], "iniciar")) return iniciar();
    FILE *f = fopen(ESTADO, "r"); char l[700];
    if (!f) { printf("estado=apagada\n"); return 1; }
    while (fgets(l, sizeof l, f)) fputs(l, stdout);
    fclose(f); return 0;
}
