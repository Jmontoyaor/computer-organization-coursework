/* =============================================================================
 *  hmac_sha256.h - HMAC-SHA256 (RFC 2104) y el campo HMAC8 del contrato
 * -----------------------------------------------------------------------------
 *  HMAC8 = los 4 primeros bytes del HMAC-SHA256 escritos como 8 caracteres hex
 *  en MINUSCULA (asi lo escriben el nodo y el gateway). Es la firma de la trama
 *  y del ACK.
 * ============================================================================= */
#ifndef HMAC_SHA256_H
#define HMAC_SHA256_H

#include <stddef.h>
#include <stdint.h>

#include "sha256.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HMAC8_LARGO 8 /* caracteres hex del campo HMAC8 (sin el '\0') */

/* HMAC-SHA256(llave, mensaje). Una llave de mas de 64 bytes se reemplaza por su
 * SHA-256, como manda el RFC 2104. */
void hmac_sha256(const void *llave, size_t largo_llave,
                 const void *mensaje, size_t largo_mensaje,
                 uint8_t mac[SHA256_RESUMEN]);

/* HMAC8 de 'texto' -> hex[0..7] en minuscula y hex[8] = '\0'. */
void hmac8_hex(const void *llave, size_t largo_llave,
               const void *texto, size_t largo_texto,
               char hex[HMAC8_LARGO + 1]);

#ifdef __cplusplus
}
#endif

#endif /* HMAC_SHA256_H */
