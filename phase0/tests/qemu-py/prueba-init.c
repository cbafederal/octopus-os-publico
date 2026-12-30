/* prueba-init: /init de PRUEBA para QEMU (no va en la ISO). Se agrega como segundo initrd encima del real:
 * monta lo mismo que octo-init y corre, con el Python de la imagen, las pruebas de la jaula y de la puerta MCP
 * contra los binarios reales de /octopus/bin y el kernel real. Imprime PRUEBA_FIN y apaga.
 * Autor: Nicolás Bergese. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <sys/wait.h>

static int correr(char *const argv[]) {
    pid_t p = fork();
    if (p == 0) {
        char *env[] = {"PYTHONHOME=/octopus/python/usr", "PATH=/octopus/bin", "PRUEBA_FACTOR=6", "PRUEBA_CGROUP=1", "OCTO_MCP_ESPERA=8", "HOME=/tmp", NULL};
        execve(argv[0], argv, env); _exit(127);
    }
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
    mkdir("/sys/fs/cgroup", 0755);                 /* cgroup v2: límites de RAM y procesos de la jaula de octo-py */
    mount("cgroup2", "/sys/fs/cgroup", "cgroup2", MS_NOSUID | MS_NODEV | MS_NOEXEC, 0);
    setvbuf(stdout, NULL, _IONBF, 0);
    printf("\nPRUEBA_INICIO\n");
    char *py[] = {"/octopus/python/lib64/ld-linux-x86-64.so.2", "--library-path", "/octopus/python/lib/x86_64-linux-gnu",
                  "/octopus/python/usr/bin/python3", "-B", NULL, NULL, NULL};
    char *estado[] = {"/octopus/bin/octo-py", "estado", NULL};
    int r0 = correr(estado);
    py[5] = "/prueba/prueba_py.py"; py[6] = "/octopus/bin/octo-py"; int r1 = correr(py);
    py[5] = "/prueba/prueba_mcp.py"; py[6] = "/octopus/bin/octo-mcp"; int r2 = correr(py);
    printf("PRUEBA_FIN estado=%d jaula=%d mcp=%d\n", r0, r1, r2);
    sync();
    reboot(RB_POWER_OFF);
    return 0;
}
