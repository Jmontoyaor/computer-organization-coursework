/* =============================================================================
 *  protocolo_cli.c - Interfaz de linea de comandos de la libreria (para cruces)
 * -----------------------------------------------------------------------------
 *  Lee ordenes por la entrada estandar, una por linea, y responde una linea por
 *  orden. Los textos arbitrarios viajan en hex para no chocar con espacios.
 *    S <msg_hex>                    -> sha256 en hex
 *    H <llave_hex> <msg_hex>        -> hmac_sha256 en hex (64) y HMAC8
 *    T <llave_hex> <nodo> <seq> <evento> <lat> <lon> <gps> <batt> <accel> <qty>
 *                                   -> trama del nodo (o ERR)
 *    A <llave_hex> <device_id> <seq> -> ACK del gateway (o ERR)
 *    C <llave_hex> <linea_hex>      -> clase de la linea en el PC
 *  Un campo hex vacio se escribe como "-".
 * ============================================================================= */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "uart_linea.h"

#define MAX_ORDEN 4096

static int valor_hex(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* "-" = vacio. Devuelve el largo o -1 si el hex es invalido. */
static long de_hex(const char *hex, unsigned char *salida, size_t capacidad)
{
    if (strcmp(hex, "-") == 0) return 0;
    size_t n = strlen(hex);
    if (n % 2 != 0 || n / 2 > capacidad) return -1;
    for (size_t i = 0; i < n / 2; ++i) {
        int a = valor_hex(hex[2 * i]), b = valor_hex(hex[2 * i + 1]);
        if (a < 0 || b < 0) return -1;
        salida[i] = (unsigned char)(a * 16 + b);
    }
    return (long)(n / 2);
}

static void imprimir_hex(const uint8_t *d, size_t n)
{
    for (size_t i = 0; i < n; ++i) printf("%02x", d[i]);
}

/* Llave en hex -> cadena C (la llave del contrato no lleva '\0'). */
static int llave_texto(const char *hex, char *llave, size_t capacidad)
{
    long n = de_hex(hex, (unsigned char *)llave, capacidad - 1);
    if (n < 0) return -1;
    llave[n] = '\0';
    return 0;
}

int main(void)
{
    static char orden[MAX_ORDEN];
    static unsigned char a[MAX_ORDEN], b[MAX_ORDEN];
    char *tok[12];

    while (fgets(orden, sizeof orden, stdin) != NULL) {
        size_t n = strlen(orden);
        while (n > 0 && (orden[n - 1] == '\n' || orden[n - 1] == '\r')) orden[--n] = '\0';
        int nt = 0;
        for (char *p = strtok(orden, " "); p != NULL && nt < 12; p = strtok(NULL, " ")) tok[nt++] = p;
        if (nt == 0) continue;

        if (strcmp(tok[0], "S") == 0 && nt == 2) {
            long lm = de_hex(tok[1], a, sizeof a);
            uint8_t r[SHA256_RESUMEN];
            if (lm < 0) { puts("ERR"); continue; }
            sha256(a, (size_t)lm, r);
            imprimir_hex(r, sizeof r);
            putchar('\n');
        } else if (strcmp(tok[0], "H") == 0 && nt == 3) {
            long lk = de_hex(tok[1], a, sizeof a), lm = de_hex(tok[2], b, sizeof b);
            uint8_t mac[SHA256_RESUMEN];
            char h8[HMAC8_LARGO + 1];
            if (lk < 0 || lm < 0) { puts("ERR"); continue; }
            hmac_sha256(a, (size_t)lk, b, (size_t)lm, mac);
            hmac8_hex(a, (size_t)lk, b, (size_t)lm, h8);
            imprimir_hex(mac, sizeof mac);
            printf(" %s\n", h8);
        } else if (strcmp(tok[0], "T") == 0 && nt == 11) {
            char llave[512], f[256];
            trama_datos d;
            if (llave_texto(tok[1], llave, sizeof llave) != 0) { puts("ERR"); continue; }
            d.nodo = (unsigned)strtoul(tok[2], NULL, 10);
            d.seq = (uint32_t)strtoul(tok[3], NULL, 10);
            d.evento = tok[4][0];
            d.lat = strtod(tok[5], NULL);
            d.lon = strtod(tok[6], NULL);
            d.gps_fix = atoi(tok[7]);
            d.batt_mv = atoi(tok[8]);
            d.accel_g = strtof(tok[9], NULL);
            d.qty = atoi(tok[10]);
            if (trama_construir(&d, llave, f, sizeof f) < 0) puts("ERR");
            else puts(f);
        } else if (strcmp(tok[0], "A") == 0 && nt == 4) {
            char llave[512], ack[UART_MAX_ACK];
            if (llave_texto(tok[1], llave, sizeof llave) != 0 ||
                ack_construir(tok[2], tok[3], llave, ack, sizeof ack) < 0) {
                puts("ERR");
                continue;
            }
            puts(ack);
        } else if (strcmp(tok[0], "C") == 0 && nt == 3) {
            char llave[512];
            uart_info info;
            long ll = de_hex(tok[2], a, sizeof a);
            if (llave_texto(tok[1], llave, sizeof llave) != 0 || ll < 0) { puts("ERR"); continue; }
            puts(uart_clase_nombre(uart_clasificar(a, (size_t)ll, llave, &info)));
        } else {
            puts("ERR");
        }
    }
    return 0;
}
