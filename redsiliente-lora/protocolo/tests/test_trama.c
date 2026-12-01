/* =============================================================================
 *  test_trama.c - Trama del nodo, validacion del gateway y ACK
 * ============================================================================= */
#include <stdlib.h>

#include "prueba.h"
#include "trama.h"

#define LLAVE TRAMA_LLAVE_DEMO

/* Ejemplo de los README (brigadista, 3 personas atrapadas) */
static const char *EJEMPLO = "NODE-02|14|2|5.0714|-75.5246|1|3920|0.48|3|60da5124";

/* cuerpo (9 campos) + "|" + HMAC8 correcto */
static void firmar(const char *cuerpo, char *salida)
{
    char h8[HMAC8_LARGO + 1];
    hmac8_hex(LLAVE, strlen(LLAVE), cuerpo, strlen(cuerpo), h8);
    sprintf(salida, "%s|%s", cuerpo, h8);
}

/* Un rechazo debe devolver su codigo y dejar la salida intacta. */
static void verificar_rechazo(const char *texto, size_t largo, trama_resultado esperado, int linea)
{
    trama_recibida t, copia;
    memset(&t, 0xA5, sizeof t);
    memcpy(&copia, &t, sizeof t);
    trama_resultado r = trama_validar(texto, largo, LLAVE, &t);
    if (r != esperado) {
        fprintf(stderr, "  (caso de la linea %d: \"%.60s\")\n", linea, texto);
    }
    VERIFICAR_ENTERO(r, esperado);
    VERIFICAR(memcmp(&t, &copia, sizeof t) == 0);
    VERIFICAR(!trama_se_reenvia(r));
}
#define RECHAZO(texto, esperado) verificar_rechazo((texto), strlen(texto), (esperado), __LINE__)

/* Cuerpo valido con un campo reemplazado; la trama se firma bien para que
 * solo falle la regla que se prueba. */
static void con_campo(int campo, const char *valor, char *salida)
{
    const char *base[9] = {"NODE-02", "14", "2", "5.0714", "-75.5246", "1", "3920", "0.48", "3"};
    char cuerpo[300] = "";
    for (int i = 0; i < 9; ++i) {
        if (i) strcat(cuerpo, "|");
        strcat(cuerpo, i == campo ? valor : base[i]);
    }
    firmar(cuerpo, salida);
}

static void probar_construccion(void)
{
    char out[128];
    trama_datos d = {2, 14, '2', 5.0714, -75.5246, 1, 3920, 0.48f, 3};

    /* el ejemplo del README, byte a byte */
    int n = trama_construir(&d, LLAVE, out, sizeof out);
    VERIFICAR_TEXTO(out, EJEMPLO);
    VERIFICAR_ENTERO(n, 51);
    VERIFICAR_ENTERO(n, strlen(EJEMPLO));

    /* ejemplo del lider en el contrato de datos (QTY = 0) */
    trama_datos lider = {1, 14, '2', 5.0562, -75.4928, 1, 3920, 0.48f, 0};
    trama_construir(&lider, LLAVE, out, sizeof out);
    VERIFICAR_TEXTO(out, "NODE-01|14|2|5.0562|-75.4928|1|3920|0.48|0|858a6a28");

    /* tramas reales capturadas de las placas (firmadas por mbedTLS en el ESP32);
     * accel_g es el float 0.02f que el nodo simula hasta tener el MPU6050 */
    {
        static const struct { trama_datos d; const char *esperada; } reales[] = {
            {{1, 86, 'H', 5.0562, -75.4928, 0, 4384, 0.02f, 0}, "NODE-01|86|H|5.0562|-75.4928|0|4384|0.02|0|181ffdff"},
            {{2, 63, 'H', 5.0714, -75.5246, 0, 4180, 0.02f, 0}, "NODE-02|63|H|5.0714|-75.5246|0|4180|0.02|0|aae7d489"},
            {{2, 53, '3', 5.0714, -75.5246, 0, 4202, 0.02f, 0}, "NODE-02|53|3|5.0714|-75.5246|0|4202|0.02|0|06246593"},
            {{1, 75, '2', 5.0562, -75.4928, 0, 4362, 0.02f, 0}, "NODE-01|75|2|5.0562|-75.4928|0|4362|0.02|0|94a4ee1b"},
        };
        for (size_t i = 0; i < sizeof reales / sizeof reales[0]; ++i) {
            trama_construir(&reales[i].d, LLAVE, out, sizeof out);
            VERIFICAR_TEXTO(out, reales[i].esperada);
        }
    }

    /* evento automatico 5: el nodo simula 0.65f */
    trama_datos mems = {2, 9, '5', 5.0714, -75.5246, 0, 4100, 0.65f, 0};
    trama_construir(&mems, LLAVE, out, sizeof out);
    VERIFICAR(strstr(out, "NODE-02|9|5|5.0714|-75.5246|0|4100|0.65|0|") == out);

    /* QTY se recorta a 0..99 como sendFrame() */
    d.qty = 150;
    trama_construir(&d, LLAVE, out, sizeof out);
    VERIFICAR(strstr(out, "|0.48|99|") != NULL);
    d.qty = -5;
    trama_construir(&d, LLAVE, out, sizeof out);
    VERIFICAR(strstr(out, "|0.48|0|") != NULL);
    d.qty = 3;

    /* SEQ maximo de 32 bits: 10 digitos, el gateway lo acepta */
    d.seq = 4294967295u;
    n = trama_construir(&d, LLAVE, out, sizeof out);
    VERIFICAR(strstr(out, "NODE-02|4294967295|2|") == out);
    {
        trama_recibida t;
        VERIFICAR_ENTERO(trama_validar(out, (size_t)n, LLAVE, &t), TRAMA_OK);
        VERIFICAR_ENTERO(t.seq, 4294967295u);
    }
    d.seq = 14;

    /* argumentos invalidos o buffer chico: -1 y la salida queda igual */
    {
        char intacta[128];
        memset(out, '#', sizeof out);
        memcpy(intacta, out, sizeof out);
        trama_datos mal = d;
        mal.evento = 'X';
        VERIFICAR_ENTERO(trama_construir(&mal, LLAVE, out, sizeof out), -1);
        mal = d;
        mal.gps_fix = 2;
        VERIFICAR_ENTERO(trama_construir(&mal, LLAVE, out, sizeof out), -1);
        VERIFICAR_ENTERO(trama_construir(&d, LLAVE, out, 51), -1); /* falta el '\0' */
        VERIFICAR_ENTERO(trama_construir(NULL, LLAVE, out, sizeof out), -1);
        VERIFICAR_ENTERO(trama_construir(&d, NULL, out, sizeof out), -1);
        VERIFICAR(memcmp(out, intacta, sizeof out) == 0);
        VERIFICAR_ENTERO(trama_construir(&d, LLAVE, out, 52), 51);
    }
}

static void probar_validacion_ok(void)
{
    trama_recibida t;
    VERIFICAR_ENTERO(trama_validar(EJEMPLO, strlen(EJEMPLO), LLAVE, &t), TRAMA_OK);
    VERIFICAR_TEXTO(t.linea, EJEMPLO);
    VERIFICAR_ENTERO(t.largo, 51);
    VERIFICAR_TEXTO(trama_campo_texto(&t, TRAMA_CAMPO_DEVICE_ID), "NODE-02");
    VERIFICAR_TEXTO(trama_campo_texto(&t, TRAMA_CAMPO_SEQ), "14");
    VERIFICAR_TEXTO(trama_campo_texto(&t, TRAMA_CAMPO_LAT), "5.0714");
    VERIFICAR_TEXTO(trama_campo_texto(&t, TRAMA_CAMPO_LON), "-75.5246");
    VERIFICAR_TEXTO(trama_campo_texto(&t, TRAMA_CAMPO_BATT_MV), "3920");
    VERIFICAR_TEXTO(trama_campo_texto(&t, TRAMA_CAMPO_ACCEL_G), "0.48");
    VERIFICAR_TEXTO(trama_campo_texto(&t, TRAMA_CAMPO_HMAC8), "60da5124");
    VERIFICAR(trama_campo_texto(&t, (trama_campo)10) == NULL);
    VERIFICAR_ENTERO(t.seq, 14);
    VERIFICAR_ENTERO(t.evento, '2');
    VERIFICAR_ENTERO(t.gps_fix, 1);
    VERIFICAR_ENTERO(t.qty, 3);
    VERIFICAR_ENTERO(t.firma_ok, 1);
    VERIFICAR(trama_se_reenvia(TRAMA_OK));

    /* el gateway compara el HMAC8 sin distinguir mayusculas (strcasecmp) */
    VERIFICAR_ENTERO(trama_validar("NODE-02|14|2|5.0714|-75.5246|1|3920|0.48|3|60DA5124", 51, LLAVE, &t), TRAMA_OK);

    /* limites aceptados */
    {
        char f[300];
        static const struct { int campo; const char *valor; } validos[] = {
            {1, "0"}, {1, "007"}, {1, "9999999999"}, {2, "H"}, {2, "0"}, {2, "9"},
            {5, "0"}, {8, "0"}, {8, "07"}, {8, "99"},
            /* el gateway NO valida LAT, LON, BATT_MV ni ACCEL_G: los reenvia tal cual */
            {3, "norte"}, {4, ""}, {6, "-"}, {7, "x.y"},
        };
        for (size_t i = 0; i < sizeof validos / sizeof validos[0]; ++i) {
            con_campo(validos[i].campo, validos[i].valor, f);
            trama_resultado r = trama_validar(f, strlen(f), LLAVE, &t);
            if (r != TRAMA_OK) fprintf(stderr, "  (valido: \"%s\")\n", f);
            VERIFICAR_ENTERO(r, TRAMA_OK);
        }
        con_campo(1, "9999999999", f);
        trama_validar(f, strlen(f), LLAVE, &t);
        VERIFICAR_ENTERO(t.seq, 9999999999ull);
    }

    /* saneado: fin de linea y '\0' se quitan; un no imprimible pasa a '?' */
    {
        char f[128];
        size_t n = strlen(EJEMPLO);
        memcpy(f, EJEMPLO, n);
        memcpy(f + n, "\r\n", 2);
        VERIFICAR_ENTERO(trama_validar(f, n + 2, LLAVE, &t), TRAMA_OK);
        VERIFICAR_TEXTO(t.linea, EJEMPLO);

        memcpy(f, "NODE-0\0002", 8); /* '\0' en medio de DEVICE_ID */
        memcpy(f + 8, EJEMPLO + 7, n - 7);
        VERIFICAR_ENTERO(trama_validar(f, n + 1, LLAVE, &t), TRAMA_OK);
        VERIFICAR_TEXTO(t.linea, EJEMPLO);

        memcpy(f, EJEMPLO, n);
        f[15] = 0x01; /* dentro de LAT: se reenvia con '?' y la firma ya no coincide */
        VERIFICAR_ENTERO(trama_validar(f, n, LLAVE, &t), TRAMA_FIRMA_INVALIDA);
        VERIFICAR_TEXTO(t.linea, "NODE-02|14|2|5.?714|-75.5246|1|3920|0.48|3|60da5124");

        char s[TRAMA_MAX_CARGA + 1];
        VERIFICAR_ENTERO(trama_sanear("a\rb\nc\0d\x01\x7f\xff~ ", 12, s), 9);
        VERIFICAR_TEXTO(s, "abcd???~ ");
    }

    /* 255 bytes (maximo del FIFO): se acepta */
    {
        char cuerpo[300], f[300];
        strcpy(cuerpo, "NODE-01|1|2|5.");
        size_t relleno = 246 - strlen("NODE-01|1|2|5.|-75.4928|0|4000|0.02|0");
        for (size_t i = 0; i < relleno; ++i) strcat(cuerpo, "0");
        strcat(cuerpo, "|-75.4928|0|4000|0.02|0");
        firmar(cuerpo, f);
        VERIFICAR_ENTERO(strlen(f), 255);
        VERIFICAR_ENTERO(trama_validar(f, 255, LLAVE, &t), TRAMA_OK);
        VERIFICAR_ENTERO(t.largo, 255);
    }
}

static void probar_rechazos(void)
{
    char f[300];

    /* numero de campos != 10 */
    RECHAZO("hola", TRAMA_ERR_CAMPOS);
    RECHAZO("", TRAMA_ERR_CAMPOS);
    RECHAZO("NODE-02|14|2|5.0714|-75.5246|1|3920|0.48|3", TRAMA_ERR_CAMPOS);              /* 9 */
    RECHAZO("NODE-02|14|2|5.0714|-75.5246|1|3920|0.48|3|60da5124|-84", TRAMA_ERR_CAMPOS); /* 11 */
    RECHAZO("NODE-02|14|2|5.0714|-75.5246|1|3920|0.48|3|60da5124|", TRAMA_ERR_CAMPOS);    /* '|' final */
    RECHAZO("NODE-02|14|2|5.0714|-75.5246|3920|0.48|3|60da5124", TRAMA_ERR_CAMPOS);       /* v1 */

    /* DEVICE_ID no registrado */
    con_campo(0, "NODE-03", f); RECHAZO(f, TRAMA_ERR_DEVICE_ID);
    con_campo(0, "node-02", f); RECHAZO(f, TRAMA_ERR_DEVICE_ID);
    con_campo(0, "", f);        RECHAZO(f, TRAMA_ERR_DEVICE_ID);
    con_campo(0, "NODE-2", f);  RECHAZO(f, TRAMA_ERR_DEVICE_ID);

    /* SEQ no numerico */
    con_campo(1, "", f);            RECHAZO(f, TRAMA_ERR_SEQ);
    con_campo(1, "abc", f);         RECHAZO(f, TRAMA_ERR_SEQ);
    con_campo(1, "-1", f);          RECHAZO(f, TRAMA_ERR_SEQ);
    con_campo(1, "+1", f);          RECHAZO(f, TRAMA_ERR_SEQ);
    con_campo(1, "1.5", f);         RECHAZO(f, TRAMA_ERR_SEQ);
    con_campo(1, "12345678901", f); RECHAZO(f, TRAMA_ERR_SEQ); /* 11 digitos */

    /* EVENT_CODE fuera de 0..9 y distinto de H */
    con_campo(2, "10", f); RECHAZO(f, TRAMA_ERR_EVENT_CODE);
    con_campo(2, "A", f);  RECHAZO(f, TRAMA_ERR_EVENT_CODE);
    con_campo(2, "h", f);  RECHAZO(f, TRAMA_ERR_EVENT_CODE);
    con_campo(2, "HH", f); RECHAZO(f, TRAMA_ERR_EVENT_CODE);
    con_campo(2, "", f);   RECHAZO(f, TRAMA_ERR_EVENT_CODE);
    con_campo(2, "-1", f); RECHAZO(f, TRAMA_ERR_EVENT_CODE);

    /* GPS_FIX distinto de 0/1 */
    con_campo(5, "2", f);  RECHAZO(f, TRAMA_ERR_GPS_FIX);
    con_campo(5, "", f);   RECHAZO(f, TRAMA_ERR_GPS_FIX);
    con_campo(5, "01", f); RECHAZO(f, TRAMA_ERR_GPS_FIX);

    /* QTY fuera de 0..99 */
    con_campo(8, "100", f); RECHAZO(f, TRAMA_ERR_QTY);
    con_campo(8, "099", f); RECHAZO(f, TRAMA_ERR_QTY); /* 3 digitos */
    con_campo(8, "-1", f);  RECHAZO(f, TRAMA_ERR_QTY);
    con_campo(8, "", f);    RECHAZO(f, TRAMA_ERR_QTY);
    con_campo(8, "1a", f);  RECHAZO(f, TRAMA_ERR_QTY);

    /* HMAC8 no tiene 8 caracteres */
    RECHAZO("NODE-02|14|2|5.0714|-75.5246|1|3920|0.48|3|60da512", TRAMA_ERR_HMAC8);
    RECHAZO("NODE-02|14|2|5.0714|-75.5246|1|3920|0.48|3|60da51245", TRAMA_ERR_HMAC8);
    RECHAZO("NODE-02|14|2|5.0714|-75.5246|1|3920|0.48|3|", TRAMA_ERR_HMAC8);

    /* orden de las reglas: gana la primera que falla */
    RECHAZO("NODE-09|x|Z|a|b|7|c|d|999|1", TRAMA_ERR_DEVICE_ID);
    RECHAZO("NODE-01|x|Z|a|b|7|c|d|999|1", TRAMA_ERR_SEQ);
    RECHAZO("NODE-01|1|Z|a|b|7|c|d|999|1", TRAMA_ERR_EVENT_CODE);
    RECHAZO("NODE-01|1|2|a|b|7|c|d|999|1", TRAMA_ERR_GPS_FIX);
    RECHAZO("NODE-01|1|2|a|b|0|c|d|999|1", TRAMA_ERR_QTY);
    RECHAZO("NODE-01|1|2|a|b|0|c|d|9|1", TRAMA_ERR_HMAC8);

    /* mas de 255 bytes: no cabe en el FIFO del SX1276 */
    {
        char grande[300];
        size_t n = strlen(EJEMPLO);
        memcpy(grande, EJEMPLO, n);
        memset(grande + n, '0', sizeof grande - n);
        verificar_rechazo(grande, 256, TRAMA_ERR_TAMANO, __LINE__);
    }

    /* argumentos nulos */
    {
        trama_recibida t;
        VERIFICAR_ENTERO(trama_validar(NULL, 3, LLAVE, &t), TRAMA_ERR_ARGUMENTO);
        VERIFICAR_ENTERO(trama_validar(EJEMPLO, 51, NULL, &t), TRAMA_ERR_ARGUMENTO);
        VERIFICAR_ENTERO(trama_validar(EJEMPLO, 51, LLAVE, NULL), TRAMA_ERR_ARGUMENTO);
    }
}

/* Firma alterada: NO es un rechazo del gateway. La trama se reenvia al PC
 * (salida llena, firma_ok = 0) pero no recibe ACK. */
static void probar_firma_alterada(void)
{
    trama_recibida t;
    memset(&t, 0xA5, sizeof t);
    const char *hmac_malo = "NODE-02|14|2|5.0714|-75.5246|1|3920|0.48|3|60da5125";
    VERIFICAR_ENTERO(trama_validar(hmac_malo, strlen(hmac_malo), LLAVE, &t), TRAMA_FIRMA_INVALIDA);
    VERIFICAR_ENTERO(t.firma_ok, 0);
    VERIFICAR_TEXTO(t.linea, hmac_malo);
    VERIFICAR(trama_se_reenvia(TRAMA_FIRMA_INVALIDA));

    const char *cuerpo_malo = "NODE-02|14|2|5.0714|-75.5246|1|3920|0.48|4|60da5124";
    VERIFICAR_ENTERO(trama_validar(cuerpo_malo, strlen(cuerpo_malo), LLAVE, &t), TRAMA_FIRMA_INVALIDA);
    VERIFICAR_ENTERO(t.qty, 4);

    /* con otra llave la firma del ejemplo no vale */
    VERIFICAR_ENTERO(trama_validar(EJEMPLO, 51, "LLAVE_EQUIVOCADA", &t), TRAMA_FIRMA_INVALIDA);
}

static void probar_motivos_y_registro(void)
{
    VERIFICAR_TEXTO(trama_motivo(TRAMA_ERR_CAMPOS), "numero de campos != 10");
    VERIFICAR_TEXTO(trama_motivo(TRAMA_ERR_DEVICE_ID), "DEVICE_ID no registrado");
    VERIFICAR_TEXTO(trama_motivo(TRAMA_ERR_SEQ), "SEQ no numerico");
    VERIFICAR_TEXTO(trama_motivo(TRAMA_ERR_EVENT_CODE), "EVENT_CODE fuera de 0..9 y distinto de H");
    VERIFICAR_TEXTO(trama_motivo(TRAMA_ERR_GPS_FIX), "GPS_FIX distinto de 0/1");
    VERIFICAR_TEXTO(trama_motivo(TRAMA_ERR_QTY), "QTY fuera de 0..99");
    VERIFICAR_TEXTO(trama_motivo(TRAMA_ERR_HMAC8), "HMAC8 no tiene 8 caracteres");
    VERIFICAR_TEXTO(trama_motivo(TRAMA_FIRMA_INVALIDA), "HMAC8 invalido, sin ACK");
    VERIFICAR(trama_motivo(TRAMA_ERR_TAMANO) != NULL);
    VERIFICAR(trama_motivo((trama_resultado)99) != NULL);

    VERIFICAR_ENTERO(trama_nodo_indice("NODE-01"), 0);
    VERIFICAR_ENTERO(trama_nodo_indice("NODE-02"), 1);
    VERIFICAR_ENTERO(trama_nodo_indice("NODE-03"), -1);
    VERIFICAR_ENTERO(trama_nodo_indice(NULL), -1);
    VERIFICAR_ENTERO(trama_nodo_registrado("NODE-02"), 1);
    VERIFICAR_TEXTO(trama_nodo_id(1), "NODE-02");
    VERIFICAR(trama_nodo_id(2) == NULL);
    VERIFICAR_TEXTO(trama_nodo_responsable(0), "Lider Palogrande");
    VERIFICAR_TEXTO(trama_nodo_responsable(1), "Brigada Chipre");
}

static void probar_ack(void)
{
    char ack[64];

    /* README publico sec. 9: con la llave de demo ACK|NODE-01|14 da 1dcf7874 */
    VERIFICAR_ENTERO(ack_construir("NODE-01", "14", LLAVE, ack, sizeof ack), 23);
    VERIFICAR_TEXTO(ack, "ACK|NODE-01|14|1dcf7874");
    VERIFICAR_ENTERO(ack_verificar(ack, 1, 14, LLAVE), 1);

    /* el ejemplo del README del gateway (b8905636) NO es el ACK de SEQ 14:
     * con la llave de demo es el de SEQ 70 */
    VERIFICAR_ENTERO(ack_verificar("ACK|NODE-01|14|b8905636", 1, 14, LLAVE), 0);
    VERIFICAR_ENTERO(ack_verificar("ACK|NODE-01|70|b8905636", 1, 70, LLAVE), 1);

    /* el nodo compara exacto (strcmp): mayusculas, otro nodo, otro SEQ o
     * bytes de mas no valen */
    VERIFICAR_ENTERO(ack_verificar("ACK|NODE-01|14|1DCF7874", 1, 14, LLAVE), 0);
    VERIFICAR_ENTERO(ack_verificar("ACK|NODE-01|14|1dcf7874", 2, 14, LLAVE), 0);
    VERIFICAR_ENTERO(ack_verificar("ACK|NODE-01|14|1dcf7874", 1, 15, LLAVE), 0);
    VERIFICAR_ENTERO(ack_verificar("ACK|NODE-01|14|1dcf7874\r\n", 1, 14, LLAVE), 0);
    VERIFICAR_ENTERO(ack_verificar(NULL, 1, 14, LLAVE), 0);

    /* el gateway copia el SEQ tal como llego: con ceros a la izquierda el
     * ACK es valido para el gateway pero el nodo no lo reconoce */
    ack_construir("NODE-01", "014", LLAVE, ack, sizeof ack);
    VERIFICAR_TEXTO(ack, "ACK|NODE-01|014|0bb62b07");
    VERIFICAR_ENTERO(ack_verificar(ack, 1, 14, LLAVE), 0);

    /* errores: -1 y la salida queda igual */
    {
        char intacta[64];
        memset(ack, '#', sizeof ack);
        memcpy(intacta, ack, sizeof ack);
        VERIFICAR_ENTERO(ack_construir("NODE-01", "14", LLAVE, ack, 23), -1);
        VERIFICAR_ENTERO(ack_construir(NULL, "14", LLAVE, ack, sizeof ack), -1);
        VERIFICAR_ENTERO(ack_construir("NODE-01-MUY-LARGO-PARA-EL-BUFFER", "1234567890", LLAVE,
                                       ack, sizeof ack), -1);
        VERIFICAR(memcmp(ack, intacta, sizeof ack) == 0);
    }

    /* ida y vuelta: nodo arma -> gateway valida y confirma -> nodo acepta */
    for (uint32_t seq = 1; seq <= 40; seq += 13) {
        for (unsigned nodo = 1; nodo <= 2; ++nodo) {
            char f[128];
            trama_recibida t;
            trama_datos d = {nodo, seq, 'H', 5.0562, -75.4928, 0, 4000, 0.02f, 0};
            int n = trama_construir(&d, LLAVE, f, sizeof f);
            VERIFICAR_ENTERO(trama_validar(f, (size_t)n, LLAVE, &t), TRAMA_OK);
            ack_construir(trama_campo_texto(&t, TRAMA_CAMPO_DEVICE_ID),
                          trama_campo_texto(&t, TRAMA_CAMPO_SEQ), LLAVE, ack, sizeof ack);
            VERIFICAR_ENTERO(ack_verificar(ack, nodo, seq, LLAVE), 1);
            VERIFICAR_ENTERO(ack_verificar(ack, nodo, seq + 1, LLAVE), 0);
        }
    }
}

int main(void)
{
    probar_construccion();
    probar_validacion_ok();
    probar_rechazos();
    probar_firma_alterada();
    probar_motivos_y_registro();
    probar_ack();
    return PRUEBA_FIN("test_trama");
}
