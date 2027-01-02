/* octo-init: PID 1 de OCTOPUS OS Fase 0.
 * Monta los sistemas de archivos virtuales, ejecuta octo-hal y supervisa octo-shell.
 * Nunca monta los discos de la computadora anfitriona. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define SHELL "/octopus/bin/octo-shell"
#define ESCRITORIO "/octopus/bin/octo-escritorio"
#define HAL "/octopus/bin/octo-hal"
#define DRV "/octopus/bin/octo-drv"
#define NET "/octopus/bin/octo-net"

static void spawn(const char *path, const char *arg) {
    if (fork() == 0) { setsid(); execl(path, path, arg, (char *)0); _exit(127); }
}

static void say(const char *m) {
    int fd = open("/dev/console", O_WRONLY | O_NOCTTY);
    if (fd >= 0) { (void)!write(fd, m, strlen(m)); close(fd); }
}

static int run_wait(const char *path) {
    pid_t p = fork();
    if (p == 0) {
        if (!strcmp(path, "/octopus/bin/octo-persist-montar")) execl("/octopus/bin/octo-persist", "octo-persist", "montar", (char *)0);
        execl(path, path, (char *)0); _exit(127);
    }
    int st = 0;
    while (waitpid(p, &st, 0) < 0 && errno == EINTR) {}
    return st;
}

#define BASE "/etc/octopus/arranque.sh"
static int run_arg(const char *path, const char *arg) {
    pid_t p = fork();
    if (p == 0) {
        char *env[] = {"PATH=/octopus/bin:/usr/sbin:/usr/bin:/sbin:/bin", "HOME=/root", NULL};
        execle(path, path, arg, (char *)0, env); _exit(127);
    }
    int st = 0;
    while (waitpid(p, &st, 0) < 0 && errno == EINTR) {}
    return st;
}

static void halt_system(int how) {
    /* cerrar todo y desmontar OCTODATA: si no, el pendrive queda marcado como "no desmontado" y puede perder datos */
    sync(); kill(-1, SIGTERM);
    for (int i = 0; i < 20; i++) { while (waitpid(-1, NULL, WNOHANG) > 0) {} usleep(100000); }
    kill(-1, SIGKILL); usleep(300000); while (waitpid(-1, NULL, WNOHANG) > 0) {}
    { char l[1024], d[256]; for (int v = 0; v < 6; v++) { int q = 0; FILE *f = fopen("/proc/mounts", "r"); while (f && fgets(l, sizeof l, f)) if (sscanf(l, "%*s %255s", d) == 1 && (!strncmp(d, "/run/octopus/brazos", 19) || !strncmp(d, "/run/octopus/archivos/discos/", 29))) q += !umount(d); if (f) fclose(f); if (!q) break; } }      /* los brazos: pendrives y la carpeta OCTOPUS del disco con Windows */
    umount("/var/lib/iwd");
    mount("none", "/data", NULL, MS_REMOUNT | MS_RDONLY, NULL);     /* si OCTOPUS corre desde OCTODATA no se puede desmontar: así queda cerrada igual */
    if (umount("/data")) { sync(); umount2("/data", MNT_DETACH); }
    sync();
    reboot(how);
    for (;;) pause();
}

/* el que controla y repara: corre desde la copia sana. Si lo matan, vuelve */
static pid_t cuida(int espera) {
    pid_t p = fork(); if (p) return p;
    setsid(); sleep((unsigned)espera);
    execl("/mnt/base/octopus/bin/octo-cuida", "octo-cuida", "servicio", (char *)0); execl("/octopus/bin/octo-cuida", "octo-cuida", "servicio", (char *)0); pause(); _exit(127);
}
int main(void) {
    setenv("PATH", "/octopus/bin:/usr/sbin:/usr/bin:/sbin:/bin", 1);
    mkdir("/proc", 0755); mkdir("/sys", 0755); mkdir("/dev", 0755);
    mkdir("/run", 0755); mkdir("/tmp", 01777);
    mount("proc", "/proc", "proc", MS_NOSUID | MS_NODEV | MS_NOEXEC, 0);
    mount("sysfs", "/sys", "sysfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, 0);
    mount("devtmpfs", "/dev", "devtmpfs", MS_NOSUID, "mode=0755");
    mount("tmpfs", "/run", "tmpfs", MS_NOSUID | MS_NODEV, "mode=0755,size=64m");
    mount("tmpfs", "/tmp", "tmpfs", MS_NOSUID | MS_NODEV, "mode=1777,size=32m");
    mkdir("/sys/fs/cgroup", 0755);                 /* cgroup v2: límites de RAM y procesos de la jaula de octo-py */
    mount("cgroup2", "/sys/fs/cgroup", "cgroup2", MS_NOSUID | MS_NODEV | MS_NOEXEC, 0);
    if (sethostname("octopus", 7)) {}
    setsid();
    { char c[1024] = ""; int f = open("/proc/cmdline", O_RDONLY); if (f >= 0) { ssize_t n = read(f, c, sizeof c - 1); c[n > 0 ? n : 0] = 0; close(f); }
      if (!strstr(c, "octopus.diag") && !strstr(c, "octopus.instalar=")) spawn("/octopus/bin/octo-logo", "mostrar"); }      /* el pulpo de la carga, hasta que aparece el escritorio */

    /* base Alpine: udev, dbus y seatd (los drivers los carga udev; no hay octo-drv) */
    if (!access(BASE, X_OK)) run_arg(BASE, "antes");
    else { if (fork() == 0) { execl(DRV, DRV, "scan", (char *)0); _exit(127); } while (wait(0) > 0) {} }
    run_wait(HAL);
    spawn(NET, "daemon");
    run_wait("/octopus/bin/octo-persist-montar");
    if (!access(BASE, X_OK)) run_arg(BASE, "despues");   /* Wi-Fi (iwd), con las redes guardadas en OCTODATA */
    else spawn(DRV, "daemon");
    spawn("/octopus/bin/octo-mcp", "servir");   /* puerta MCP para las IA (solo local) */

    pid_t cu = cuida(1);
    time_t window = time(0);
    int crashes = 0;
    for (;;) {
        pid_t p = fork();
        if (p == 0) {
            setsid();
            /* base Alpine: escritorio gráfico (labwc + barra + asistente); si no puede, octo-escritorio cae a octo-shell */
            if (!access(ESCRITORIO, X_OK)) execl(ESCRITORIO, ESCRITORIO, (char *)0);
            execl(SHELL, SHELL, (char *)0);
            _exit(127);
        }
        int st = 0;
        pid_t r;
        while ((r = wait(&st)) != p) {
            if (r < 0 && errno != EINTR) break;
            if (r > 0 && r == cu) cu = cuida(3);
        }
        if (WIFEXITED(st) && WEXITSTATUS(st) == 10) { say("OCTOPUS: apagando\n"); halt_system(RB_POWER_OFF); }
        if (WIFEXITED(st) && WEXITSTATUS(st) == 11) { say("OCTOPUS: reiniciando\n"); halt_system(RB_AUTOBOOT); }
        if (time(0) - window > 60) { window = time(0); crashes = 0; }
        if (++crashes >= 5) {
            say("\nOCTOPUS: la interfaz fallo 5 veces seguidas. Revise /run/octopus/shell.log.\n"
                "Se reiniciara en 60 segundos.\n");
            sleep(60);
            halt_system(RB_AUTOBOOT);
        }
        sleep(1);
    }
}
