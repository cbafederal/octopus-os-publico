/* para máquinas de prueba sin IPv6: ippeveprinter se corta si no puede escuchar por IPv6; acá recibe un socket que nunca usa nadie */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <sys/socket.h>
int httpAddrListen(void *a, int p) {
    static int (*f)(void *, int); if (!f) f = (int (*)(void *, int))dlsym(RTLD_NEXT, "httpAddrListen");
    if (((struct sockaddr *)a)->sa_family != AF_INET6) return f(a, p);
    int s = socket(AF_UNIX, SOCK_STREAM, 0); struct sockaddr v = {AF_UNIX, ""}; bind(s, &v, sizeof(sa_family_t)); listen(s, 1); return s;
}
