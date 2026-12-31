/* acciones: catálogo único de acciones de OCTOPUS, compartido por octo-agent y octo-mcp.
 * Cada acción tiene un nivel de riesgo que aplica el broker: LIBRE se ejecuta,
 * CONFIRMAR pide permiso al dueño, PROHIBIDO ninguna IA lo puede pedir.
 * Autor: Nicolás Bergese. */
#ifndef OCTO_ACCIONES_H
#define OCTO_ACCIONES_H
#include <stddef.h>

enum { LIBRE, CONFIRMAR, PROHIBIDO };
typedef struct {
    const char *nombre;
    int riesgo;
    int usa_dato;       /* 1 si necesita el texto 'dato', 2 si es opcional */
    int solo_lectura;   /* 1 si no cambia nada */
    int sale_afuera;    /* 1 si usa internet o la red */
    const char *titulo;
    const char *desc;
    int usa_codigo;     /* 1 si necesita un programa en 'codigo' (Python, corre en la jaula de octo-py) */
} accion_t;

extern const accion_t CATALOGO[];
extern const int NCAT;

const accion_t *buscar_accion(const char *nombre);
int ejecutar(const char *accion, const char *dato, char *out, size_t n);
int ejecutar_con(const char *accion, const char *dato, const char *codigo, char *out, size_t n);
/* chequeos que se hacen ANTES de pedirle permiso al dueño (no molestarlo con algo que igual va a fallar).
 * 0 = se puede pedir; -1 = no, con el motivo en out */
int chequeo_previo(const char *accion, const char *dato, const char *codigo, char *out, size_t n);
int capturar(char *const argv[], char *out, size_t n);   /* corre sin shell y junta lo que dice */

/* biblioteca de tentáculos Python creados por las IA (en el pendrive, o en RAM si no hay) */
typedef void (*biblio_cb)(const char *nombre, const char *desc, int version, void *u);
int biblioteca_listar(biblio_cb cb, void *u);
int biblioteca_existe(const char *nombre);

/* programas en partes: programa.py (el que corre) + los archivos de partes/ que importa. Mismo formato que el banco. */
typedef struct { char nombre[40]; char *codigo; } parte_t;
int parte_valida(const char *nombre);                       /* "calculos.py": simple, sin tapar módulos de Python */
void usar_partes(const parte_t *p, int n);                  /* las próximas probar_python / guardar_tentaculo llevan estas partes */
int partes_guardadas(const char *programa, const char *carpeta, parte_t **out);   /* carpeta "partes" o "partes.anterior" */
void partes_liberar(parte_t *p, int n);
char *programa_armado(const char *codigo, const parte_t *p, int n);   /* un solo archivo para la jaula (las partes van adentro) */
void huella_programa(const char *codigo, const parte_t *p, int n, char out[65]);   /* sha256 de todo, como sha256_todo= */

/* registro: "fecha \t origen.evento \t detalle" en RAM y, si hay, en el pendrive */
void registrar(const char *origen, const char *evento, const char *detalle);

/* common/octo_saber.py: biblioteca sin internet y lo aprendido. Los argumentos terminan en NULL; devuelve su código de salida */
extern int saber_frenable;      /* octo-agent lo prende: el dueño puede cortar un pedido largo con «frenar» */
int saber(char *out, size_t n, const char *const a[]);
void exec_saber(const char *const a[]);

#define PRIVADO "/run/octopus/privado"
int en_privado(void);
int persistente(void);
void ruta_datos(char *p, size_t n, const char *archivo);
void ahora(char *b, size_t n, const char *fmt);
char *leer_archivo(const char *p, size_t max);
int escribir_archivo(const char *p, const char *s);     /* 0 solo si escribió, vació y cerró bien */
void sha256_hex(const char *s, size_t n, char out[65]);
void hmac_sha256_hex(const unsigned char k[32], const char *s, char out[65]);
void pbkdf2_sha256(const char *clave, const char *sal, unsigned vueltas, unsigned char out[32]);
int ultimas_lineas(const char *p, int nl, char *out, size_t n);
/* capacidades de un programa (salen de su código) y las que el dueño aprobó al guardarlo (manifiesto: capacidades=) */
enum { CAP_RED = 1, CAP_ARCHIVO = 2, CAP_SISTEMA = 4 };
int capacidades_de(const char *codigo, const parte_t *p, int n);
void capacidades_nombres(int c, char *o, size_t n);     /* "red_local,archivo" */
void capacidades_texto(int c, char *o, size_t n);       /* en criollo, para el pedido de permiso */
int capacidades_aprobadas(const char *nombre);
void elegir_archivo(const char *ruta);                  /* el archivo que eligió el dueño para la próxima corrida ("" = ninguno) */
int leer_documento(const char *ruta, const char *pregunta, int letras, char *out, size_t n);      /* common/octo_documento.py en la jaula: 0 = el texto (primer renglón: qué es) */
void respuestas_sistema(const char *json, int prueba);   /* octo_sistema: lo ya contestado a la herramienta en la próxima corrida (NULL = no puede pedir nada) */
void permitir_en_prueba(int c);                         /* al probar un programa que pidió el dueño: red propia sin DNS (nunca por MCP) */
#endif
