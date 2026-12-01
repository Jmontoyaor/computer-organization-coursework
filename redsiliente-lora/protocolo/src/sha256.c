/* =============================================================================
 *  sha256.c - SHA-256 segun FIPS 180-4, sec. 4.1.2, 4.2.2, 5.1.1 y 6.2
 * ============================================================================= */
#include "sha256.h"

#include <string.h>

/* Constantes K0..K63: primeros 32 bits de la parte fraccionaria de la raiz
 * cubica de los 64 primeros primos (FIPS 180-4, sec. 4.2.2). */
static const uint32_t K[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
};

/* Valor inicial H(0) (sec. 5.3.3): raices cuadradas de los 8 primeros primos. */
static const uint32_t H0[8] = {
    0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
    0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u,
};

#define ROTR(x, n) (((x) >> (n)) | ((x) << (32u - (n))))
#define CH(x, y, z)  (((x) & (y)) ^ (~(x) & (z)))
#define MAJ(x, y, z) (((x) & (y)) ^ ((x) & (z)) ^ ((y) & (z)))
#define SIGMA0(x) (ROTR((x), 2u) ^ ROTR((x), 13u) ^ ROTR((x), 22u))
#define SIGMA1(x) (ROTR((x), 6u) ^ ROTR((x), 11u) ^ ROTR((x), 25u))
#define sigma0(x) (ROTR((x), 7u) ^ ROTR((x), 18u) ^ ((x) >> 3u))
#define sigma1(x) (ROTR((x), 17u) ^ ROTR((x), 19u) ^ ((x) >> 10u))

static uint32_t leer_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static void escribir_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

/* Compresion de un bloque de 512 bits (sec. 6.2.2). */
static void comprimir(uint32_t h[8], const uint8_t bloque[SHA256_BLOQUE])
{
    uint32_t w[64];
    for (int t = 0; t < 16; ++t) w[t] = leer_be32(bloque + 4 * t);
    for (int t = 16; t < 64; ++t) w[t] = sigma1(w[t - 2]) + w[t - 7] + sigma0(w[t - 15]) + w[t - 16];

    uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
    uint32_t e = h[4], f = h[5], g = h[6], k = h[7];
    for (int t = 0; t < 64; ++t) {
        uint32_t t1 = k + SIGMA1(e) + CH(e, f, g) + K[t] + w[t];
        uint32_t t2 = SIGMA0(a) + MAJ(a, b, c);
        k = g;
        g = f;
        f = e;
        e = d + t1;
        d = c;
        c = b;
        b = a;
        a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d;
    h[4] += e; h[5] += f; h[6] += g; h[7] += k;
}

void sha256_iniciar(sha256_ctx *ctx)
{
    memcpy(ctx->h, H0, sizeof H0);
    ctx->usados = 0;
    ctx->total = 0;
}

void sha256_actualizar(sha256_ctx *ctx, const void *datos, size_t largo)
{
    const uint8_t *p = (const uint8_t *)datos;
    ctx->total += largo;

    /* completar un bloque pendiente */
    if (ctx->usados > 0) {
        size_t falta = SHA256_BLOQUE - ctx->usados;
        size_t n = largo < falta ? largo : falta;
        memcpy(ctx->bloque + ctx->usados, p, n);
        ctx->usados += n;
        p += n;
        largo -= n;
        if (ctx->usados < SHA256_BLOQUE) return;
        comprimir(ctx->h, ctx->bloque);
        ctx->usados = 0;
    }
    /* bloques completos directamente desde la entrada */
    while (largo >= SHA256_BLOQUE) {
        comprimir(ctx->h, p);
        p += SHA256_BLOQUE;
        largo -= SHA256_BLOQUE;
    }
    /* resto para la proxima llamada */
    if (largo > 0) {
        memcpy(ctx->bloque, p, largo);
        ctx->usados = largo;
    }
}

void sha256_finalizar(sha256_ctx *ctx, uint8_t resumen[SHA256_RESUMEN])
{
    /* Relleno (sec. 5.1.1): un bit 1, ceros hasta 448 mod 512 y el largo del
     * mensaje en bits como entero de 64 bits big-endian. */
    const uint64_t bits = ctx->total * 8u;
    size_t i = ctx->usados;
    ctx->bloque[i++] = 0x80;
    if (i > SHA256_BLOQUE - 8) { /* no caben los 8 bytes del largo: otro bloque */
        memset(ctx->bloque + i, 0, SHA256_BLOQUE - i);
        comprimir(ctx->h, ctx->bloque);
        i = 0;
    }
    memset(ctx->bloque + i, 0, SHA256_BLOQUE - 8 - i);
    escribir_be32(ctx->bloque + 56, (uint32_t)(bits >> 32));
    escribir_be32(ctx->bloque + 60, (uint32_t)bits);
    comprimir(ctx->h, ctx->bloque);

    for (int j = 0; j < 8; ++j) escribir_be32(resumen + 4 * j, ctx->h[j]);
    sha256_iniciar(ctx);
}

void sha256(const void *datos, size_t largo, uint8_t resumen[SHA256_RESUMEN])
{
    sha256_ctx ctx;
    sha256_iniciar(&ctx);
    sha256_actualizar(&ctx, datos, largo);
    sha256_finalizar(&ctx, resumen);
}
