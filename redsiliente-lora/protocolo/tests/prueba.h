/* =============================================================================
 *  prueba.h - Aserciones minimas para las pruebas en el PC
 * -----------------------------------------------------------------------------
 *  Cada VERIFICAR* cuenta un caso. Un fallo se informa con archivo:linea y la
 *  prueba sigue (para ver todos los fallos de una vez). PRUEBA_FIN imprime
 *  "RESUMEN <nombre> <pasaron> <fallaron>", que el Makefile suma, y devuelve
 *  el codigo de salida (0 = todo bien).
 * ============================================================================= */
#ifndef PRUEBA_H
#define PRUEBA_H

#include <stdio.h>
#include <string.h>

static int prueba_pasaron = 0;
static int prueba_fallaron = 0;

#define VERIFICAR(cond)                                                         \
    do {                                                                        \
        if (cond) {                                                             \
            prueba_pasaron++;                                                   \
        } else {                                                                \
            prueba_fallaron++;                                                  \
            fprintf(stderr, "%s:%d: FALLO: %s\n", __FILE__, __LINE__, #cond);   \
        }                                                                       \
    } while (0)

#define VERIFICAR_TEXTO(obtenido, esperado)                                     \
    do {                                                                        \
        const char *o_ = (obtenido);                                            \
        const char *e_ = (esperado);                                            \
        if (o_ != NULL && e_ != NULL && strcmp(o_, e_) == 0) {                  \
            prueba_pasaron++;                                                   \
        } else {                                                                \
            prueba_fallaron++;                                                  \
            fprintf(stderr, "%s:%d: FALLO: %s\n    esperado: \"%s\"\n    obtenido: \"%s\"\n", \
                    __FILE__, __LINE__, #obtenido, e_ ? e_ : "(nulo)",          \
                    o_ ? o_ : "(nulo)");                                        \
        }                                                                       \
    } while (0)

#define VERIFICAR_ENTERO(obtenido, esperado)                                    \
    do {                                                                        \
        long long o_ = (long long)(obtenido);                                   \
        long long e_ = (long long)(esperado);                                   \
        if (o_ == e_) {                                                         \
            prueba_pasaron++;                                                   \
        } else {                                                                \
            prueba_fallaron++;                                                  \
            fprintf(stderr, "%s:%d: FALLO: %s = %lld, se esperaba %lld\n",      \
                    __FILE__, __LINE__, #obtenido, o_, e_);                     \
        }                                                                       \
    } while (0)

#define PRUEBA_FIN(nombre)                                                      \
    (printf("%-14s %4d pasaron, %d fallaron\n", (nombre), prueba_pasaron,      \
            prueba_fallaron),                                                   \
     printf("RESUMEN %s %d %d\n", (nombre), prueba_pasaron, prueba_fallaron),   \
     prueba_fallaron == 0 ? 0 : 1)

/* Convierte un resumen binario a hex minuscula (salida de 2*n + 1 bytes). */
static inline void prueba_a_hex(const unsigned char *datos, size_t n, char *salida)
{
    static const char digitos[] = "0123456789abcdef";
    for (size_t i = 0; i < n; ++i) {
        salida[2 * i] = digitos[datos[i] >> 4];
        salida[2 * i + 1] = digitos[datos[i] & 0x0F];
    }
    salida[2 * n] = '\0';
}

#endif /* PRUEBA_H */
