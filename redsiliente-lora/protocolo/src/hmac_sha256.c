/* =============================================================================
 *  hmac_sha256.c - HMAC (RFC 2104) sobre SHA-256, y el campo HMAC8
 * -----------------------------------------------------------------------------
 *  HMAC(K, m) = H((K0 ^ opad) || H((K0 ^ ipad) || m))
 *  K0 = K rellenada con ceros hasta 64 bytes, o H(K) si K mide mas de 64.
 * ============================================================================= */
#include "hmac_sha256.h"

#include <string.h>

#define IPAD 0x36u
#define OPAD 0x5cu

void hmac_sha256(const void *llave, size_t largo_llave,
                 const void *mensaje, size_t largo_mensaje,
                 uint8_t mac[SHA256_RESUMEN])
{
    uint8_t k0[SHA256_BLOQUE] = {0};
    uint8_t relleno[SHA256_BLOQUE];
    uint8_t interno[SHA256_RESUMEN];
    sha256_ctx ctx;

    if (largo_llave > SHA256_BLOQUE) {
        sha256(llave, largo_llave, k0); /* los 32 bytes restantes quedan en cero */
    } else if (largo_llave > 0) {
        memcpy(k0, llave, largo_llave);
    }

    /* hash interno: H((K0 ^ ipad) || mensaje) */
    for (size_t i = 0; i < SHA256_BLOQUE; ++i) relleno[i] = (uint8_t)(k0[i] ^ IPAD);
    sha256_iniciar(&ctx);
    sha256_actualizar(&ctx, relleno, sizeof relleno);
    if (largo_mensaje > 0) sha256_actualizar(&ctx, mensaje, largo_mensaje);
    sha256_finalizar(&ctx, interno);

    /* hash externo: H((K0 ^ opad) || interno) */
    for (size_t i = 0; i < SHA256_BLOQUE; ++i) relleno[i] = (uint8_t)(k0[i] ^ OPAD);
    sha256_iniciar(&ctx);
    sha256_actualizar(&ctx, relleno, sizeof relleno);
    sha256_actualizar(&ctx, interno, sizeof interno);
    sha256_finalizar(&ctx, mac);
}

void hmac8_hex(const void *llave, size_t largo_llave,
               const void *texto, size_t largo_texto,
               char hex[HMAC8_LARGO + 1])
{
    static const char digitos[] = "0123456789abcdef"; /* minuscula, como el firmware */
    uint8_t mac[SHA256_RESUMEN];
    hmac_sha256(llave, largo_llave, texto, largo_texto, mac);
    for (int i = 0; i < HMAC8_LARGO / 2; ++i) {
        hex[2 * i] = digitos[mac[i] >> 4];
        hex[2 * i + 1] = digitos[mac[i] & 0x0Fu];
    }
    hex[HMAC8_LARGO] = '\0';
}
