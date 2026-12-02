/* tabla_simbolos.h - Tipos y funciones de la tabla de símbolos (pila de ámbitos) de SlimC. */
#ifndef TABLA_SIMBOLOS_H
#define TABLA_SIMBOLOS_H

#ifdef __cplusplus
extern "C" {
#endif

#define MAX_PARAMS 16        /* máximo de parámetros / argumentos verificados por función */

/* Tipos de datos */
enum { TIPO_INT = 0, TIPO_DOUBLE = 1, TIPO_STRING = 2, TIPO_ERROR = 3 };

/* Aridad especial */
#define ARIDAD_NA  (-1)      /* no aplica (no es función) */
#define ARIDAD_VAR (-2)      /* número variable de argumentos (printf, scanf) */

/* Clase de símbolo */
typedef enum { CLS_VARIABLE, CLS_CONSTANTE, CLS_MACRO, CLS_FUNCION, CLS_PARAMETRO } Clase;

typedef struct Simbolo {
    char   nombre[64];
    Clase  clase;
    int    tipo;                      /* TIPO_*; en funciones, el tipo de retorno */
    int    aridad;                    /* número de parámetros, o ARIDAD_NA / ARIDAD_VAR */
    int    tipos_param[MAX_PARAMS];   /* tipos de los parámetros (solo funciones) */
    int    linea;                     /* línea de declaración */
    int    es_const;                  /* 1 si es constante o macro */
    int    predefinido;               /* 1 si viene de la librería estándar (no se imprime) */
    int    ambito;                    /* id del ámbito donde se declaró */
    char   ambito_nombre[64];
    struct Simbolo *sig;
} Simbolo;

void        ts_iniciar(void);
void        ts_liberar(void);
int         ts_entrar_ambito(const char *nombre);
void        ts_salir_ambito(void);
void        ts_volver_a_global(void);
int         ts_ambito_actual(void);
Simbolo    *ts_buscar(const char *nombre);          /* en los ámbitos visibles */
Simbolo    *ts_buscar_actual(const char *nombre);   /* solo en el ámbito actual */
Simbolo    *ts_insertar(const char *nombre, Clase clase, int tipo, int linea);
const char *ts_nombre_tipo(int tipo);
const char *ts_nombre_clase(Clase c);
void        ts_imprimir(void);

#ifdef __cplusplus
}
#endif

#endif
