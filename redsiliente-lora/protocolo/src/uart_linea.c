/* =============================================================================
 *  uart_linea.c - Lineas del enlace serie gateway -> PC (115200 8N1, "\r\n")
 * -----------------------------------------------------------------------------
 *  Lado gateway: formato de las lineas y emulacion de MessageProcessor::process
 *  (estado de nodos, SEQ duplicado/perdido, ACK, avisos "# ...").
 *  Lado PC: armado de lineas como readline() de pyserial y clasificacion con
 *  los mismos pasos que backend/app/lora/revision.py (strip(), la expresion
 *  NODE-\d+(?:\|[^|\s]*){10}, int() y float() de Python, firma, reglas).
 * ============================================================================= */
#include "uart_linea.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* =============================================================================
 *  Lado gateway
 * ============================================================================= */

/* Serial.print(valor, 0) del core Arduino (Print::printFloat con 0 decimales):
 * suma 0,5 al valor absoluto y trunca. */
static void float_arduino_0(double v, char *salida, size_t capacidad)
{
    if (isnan(v)) {
        snprintf(salida, capacidad, "nan");
    } else if (isinf(v)) {
        snprintf(salida, capacidad, "inf");
    } else if (v > 4294967040.0 || v < -4294967040.0) {
        snprintf(salida, capacidad, "ovf");
    } else {
        const char *signo = "";
        if (v < 0.0) {
            signo = "-";
            v = -v;
        }
        v += 0.5;
        snprintf(salida, capacidad, "%s%lu", signo, (unsigned long)(uint32_t)v);
    }
}

int uart_formatear_datos(const trama_recibida *t, float rssi_dbm, char *salida, size_t capacidad)
{
    char tmp[UART_MAX_DATOS];
    if (t == NULL || salida == NULL) return -1;
    const int16_t rssi = (int16_t)lroundf(rssi_dbm); /* el gateway: int16_t(lroundf(rssi)) */
    int n = snprintf(tmp, sizeof tmp, "%s%c%d" UART_FIN_LINEA, t->linea, TRAMA_SEPARADOR, (int)rssi);
    if (n < 0 || (size_t)n >= sizeof tmp || (size_t)n + 1 > capacidad) return -1;
    memcpy(salida, tmp, (size_t)n + 1);
    return n;
}

int uart_formatear_rechazo(trama_resultado r, float rssi_dbm, const char *crudo,
                           char *salida, size_t capacidad)
{
    char rssi[16];
    if (crudo == NULL || salida == NULL) return -1;
    float_arduino_0((double)rssi_dbm, rssi, sizeof rssi);
    size_t n = strlen("# [RECHAZADA] ") + strlen(trama_motivo(r)) + strlen(" rssi=") + strlen(rssi) +
               strlen(" raw=") + strlen(crudo) + strlen(UART_FIN_LINEA);
    if (n + 1 > capacidad) return -1;
    snprintf(salida, capacidad, "# [RECHAZADA] %s rssi=%s raw=%s" UART_FIN_LINEA, trama_motivo(r), rssi, crudo);
    return (int)n;
}

void uart_gateway_iniciar(uart_gateway *gw, int con_log, int con_ack)
{
    memset(gw, 0, sizeof *gw);
    for (int i = 0; i < TRAMA_NUM_NODOS; ++i) gw->nodo[i].ultimo_seq = -1;
    gw->con_log = con_log != 0;
    gw->con_ack = con_ack != 0;
}

/* Texto que se va llenando; la capacidad ya se comprobo (UART_MAX_SALIDA). */
typedef struct {
    char  *p;
    size_t capacidad;
    size_t n;
} acumulador;

static void agregar(acumulador *a, const char *s)
{
    size_t l = strlen(s);
    if (a->n + l + 1 > a->capacidad) return;
    memcpy(a->p + a->n, s, l + 1);
    a->n += l;
}

trama_resultado uart_gateway_procesar(uart_gateway *gw, const void *datos, size_t largo,
                                      float rssi_dbm, const char *llave,
                                      char *salida, size_t capacidad,
                                      char *ack, size_t capacidad_ack)
{
    trama_recibida t;
    char linea[UART_MAX_SALIDA];

    if (gw == NULL || datos == NULL || llave == NULL || salida == NULL || ack == NULL ||
        capacidad < UART_MAX_SALIDA || capacidad_ack < UART_MAX_ACK) {
        return TRAMA_ERR_ARGUMENTO;
    }
    /* el receptor nunca entrega mas de 255 bytes (lee como mucho MAX_PAYLOAD) */
    if (largo > TRAMA_MAX_CARGA) largo = TRAMA_MAX_CARGA;

    acumulador out = {salida, capacidad, 0};
    salida[0] = '\0';
    ack[0] = '\0';

    const trama_resultado r = trama_validar(datos, largo, llave, &t);
    if (!trama_se_reenvia(r)) {
        gw->rechazadas++;
        if (gw->con_log) {
            char crudo[TRAMA_MAX_CARGA + 1];
            trama_sanear(datos, largo, crudo);
            uart_formatear_rechazo(r, rssi_dbm, crudo, linea, sizeof linea);
            agregar(&out, linea);
        }
        return r;
    }

    const char *id = trama_campo_texto(&t, TRAMA_CAMPO_DEVICE_ID);
    const char *seq_txt = trama_campo_texto(&t, TRAMA_CAMPO_SEQ);
    const int indice = trama_nodo_indice(id); /* registrado: ya lo valido trama_validar */
    uart_nodo_estado *nodo = &gw->nodo[indice];

    if (gw->con_log && !nodo->online) {
        snprintf(linea, sizeof linea, "# [NODO] %s (%s) ONLINE" UART_FIN_LINEA, id,
                 trama_nodo_responsable(indice));
        agregar(&out, linea);
    }
    nodo->online = 1;
    nodo->rx++;
    nodo->ultimo_rssi = (int16_t)lroundf(rssi_dbm);

    /* SEQ como int32 (strtol con long de 32 bits en el STM32: satura en 2^31-1) */
    const int32_t seq = t.seq > 2147483647u ? 2147483647 : (int32_t)t.seq;
    if (nodo->ultimo_seq >= 0) {
        if (seq == nodo->ultimo_seq) {
            nodo->duplicadas++;
        } else if (seq > nodo->ultimo_seq) {
            nodo->perdidas += (uint32_t)(seq - nodo->ultimo_seq - 1);
        } else if (gw->con_log) {
            snprintf(linea, sizeof linea, "# [NODO] %s SEQ reiniciado" UART_FIN_LINEA, id);
            agregar(&out, linea);
        }
    }
    nodo->ultimo_seq = seq;

    /* reenvio al PC: trama saneada + "|RSSI" */
    uart_formatear_datos(&t, rssi_dbm, linea, sizeof linea);
    agregar(&out, linea);

    /* ACK solo con firma correcta; con firma mala, aviso y sin ACK */
    if (t.firma_ok) {
        if (gw->con_ack) {
            ack_construir(id, seq_txt, llave, ack, capacidad_ack);
            gw->acks++;
            if (gw->con_log) {
                snprintf(linea, sizeof linea, "# [ACK] %s enviado" UART_FIN_LINEA, ack);
                agregar(&out, linea);
            }
        }
    } else {
        gw->firma_mala++;
        if (gw->con_log) {
            snprintf(linea, sizeof linea, "# [FIRMA] %s SEQ %s: HMAC8 invalido, sin ACK" UART_FIN_LINEA,
                     id, seq_txt);
            agregar(&out, linea);
        }
    }
    return r;
}

/* =============================================================================
 *  Lado PC: armado de lineas
 * ============================================================================= */

void uart_lector_iniciar(uart_lector *l) { memset(l, 0, sizeof *l); }

int uart_lector_agregar(uart_lector *l, unsigned char byte,
                        const char **linea, size_t *largo, int *desbordada)
{
    if (l->lista) { /* la linea anterior ya se entrego: empezar otra */
        l->n = 0;
        l->desbordada = 0;
        l->lista = 0;
    }
    if (byte == '\n') {
        l->buf[l->n] = '\0';
        l->lista = 1;
        if (linea != NULL) *linea = l->buf;
        if (largo != NULL) *largo = l->n;
        if (desbordada != NULL) *desbordada = l->desbordada;
        return 1;
    }
    if (l->n < UART_MAX_LECTOR - 1) {
        l->buf[l->n++] = (char)byte;
    } else {
        l->desbordada = 1;
    }
    return 0;
}

/* =============================================================================
 *  Lado PC: clasificacion
 * ============================================================================= */

#define MAX_LINEA_PC (2 * UART_MAX_LECTOR) /* lineas mas largas se descartan */

/* Espacio en blanco de Python (str.strip() y \s) dentro de ASCII. */
static int espacio_python(unsigned char c)
{
    return c == ' ' || (c >= '\t' && c <= '\r') || (c >= 0x1c && c <= 0x1f);
}

static int es_digito(unsigned char c) { return c >= '0' && c <= '9'; }

typedef struct {
    const char *p;
    size_t      n;
} campo_pc;

/* Primer acierto (el mas a la izquierda) de NODE-\d+(?:\|[^|\s]*){10}.
 * Desde cada inicio el acierto es unico: cada campo llega hasta el siguiente
 * '|' o espacio. Devuelve el fin del acierto o 0 si no hay. */
static size_t buscar_trama(const char *s, size_t n, campo_pc campos[11])
{
    for (size_t p = 0; p + 5 <= n; ++p) {
        if (memcmp(s + p, "NODE-", 5) != 0) continue;
        size_t q = p + 5;
        if (q >= n || !es_digito((unsigned char)s[q])) continue;
        while (q < n && es_digito((unsigned char)s[q])) q++;
        campos[0].p = s + p;
        campos[0].n = q - p;
        int ok = 1;
        for (int k = 1; k <= 10; ++k) {
            if (q >= n || s[q] != '|') {
                ok = 0;
                break;
            }
            size_t desde = ++q;
            while (q < n && s[q] != '|' && !espacio_python((unsigned char)s[q])) q++;
            campos[k].p = s + desde;
            campos[k].n = q - desde;
        }
        if (ok) return q;
    }
    return 0;
}

/* int() de Python en base 10: [signo] digito (["_"] digito)*.
 * El valor satura en +-INT64_MAX (solo importa para comparar rangos). */
static int int_python(campo_pc c, int64_t *valor)
{
    size_t i = 0;
    int negativo = 0;
    if (i < c.n && (c.p[i] == '+' || c.p[i] == '-')) negativo = c.p[i++] == '-';
    if (i >= c.n || !es_digito((unsigned char)c.p[i])) return 0;
    int64_t v = 0;
    while (i < c.n) {
        unsigned char ch = (unsigned char)c.p[i];
        if (es_digito(ch)) {
            int d = ch - '0';
            v = (v > (INT64_MAX - d) / 10) ? INT64_MAX : v * 10 + d;
            i++;
        } else if (ch == '_' && i + 1 < c.n && es_digito((unsigned char)c.p[i + 1])) {
            i++; /* '_' solo entre dos digitos */
        } else {
            return 0;
        }
    }
    *valor = negativo ? -v : v;
    return 1;
}

/* digito (["_"] digito)* desde 'i'; devuelve cuantos caracteres consume. */
static size_t parte_digitos(campo_pc c, size_t i)
{
    size_t j = i;
    if (j >= c.n || !es_digito((unsigned char)c.p[j])) return 0;
    j++;
    while (j < c.n) {
        if (es_digito((unsigned char)c.p[j])) {
            j++;
        } else if (c.p[j] == '_' && j + 1 < c.n && es_digito((unsigned char)c.p[j + 1])) {
            j += 2;
        } else {
            break;
        }
    }
    return j - i;
}

static int igual_sin_mayusculas(const char *a, size_t n, const char *b)
{
    if (strlen(b) != n) return 0;
    for (size_t i = 0; i < n; ++i) {
        char x = a[i];
        if (x >= 'A' && x <= 'Z') x = (char)(x - 'A' + 'a');
        if (x != b[i]) return 0;
    }
    return 1;
}

/* float() de Python: [signo] (numero [exponente] | inf | infinity | nan),
 * numero = [digitos] "." digitos | digitos ["."], con '_' entre digitos. */
static int float_python(campo_pc c, double *valor)
{
    size_t i = 0;
    int negativo = 0;
    if (i < c.n && (c.p[i] == '+' || c.p[i] == '-')) negativo = c.p[i++] == '-';
    const char *resto = c.p + i;
    const size_t nr = c.n - i;
    if (igual_sin_mayusculas(resto, nr, "inf") || igual_sin_mayusculas(resto, nr, "infinity")) {
        *valor = negativo ? -HUGE_VAL : HUGE_VAL;
        return 1;
    }
    if (igual_sin_mayusculas(resto, nr, "nan")) {
        *valor = NAN;
        return 1;
    }
    size_t entera = parte_digitos(c, i);
    i += entera;
    size_t fraccion = 0;
    if (i < c.n && c.p[i] == '.') {
        i++;
        fraccion = parte_digitos(c, i);
        i += fraccion;
    }
    if (entera == 0 && fraccion == 0) return 0;
    if (i < c.n && (c.p[i] == 'e' || c.p[i] == 'E')) {
        i++;
        if (i < c.n && (c.p[i] == '+' || c.p[i] == '-')) i++;
        size_t exponente = parte_digitos(c, i);
        if (exponente == 0) return 0;
        i += exponente;
    }
    if (i != c.n) return 0;

    /* valor: el mismo texto sin '_' convertido con strtod */
    char tmp[MAX_LINEA_PC];
    size_t k = 0;
    for (size_t j = 0; j < c.n && k < sizeof tmp - 1; ++j) {
        if (c.p[j] != '_') tmp[k++] = c.p[j];
    }
    tmp[k] = '\0';
    *valor = strtod(tmp, NULL);
    return 1;
}

static int campo_es(campo_pc c, const char *texto)
{
    return strlen(texto) == c.n && memcmp(c.p, texto, c.n) == 0;
}

uart_clase uart_clasificar(const void *linea, size_t largo, const char *llave, uart_info *info)
{
    char s[MAX_LINEA_PC];
    size_t n = 0;
    const unsigned char *p = (const unsigned char *)linea;

    if (linea == NULL) largo = 0;
    /* decode("ascii", errors="ignore"): se pierden los bytes >= 0x80 */
    for (size_t i = 0; i < largo; ++i) {
        if (p[i] >= 0x80) continue;
        if (n >= sizeof s) return UART_NO_TRAMA; /* limite de esta implementacion */
        s[n++] = (char)p[i];
    }
    /* strip() */
    size_t a = 0, b = n;
    while (a < b && espacio_python((unsigned char)s[a])) a++;
    while (b > a && espacio_python((unsigned char)s[b - 1])) b--;
    if (a == b) return UART_VACIA;
    if (s[a] == '#') return UART_DIAGNOSTICO;

    /* exactamente 11 campos al final de la linea (se tolera basura delante) */
    campo_pc f[11];
    const size_t fin = buscar_trama(s + a, b - a, f);
    if (fin == 0 || fin != b - a) return UART_NO_TRAMA;

    uart_info r;
    memset(&r, 0, sizeof r);
    {
        size_t k = f[0].n < UART_MAX_ID - 1 ? f[0].n : UART_MAX_ID - 1;
        memcpy(r.device_id, f[0].p, k);
        r.device_id[k] = '\0';
    }
    uart_clase clase;
    int64_t codigo = -1;
    if (f[0].n >= UART_MAX_ID || !trama_nodo_registrado(r.device_id)) {
        clase = UART_NODO_NO_REGISTRADO;
        goto listo;
    }

    /* campos legibles (int() / float()) y rangos */
    {
        int ok = int_python(f[1], &r.seq) && float_python(f[3], &r.lat) && float_python(f[4], &r.lon) &&
                 int_python(f[6], &r.batt_mv) && int_python(f[8], &r.qty) && int_python(f[10], &r.rssi_dbm) &&
                 float_python(f[7], &r.accel_g);
        if (ok) {
            if (campo_es(f[2], "H")) {
                r.evento = 'H';
            } else if (int_python(f[2], &codigo) && codigo >= 0 && codigo <= 9) {
                r.evento = (char)('0' + codigo);
            } else {
                ok = 0;
            }
        }
        if (!ok || r.qty < 0 || r.qty > TRAMA_QTY_MAX || r.seq < 0) {
            clase = UART_CAMPOS_ILEGIBLES;
            goto listo;
        }
    }

    /* firma: HMAC8 de los 9 primeros campos contra el HMAC8 en minuscula */
    {
        char calc[HMAC8_LARGO + 1];
        const size_t largo_cuerpo = (size_t)(f[9].p - 1 - f[0].p);
        hmac8_hex(llave, strlen(llave), f[0].p, largo_cuerpo, calc);
        r.firma_ok = igual_sin_mayusculas(f[9].p, f[9].n, calc);
        if (!r.firma_ok) {
            clase = UART_FIRMA_INVALIDA;
            goto listo;
        }
    }

    if (r.evento == 'H') {
        clase = UART_LATIDO;
    } else if (r.evento == '0') {
        clase = UART_TODO_BIEN;
    } else if (r.evento == '6' && strcmp(r.device_id, "NODE-01") == 0) { /* NODE-01 = lider */
        clase = UART_LIDER_DESAPARECIDOS;
    } else if (!(r.lat >= -90.0 && r.lat <= 90.0) || !(r.lon >= -180.0 && r.lon <= 180.0)) {
        clase = UART_COORDENADA_INVALIDA;
    } else {
        clase = UART_REPORTE;
    }

listo:
    if (info != NULL) memcpy(info, &r, sizeof r);
    return clase;
}

const char *uart_estado_backend(uart_clase c)
{
    switch (c) {
    case UART_VACIA:
    case UART_DIAGNOSTICO:
    case UART_NO_TRAMA:            return "DESCARTADA";
    case UART_NODO_NO_REGISTRADO:
    case UART_CAMPOS_ILEGIBLES:
    case UART_FIRMA_INVALIDA:
    case UART_LIDER_DESAPARECIDOS:
    case UART_COORDENADA_INVALIDA: return "RECHAZADA";
    case UART_LATIDO:              return "LATIDO";
    case UART_TODO_BIEN:           return "IGNORADA";
    case UART_REPORTE:             return "ACEPTADA";
    }
    return "?";
}

const char *uart_clase_nombre(uart_clase c)
{
    switch (c) {
    case UART_VACIA:               return "VACIA";
    case UART_DIAGNOSTICO:         return "DIAGNOSTICO";
    case UART_NO_TRAMA:            return "NO_TRAMA";
    case UART_NODO_NO_REGISTRADO:  return "NODO_NO_REGISTRADO";
    case UART_CAMPOS_ILEGIBLES:    return "CAMPOS_ILEGIBLES";
    case UART_FIRMA_INVALIDA:      return "FIRMA_INVALIDA";
    case UART_LATIDO:              return "LATIDO";
    case UART_TODO_BIEN:           return "TODO_BIEN";
    case UART_LIDER_DESAPARECIDOS: return "LIDER_DESAPARECIDOS";
    case UART_COORDENADA_INVALIDA: return "COORDENADA_INVALIDA";
    case UART_REPORTE:             return "REPORTE";
    }
    return "?";
}
