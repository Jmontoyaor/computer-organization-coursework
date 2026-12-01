/* =============================================================================
 *  sha256.h - SHA-256 segun FIPS 180-4 (implementacion propia, sin dependencias)
 * -----------------------------------------------------------------------------
 *  Interfaz incremental (iniciar / actualizar / finalizar) y funcion de un paso.
 *  C11 puro, sin memoria dinamica: compila igual en el PC (pruebas) y en el
 *  microcontrolador. Enlace C, para poder usarla desde el firmware Arduino (C++).
 * ============================================================================= */
#ifndef SHA256_H
#define SHA256_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SHA256_BLOQUE  64 /* bytes por bloque de compresion */
#define SHA256_RESUMEN 32 /* bytes del resumen (256 bits) */

typedef struct {
    uint32_t h[8];                 /* estado intermedio H0..H7 */
    uint8_t  bloque[SHA256_BLOQUE]; /* bytes pendientes de un bloque incompleto */
    size_t   usados;               /* cuantos bytes de 'bloque' estan ocupados */
    uint64_t total;                /* bytes procesados en total (para el relleno) */
} sha256_ctx;

void sha256_iniciar(sha256_ctx *ctx);
void sha256_actualizar(sha256_ctx *ctx, const void *datos, size_t largo);
/* Agrega el relleno, escribe el resumen y deja el contexto listo para reiniciar. */
void sha256_finalizar(sha256_ctx *ctx, uint8_t resumen[SHA256_RESUMEN]);

/* Resumen de un mensaje completo en una sola llamada. */
void sha256(const void *datos, size_t largo, uint8_t resumen[SHA256_RESUMEN]);

#ifdef __cplusplus
}
#endif

#endif /* SHA256_H */
