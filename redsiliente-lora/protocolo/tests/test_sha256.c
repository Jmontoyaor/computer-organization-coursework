/* =============================================================================
 *  test_sha256.c - SHA-256 contra los vectores de FIPS 180-4 / NIST
 * ============================================================================= */
#include <stdlib.h>

#include "prueba.h"
#include "sha256.h"

static void resumen_hex(const void *datos, size_t largo, char hex[65])
{
    uint8_t r[SHA256_RESUMEN];
    sha256(datos, largo, r);
    prueba_a_hex(r, sizeof r, hex);
}

/* El mismo mensaje entregado en trozos de 'paso' bytes debe dar igual. */
static void resumen_por_trozos(const uint8_t *datos, size_t largo, size_t paso, char hex[65])
{
    sha256_ctx ctx;
    uint8_t r[SHA256_RESUMEN];
    sha256_iniciar(&ctx);
    for (size_t i = 0; i < largo; i += paso) {
        size_t n = (largo - i < paso) ? largo - i : paso;
        sha256_actualizar(&ctx, datos + i, n);
    }
    sha256_finalizar(&ctx, r);
    prueba_a_hex(r, sizeof r, hex);
}

int main(void)
{
    char hex[65];

    /* Vectores de FIPS 180-4 (ejemplos de NIST CSRC) */
    resumen_hex("", 0, hex);
    VERIFICAR_TEXTO(hex, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");

    resumen_hex("abc", 3, hex);
    VERIFICAR_TEXTO(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");

    {   /* 448 bits: el relleno no cabe y se necesita un segundo bloque */
        const char *m = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
        VERIFICAR_ENTERO(strlen(m) * 8, 448);
        resumen_hex(m, strlen(m), hex);
        VERIFICAR_TEXTO(hex, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    }

    {   /* 896 bits (ejemplo largo de NIST) */
        const char *m = "abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmn"
                        "hijklmnoijklmnopjklmnopqklmnopqrlmnopqrsmnopqrstnopqrstu";
        resumen_hex(m, strlen(m), hex);
        VERIFICAR_TEXTO(hex, "cf5b16a778af8380036ce59e7b0492370b249b11e8f07a51afac45037afee9d1");
    }

    {   /* un millon de 'a', de una vez y en trozos de distinto tamano */
        const size_t n = 1000000;
        uint8_t *m = malloc(n);
        VERIFICAR(m != NULL);
        if (m != NULL) {
            const size_t pasos[] = {1, 55, 63, 64, 65, 1000, 4096};
            memset(m, 'a', n);
            resumen_hex(m, n, hex);
            VERIFICAR_TEXTO(hex, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
            for (size_t i = 0; i < sizeof pasos / sizeof pasos[0]; ++i) {
                resumen_por_trozos(m, n, pasos[i], hex);
                VERIFICAR_TEXTO(hex, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
            }
            free(m);
        }
    }

    {   /* largos en la frontera del relleno (referencia: hashlib de Python) */
        static const struct { size_t n; const char *hex; } casos[] = {
            {55,  "9f4390f8d30c2dd92ec9f095b65e2b9ae9b0a925a5258e241c9f1e910f734318"},
            {56,  "b35439a4ac6f0948b6d6f9e3c6af0f5f590ce20f1bde7090ef7970686ec6738a"},
            {63,  "7d3e74a05d7db15bce4ad9ec0658ea98e3f06eeecf16b4c6fff2da457ddc2f34"},
            {64,  "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb"},
            {65,  "635361c48bb9eab14198e76ea8ab7f1a41685d6ad62aa9146d301d4f17eb0ae0"},
            {119, "31eba51c313a5c08226adf18d4a359cfdfd8d2e816b13f4af952f7ea6584dcfb"},
            {120, "2f3d335432c70b580af0e8e1b3674a7c020d683aa5f73aaaedfdc55af904c21c"},
        };
        uint8_t a[128];
        memset(a, 'a', sizeof a);
        for (size_t i = 0; i < sizeof casos / sizeof casos[0]; ++i) {
            resumen_hex(a, casos[i].n, hex);
            VERIFICAR_TEXTO(hex, casos[i].hex);
            resumen_por_trozos(a, casos[i].n, 1, hex);
            VERIFICAR_TEXTO(hex, casos[i].hex);
        }
    }

    {   /* el contexto se puede reutilizar tras finalizar */
        sha256_ctx ctx;
        uint8_t r[SHA256_RESUMEN];
        sha256_iniciar(&ctx);
        sha256_actualizar(&ctx, "basura", 6);
        sha256_finalizar(&ctx, r);
        sha256_iniciar(&ctx);
        sha256_actualizar(&ctx, "abc", 3);
        sha256_finalizar(&ctx, r);
        prueba_a_hex(r, sizeof r, hex);
        VERIFICAR_TEXTO(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    }

    return PRUEBA_FIN("test_sha256");
}
