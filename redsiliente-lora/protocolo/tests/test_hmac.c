/* =============================================================================
 *  test_hmac.c - HMAC-SHA256 contra RFC 4231 (casos 1, 2, 3, 4, 6 y 7) y HMAC8
 * ============================================================================= */
#include "hmac_sha256.h"
#include "prueba.h"
#include "trama.h"

static void mac_hex(const void *llave, size_t ll, const void *msj, size_t lm, char hex[65])
{
    uint8_t mac[SHA256_RESUMEN];
    hmac_sha256(llave, ll, msj, lm, mac);
    prueba_a_hex(mac, sizeof mac, hex);
}

int main(void)
{
    char hex[65];
    uint8_t llave[131];
    uint8_t datos[50];

    /* Caso 1: llave 0x0b x 20, "Hi There" */
    memset(llave, 0x0b, 20);
    mac_hex(llave, 20, "Hi There", 8, hex);
    VERIFICAR_TEXTO(hex, "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7");

    /* Caso 2: llave mas corta que la salida */
    mac_hex("Jefe", 4, "what do ya want for nothing?", 28, hex);
    VERIFICAR_TEXTO(hex, "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843");

    /* Caso 3: llave 0xaa x 20, datos 0xdd x 50 */
    memset(llave, 0xaa, 20);
    memset(datos, 0xdd, 50);
    mac_hex(llave, 20, datos, 50, hex);
    VERIFICAR_TEXTO(hex, "773ea91e36800e46854db8ebd09181a72959098b3ef8c122d9635514ced565fe");

    /* Caso 4: llave 0x01..0x19, datos 0xcd x 50 */
    for (int i = 0; i < 25; ++i) llave[i] = (uint8_t)(i + 1);
    memset(datos, 0xcd, 50);
    mac_hex(llave, 25, datos, 50, hex);
    VERIFICAR_TEXTO(hex, "82558a389a443c0ea4cc819899f2083a85f0faa3e578f8077a2e3ff46729665b");

    /* Caso 6: llave de 131 bytes (mayor que el bloque: se usa su hash) */
    memset(llave, 0xaa, 131);
    {
        const char *m = "Test Using Larger Than Block-Size Key - Hash Key First";
        mac_hex(llave, 131, m, strlen(m), hex);
        VERIFICAR_TEXTO(hex, "60e431591ee0b67f0d8a26aacbf5b77f8e0bc6213728c5140546040f0ee37f54");
    }

    /* Caso 7: llave y datos mayores que el bloque */
    {
        const char *m = "This is a test using a larger than block-size key and a larger "
                        "than block-size data. The key needs to be hashed before being "
                        "used by the HMAC algorithm.";
        mac_hex(llave, 131, m, strlen(m), hex);
        VERIFICAR_TEXTO(hex, "9b09ffa71b942fcb27635fbcd5b0e944bfdc63644f0713938a7f51535c3a35e2");
    }

    /* Llave de 0, 64 (justo el bloque) y 65 bytes (referencia: hmac de Python) */
    mac_hex("", 0, "", 0, hex);
    VERIFICAR_TEXTO(hex, "b613679a0814d9ec772f95d778c35fc5ff1697c493715653c6c712144292c5ad");
    memset(llave, 'k', 65);
    mac_hex(llave, 64, "NODE-01|1|H", 11, hex);
    VERIFICAR_TEXTO(hex, "1f5143da4dcabb4a1b82bf6b4f3195eabd223e7291f111a1593e89e35c47e1a5");
    mac_hex(llave, 65, "NODE-01|1|H", 11, hex);
    VERIFICAR_TEXTO(hex, "4f9a77f7f7ace2556bc7aeeae723cd84eeeed0080016914b75431ce039b4b924");

    /* HMAC8: 8 hex en minuscula del texto anterior al HMAC8 */
    {
        char h8[HMAC8_LARGO + 1];
        const char *k = TRAMA_LLAVE_DEMO;
        const char *cuerpo = "NODE-02|14|2|5.0714|-75.5246|1|3920|0.48|3";
        memset(h8, 'X', sizeof h8);
        hmac8_hex(k, strlen(k), cuerpo, strlen(cuerpo), h8);
        VERIFICAR_TEXTO(h8, "60da5124");
        VERIFICAR_ENTERO(h8[8], '\0');

        hmac8_hex(k, strlen(k), "ACK|NODE-01|14", 14, h8);
        VERIFICAR_TEXTO(h8, "1dcf7874");

        /* solo cuenta el largo indicado, no el '\0' */
        hmac8_hex(k, strlen(k), "ACK|NODE-01|14|basura", 14, h8);
        VERIFICAR_TEXTO(h8, "1dcf7874");
    }

    return PRUEBA_FIN("test_hmac");
}
