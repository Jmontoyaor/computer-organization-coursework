/* =============================================================================
 *  trama.c - Trama del nodo, validacion del gateway y ACK (contrato v2.1)
 * ============================================================================= */
#include "trama.h"

#include <stdio.h>
#include <string.h>

/* Nodos registrados en el gateway y el texto que muestra el log "ONLINE". */
static const struct {
    const char *id;
    const char *responsable;
} NODOS[TRAMA_NUM_NODOS] = {
    {"NODE-01", "Lider Palogrande"},
    {"NODE-02", "Brigada Chipre"},
};

int trama_nodo_indice(const char *device_id)
{
    if (device_id == NULL) return -1;
    for (int i = 0; i < TRAMA_NUM_NODOS; ++i) {
        if (strcmp(NODOS[i].id, device_id) == 0) return i;
    }
    return -1;
}

int trama_nodo_registrado(const char *device_id) { return trama_nodo_indice(device_id) >= 0; }

const char *trama_nodo_id(int indice)
{
    return (indice >= 0 && indice < TRAMA_NUM_NODOS) ? NODOS[indice].id : NULL;
}

const char *trama_nodo_responsable(int indice)
{
    return (indice >= 0 && indice < TRAMA_NUM_NODOS) ? NODOS[indice].responsable : NULL;
}

/* ---- Lado nodo ---------------------------------------------------------------- */

int trama_construir(const trama_datos *d, const char *llave, char *salida, size_t capacidad)
{
    char cuerpo[TRAMA_MAX_CARGA + 1];
    char h8[HMAC8_LARGO + 1];

    if (d == NULL || llave == NULL || salida == NULL) return -1;
    if (!((d->evento >= '0' && d->evento <= '9') || d->evento == 'H')) return -1;
    if (d->gps_fix != 0 && d->gps_fix != 1) return -1;

    /* el nodo recorta QTY a 0..99 antes de armar la trama */
    int qty = d->qty < 0 ? 0 : (d->qty > TRAMA_QTY_MAX ? TRAMA_QTY_MAX : d->qty);

    /* Mismo formato campo a campo que el nodo; ACCEL_G es un float que printf
     * promueve a double, por eso 0.02f se escribe "0.02". */
    int n = snprintf(cuerpo, sizeof cuerpo, "NODE-%02u|%lu|%c|%.4f|%.4f|%d|%d|%.2f|%d",
                     d->nodo, (unsigned long)d->seq, d->evento, d->lat, d->lon,
                     d->gps_fix, d->batt_mv, (double)d->accel_g, qty);
    if (n < 0 || (size_t)n >= sizeof cuerpo) return -1;

    /* HMAC8 sobre todo lo anterior al ultimo '|' (incluye QTY) */
    size_t total = (size_t)n + 1 + HMAC8_LARGO;
    if (total > TRAMA_MAX_CARGA || total + 1 > capacidad) return -1;
    hmac8_hex(llave, strlen(llave), cuerpo, (size_t)n, h8);

    memcpy(salida, cuerpo, (size_t)n);
    salida[n] = TRAMA_SEPARADOR;
    memcpy(salida + n + 1, h8, HMAC8_LARGO + 1);
    return (int)total;
}

/* ---- Lado gateway -------------------------------------------------------------- */

size_t trama_sanear(const void *datos, size_t largo, char salida[TRAMA_MAX_CARGA + 1])
{
    const unsigned char *p = (const unsigned char *)datos;
    size_t n = 0;
    for (size_t i = 0; i < largo && n < TRAMA_MAX_CARGA; ++i) {
        unsigned char c = p[i];
        if (c == '\r' || c == '\n' || c == '\0') continue;
        salida[n++] = (c >= 0x20 && c < 0x7F) ? (char)c : '?';
    }
    salida[n] = '\0';
    return n;
}

/* Entero decimal sin signo de 1..max_digitos digitos (regla del gateway). */
static int es_entero_sin_signo(const char *s, size_t max_digitos)
{
    size_t n = strlen(s);
    if (n == 0 || n > max_digitos) return 0;
    for (size_t i = 0; i < n; ++i) {
        if (s[i] < '0' || s[i] > '9') return 0;
    }
    return 1;
}

static uint64_t a_entero(const char *s)
{
    uint64_t v = 0;
    for (; *s; ++s) v = v * 10u + (uint64_t)(*s - '0');
    return v;
}

static char minuscula(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c; }

/* Comparacion sin distinguir mayusculas (como strcasecmp del gateway). */
static int iguales_sin_mayusculas(const char *a, const char *b)
{
    for (; *a && *b; ++a, ++b) {
        if (minuscula(*a) != minuscula(*b)) return 0;
    }
    return *a == *b;
}

/* Parte 'texto' in situ por '|'. Exige exactamente TRAMA_NUM_CAMPOS campos. */
static int partir(char *texto, uint8_t inicio[TRAMA_NUM_CAMPOS])
{
    size_t cuenta = 0, desde = 0;
    for (size_t i = 0;; ++i) {
        char c = texto[i];
        if (c != TRAMA_SEPARADOR && c != '\0') continue;
        if (cuenta >= TRAMA_NUM_CAMPOS) return 0; /* sobran campos */
        texto[i] = '\0';
        inicio[cuenta++] = (uint8_t)desde;
        if (c == '\0') break;
        desde = i + 1;
    }
    return cuenta == TRAMA_NUM_CAMPOS;
}

const char *trama_campo_texto(const trama_recibida *t, trama_campo campo)
{
    int i = (int)campo;
    if (t == NULL || i < 0 || i >= TRAMA_NUM_CAMPOS) return NULL;
    return t->partes + t->inicio[i];
}

trama_resultado trama_validar(const void *datos, size_t largo, const char *llave,
                              trama_recibida *salida)
{
    trama_recibida t;

    if (datos == NULL || llave == NULL || salida == NULL) return TRAMA_ERR_ARGUMENTO;
    if (largo > TRAMA_MAX_CARGA) return TRAMA_ERR_TAMANO;

    /* 1) copia saneada; 'linea' queda intacta y 'partes' se tokeniza */
    memset(&t, 0, sizeof t);
    t.largo = trama_sanear(datos, largo, t.linea);
    memcpy(t.partes, t.linea, t.largo + 1);

    /* 2) exactamente 10 campos */
    if (!partir(t.partes, t.inicio)) return TRAMA_ERR_CAMPOS;

    /* 3) reglas estructurales, en el orden del gateway */
    const char *id = trama_campo_texto(&t, TRAMA_CAMPO_DEVICE_ID);
    const char *seq = trama_campo_texto(&t, TRAMA_CAMPO_SEQ);
    const char *ev = trama_campo_texto(&t, TRAMA_CAMPO_EVENT_CODE);
    const char *gps = trama_campo_texto(&t, TRAMA_CAMPO_GPS_FIX);
    const char *qty = trama_campo_texto(&t, TRAMA_CAMPO_QTY);
    const char *h8 = trama_campo_texto(&t, TRAMA_CAMPO_HMAC8);

    if (trama_nodo_indice(id) < 0) return TRAMA_ERR_DEVICE_ID;
    if (!es_entero_sin_signo(seq, TRAMA_MAX_SEQ_DIG)) return TRAMA_ERR_SEQ;
    const int latido = strcmp(ev, "H") == 0;
    if (!latido && !es_entero_sin_signo(ev, 1)) return TRAMA_ERR_EVENT_CODE; /* un digito: 0..9 */
    if (strcmp(gps, "0") != 0 && strcmp(gps, "1") != 0) return TRAMA_ERR_GPS_FIX;
    if (!es_entero_sin_signo(qty, 2) || a_entero(qty) > TRAMA_QTY_MAX) return TRAMA_ERR_QTY;
    if (strlen(h8) != HMAC8_LARGO) return TRAMA_ERR_HMAC8;

    t.seq = a_entero(seq);
    t.evento = latido ? 'H' : ev[0];
    t.gps_fix = (uint8_t)(gps[0] - '0');
    t.qty = (uint8_t)a_entero(qty);

    /* 4) firma: HMAC8 del texto anterior al ultimo '|' de la linea saneada */
    {
        const char *ultimo = strrchr(t.linea, TRAMA_SEPARADOR);
        char calc[HMAC8_LARGO + 1];
        hmac8_hex(llave, strlen(llave), t.linea, (size_t)(ultimo - t.linea), calc);
        t.firma_ok = iguales_sin_mayusculas(calc, ultimo + 1);
    }

    memcpy(salida, &t, sizeof t);
    return t.firma_ok ? TRAMA_OK : TRAMA_FIRMA_INVALIDA;
}

const char *trama_motivo(trama_resultado r)
{
    switch (r) {
    case TRAMA_OK:             return "trama valida";
    case TRAMA_FIRMA_INVALIDA: return "HMAC8 invalido, sin ACK";
    case TRAMA_ERR_CAMPOS:     return "numero de campos != 10";
    case TRAMA_ERR_DEVICE_ID:  return "DEVICE_ID no registrado";
    case TRAMA_ERR_SEQ:        return "SEQ no numerico";
    case TRAMA_ERR_EVENT_CODE: return "EVENT_CODE fuera de 0..9 y distinto de H";
    case TRAMA_ERR_GPS_FIX:    return "GPS_FIX distinto de 0/1";
    case TRAMA_ERR_QTY:        return "QTY fuera de 0..99";
    case TRAMA_ERR_HMAC8:      return "HMAC8 no tiene 8 caracteres";
    case TRAMA_ERR_TAMANO:     return "carga de mas de 255 bytes";
    case TRAMA_ERR_ARGUMENTO:  return "argumento invalido";
    }
    return "resultado desconocido";
}

int trama_se_reenvia(trama_resultado r) { return r == TRAMA_OK || r == TRAMA_FIRMA_INVALIDA; }

/* ---- ACK ------------------------------------------------------------------------ */

int ack_construir(const char *device_id, const char *seq, const char *llave,
                  char *salida, size_t capacidad)
{
    char cuerpo[ACK_MAX_CUERPO + 1];
    char h8[HMAC8_LARGO + 1];

    if (device_id == NULL || seq == NULL || llave == NULL || salida == NULL) return -1;
    const size_t largo_id = strlen(device_id), largo_seq = strlen(seq);
    if (largo_id > ACK_MAX_CUERPO || largo_seq > ACK_MAX_CUERPO) return -1;
    const size_t largo = 4 + largo_id + 1 + largo_seq; /* "ACK|" id "|" seq */
    if (largo > ACK_MAX_CUERPO) return -1;
    size_t total = largo + 1 + HMAC8_LARGO;
    if (total + 1 > capacidad) return -1;

    memcpy(cuerpo, "ACK|", 4);
    memcpy(cuerpo + 4, device_id, largo_id);
    cuerpo[4 + largo_id] = TRAMA_SEPARADOR;
    memcpy(cuerpo + 5 + largo_id, seq, largo_seq);
    cuerpo[largo] = '\0';
    hmac8_hex(llave, strlen(llave), cuerpo, largo, h8);
    memcpy(salida, cuerpo, largo);
    salida[largo] = TRAMA_SEPARADOR;
    memcpy(salida + largo + 1, h8, HMAC8_LARGO + 1);
    return (int)total;
}

int ack_verificar(const char *recibido, unsigned nodo, uint32_t seq, const char *llave)
{
    char cuerpo[32];
    char h8[HMAC8_LARGO + 1];

    if (recibido == NULL || llave == NULL) return 0;
    int n = snprintf(cuerpo, sizeof cuerpo, "ACK|NODE-%02u|%lu", nodo, (unsigned long)seq);
    if (n < 0 || (size_t)n >= sizeof cuerpo) return 0;
    hmac8_hex(llave, strlen(llave), cuerpo, (size_t)n, h8);

    /* comparacion exacta (strcmp en el nodo): "<cuerpo>|<hmac8>" y nada mas */
    return strncmp(recibido, cuerpo, (size_t)n) == 0 && recibido[n] == TRAMA_SEPARADOR &&
           strcmp(recibido + n + 1, h8) == 0;
}
