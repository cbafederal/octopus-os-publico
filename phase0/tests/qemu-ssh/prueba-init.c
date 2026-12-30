/* prueba-init de la puerta SSH: /init de PRUEBA para QEMU (no va en la ISO). Se agrega encima del initrd real:
 * levanta la red con octo-net (DHCP de QEMU), la puerta MCP y el SSH con los binarios reales de la imagen,
 * carga la llave de prueba con "octo-ssh llave" y queda atendiendo: contesta NO a todo pedido de permiso
 * (como un dueño que niega) y copia a la consola serie los pedidos y el registro. La PC le habla por el puerto reenviado.
 * Autor: Nicolás Bergese. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/wait.h>

static char *ENV[] = {"PATH=/octopus/bin", "HOME=/", NULL};
static int correr(char *const argv[], int esperar) {
    pid_t p = fork();
    if (p == 0) { execve(argv[0], argv, ENV); _exit(127); }
    if (!esperar) return 0;
    int st = 0; waitpid(p, &st, 0);
    return WIFEXITED(st) ? WEXITSTATUS(st) : 128;
}

int main(void) {
    mkdir("/proc", 0755); mkdir("/sys", 0755); mkdir("/dev", 0755); mkdir("/run", 0755); mkdir("/tmp", 01777);
    mount("proc", "/proc", "proc", MS_NOSUID | MS_NODEV | MS_NOEXEC, 0);
    mount("sysfs", "/sys", "sysfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, 0);
    mount("devtmpfs", "/dev", "devtmpfs", MS_NOSUID, "mode=0755");
    mount("tmpfs", "/run", "tmpfs", MS_NOSUID | MS_NODEV, "mode=0755,size=16m");
    mount("tmpfs", "/tmp", "tmpfs", MS_NOSUID | MS_NODEV, "mode=1777,size=32m");
    mkdir("/run/octopus", 0755);
    setvbuf(stdout, NULL, _IONBF, 0);
    printf("\nPRUEBA_INICIO\n");
    char *net[] = {"/octopus/bin/octo-net", "daemon", NULL}; correr(net, 0);
    char *mcp[] = {"/octopus/bin/octo-mcp", "servir", NULL}; correr(mcp, 0);
    char *est[] = {"/octopus/bin/octo-ssh", "estado", NULL};
    char *pre[] = {"/octopus/bin/octo-ssh", "prender", NULL};
    char llave[2300] = ""; FILE *f = fopen("/prueba/llave.pub", "r"); if (f) { if (!fgets(llave, sizeof llave, f)) llave[0] = 0; fclose(f); }
    llave[strcspn(llave, "\n")] = 0;
    char *lla[] = {"/octopus/bin/octo-ssh", "llave", llave, NULL};
    for (int i = 0; i < 60; i++) {                 /* esperar la IP por DHCP */
        int pf[2]; if (pipe(pf)) break;
        pid_t p = fork();
        if (p == 0) { dup2(pf[1], 1); close(pf[0]); execve(est[0], est, ENV); _exit(127); }
        close(pf[1]); char b[1024]; ssize_t n = read(pf[0], b, sizeof b - 1); close(pf[0]); waitpid(p, NULL, 0);
        if (n > 0) { b[n] = 0; if (strstr(b, "ip=10.")) { printf("%s", b); break; } }
        sleep(1);
    }
    printf("PRUEBA_LLAVE rc=%d\n", correr(lla, 1));
    printf("PRUEBA_PRENDER rc=%d\n", correr(pre, 1));
    printf("PRUEBA_SSH_LISTO\n");
    long visto = 0;
    for (;;) {                                     /* el "dueño": dice que no a todo y muestra lo que pasa */
        DIR *d = opendir("/run/octopus/mcp/pendientes"); struct dirent *e;
        while (d && (e = readdir(d))) {
            size_t n = strlen(e->d_name);
            if (n < 8 || strcmp(e->d_name + n - 7, ".pedido")) continue;
            char p[300], t[1200] = ""; snprintf(p, sizeof p, "/run/octopus/mcp/pendientes/%s", e->d_name);
            FILE *g = fopen(p, "r"); if (g) { size_t k = fread(t, 1, sizeof t - 1, g); t[k] = 0; fclose(g); }
            for (char *c = t; *c; c++) if (*c == '\n') *c = '|';
            printf("PEDIDO %s\n", t);
            p[strlen(p) - 7] = 0; strcat(p, ".no"); g = fopen(p, "w"); if (g) fclose(g);
        }
        if (d) closedir(d);
        FILE *r = fopen("/run/octopus/registro.log", "r");
        if (r) { fseek(r, visto, SEEK_SET); char l[600]; while (fgets(l, sizeof l, r)) printf("REG %s", l); visto = ftell(r); fclose(r); }
        usleep(200000);
    }
}
