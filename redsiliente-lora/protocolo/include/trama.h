/* =============================================================================
 *  trama.h - Trama LoRa del nodo, validacion del gateway y ACK (contrato v2.1)
 * -----------------------------------------------------------------------------
 *  Trama del nodo (10 campos ASCII separados por '|'):
 *      DEVICE_ID|SEQ|EVENT_CODE|LAT|LON|GPS_FIX|BATT_MV|ACCEL_G|QTY|HMAC8
 *  HMAC8 = HMAC-SHA256(llave, texto anterior al ultimo '|'), 8 hex minuscula.
 *
 *  ACK del gateway al nodo (solo si la firma de la trama es correcta):
 *      ACK|DEVICE_ID|SEQ|HMAC8      con HMAC8 sobre "ACK|DEVICE_ID|SEQ"
 *
 *  Es una reimplementacion limpia en C del comportamiento observable del
 *  firmware (node_reporter arma y firma; gateway_receiver valida y confirma).
 * ============================================================================= */
#ifndef TRAMA_H
#define TRAMA_H

#include <stddef.h>
#include <stdint.h>

#include "hmac_sha256.h"

#ifdef __cplusplus
extern "C" {
#endif

#define TRAMA_LLAVE_DEMO  "REDSILIENTE_KEY_2026" /* llave de demostracion del proyecto */
#define TRAMA_MAX_CARGA   255  /* payload maximo del SX1276 (FIFO de 256 B) */
#define TRAMA_NUM_CAMPOS  10
#define TRAMA_SEPARADOR   '|'
#define TRAMA_QTY_MAX     99
#define TRAMA_MAX_SEQ_DIG 10   /* el gateway acepta SEQ de 1 a 10 digitos */
#define TRAMA_NUM_NODOS   2    /* nodos registrados en el gateway */
#define ACK_MAX_CUERPO    39   /* "ACK|DEVICE_ID|SEQ" cabe en el buffer de 40 del gateway */

typedef enum {
    TRAMA_CAMPO_DEVICE_ID = 0,
    TRAMA_CAMPO_SEQ,
    TRAMA_CAMPO_EVENT_CODE,
    TRAMA_CAMPO_LAT,
    TRAMA_CAMPO_LON,
    TRAMA_CAMPO_GPS_FIX,
    TRAMA_CAMPO_BATT_MV,
    TRAMA_CAMPO_ACCEL_G,
    TRAMA_CAMPO_QTY,
    TRAMA_CAMPO_HMAC8
} trama_campo;

/* Resultado de validar una trama. Los codigos ERR_CAMPOS..ERR_HMAC8 son las
 * categorias con las que el gateway la RECHAZA (log "# [RECHAZADA] ...") en el
 * mismo orden en que las comprueba. FIRMA_INVALIDA no es un rechazo: el gateway
 * reenvia la trama al PC pero no manda ACK. */
typedef enum {
    TRAMA_OK = 0,           /* valida y firmada: se reenvia y se confirma con ACK */
    TRAMA_FIRMA_INVALIDA,   /* valida pero el HMAC8 no coincide: se reenvia SIN ACK */
    TRAMA_ERR_CAMPOS,       /* "numero de campos != 10" */
    TRAMA_ERR_DEVICE_ID,    /* "DEVICE_ID no registrado" */
    TRAMA_ERR_SEQ,          /* "SEQ no numerico" (vacio, no decimal o > 10 digitos) */
    TRAMA_ERR_EVENT_CODE,   /* "EVENT_CODE fuera de 0..9 y distinto de H" */
    TRAMA_ERR_GPS_FIX,      /* "GPS_FIX distinto de 0/1" */
    TRAMA_ERR_QTY,          /* "QTY fuera de 0..99" (1 o 2 digitos) */
    TRAMA_ERR_HMAC8,        /* "HMAC8 no tiene 8 caracteres" */
    TRAMA_ERR_TAMANO,       /* mas de 255 bytes (no cabe en el FIFO); propio de la libreria */
    TRAMA_ERR_ARGUMENTO     /* puntero nulo o buffer insuficiente */
} trama_resultado;

/* Valores que el nodo pone en una trama (sendFrame de node_reporter). */
typedef struct {
    unsigned nodo;    /* NODE_NUM: 1 -> "NODE-01" */
    uint32_t seq;     /* contador persistente del nodo */
    char     evento;  /* '0'..'9' o 'H' (latido) */
    double   lat;     /* se escribe con %.4f */
    double   lon;     /* se escribe con %.4f */
    int      gps_fix; /* 0 o 1 (el firmware actual siempre manda 0) */
    int      batt_mv; /* %d */
    float    accel_g; /* float como en el firmware, se escribe con %.2f */
    int      qty;     /* se recorta a 0..99 igual que el nodo */
} trama_datos;

/* Trama recibida y validada (estructura del gateway). */
typedef struct {
    char     linea[TRAMA_MAX_CARGA + 1];  /* trama saneada, intacta: es la que se reenvia */
    size_t   largo;                      /* strlen(linea) */
    char     partes[TRAMA_MAX_CARGA + 1]; /* copia con cada '|' cambiado por '\0' */
    uint8_t  inicio[TRAMA_NUM_CAMPOS];   /* desplazamiento de cada campo en 'partes' */
    uint64_t seq;                        /* valor de SEQ (hasta 10 digitos) */
    char     evento;                     /* '0'..'9' o 'H' */
    uint8_t  gps_fix;                    /* 0 o 1 */
    uint8_t  qty;                        /* 0..99 */
    int      firma_ok;                   /* 1 si el HMAC8 coincide (sin distinguir mayusculas) */
} trama_recibida;

/* ---- Registro de nodos del gateway ---------------------------------------- */
int         trama_nodo_indice(const char *device_id);   /* 0..TRAMA_NUM_NODOS-1 o -1 */
int         trama_nodo_registrado(const char *device_id);
const char *trama_nodo_id(int indice);                  /* "NODE-01"... o NULL */
const char *trama_nodo_responsable(int indice);         /* texto del log ONLINE o NULL */

/* ---- Lado nodo -------------------------------------------------------------- */
/* Arma y firma la trama con el mismo formato que el nodo:
 *   "NODE-%02u|%lu|%c|%.4f|%.4f|%d|%d|%.2f|%d|<hmac8>"
 * Devuelve el largo escrito (sin '\0') o -1 si un argumento es invalido (evento
 * distinto de 0..9/H, gps_fix distinto de 0/1) o la trama no cabe en
 * 'capacidad'. Si devuelve -1 no toca 'salida'. */
int trama_construir(const trama_datos *d, const char *llave, char *salida, size_t capacidad);

/* ---- Lado gateway ----------------------------------------------------------- */
/* Saneado del gateway antes de validar: quita '\r', '\n' y '\0' y cambia todo
 * byte no imprimible (fuera de 0x20..0x7E) por '?'. Copia como mucho 255 bytes
 * y termina en '\0'. Devuelve el largo resultante. */
size_t trama_sanear(const void *datos, size_t largo, char salida[TRAMA_MAX_CARGA + 1]);

/* Sanea y valida 'datos' con las reglas del gateway, en su mismo orden.
 * Con TRAMA_OK o TRAMA_FIRMA_INVALIDA llena *salida (la trama se reenvia al PC).
 * Con cualquier otro codigo NO toca *salida. */
trama_resultado trama_validar(const void *datos, size_t largo, const char *llave,
                              trama_recibida *salida);

/* Texto de un campo de una trama validada (terminado en '\0'). */
const char *trama_campo_texto(const trama_recibida *t, trama_campo campo);

/* Motivo tal como lo escribe el gateway en "# [RECHAZADA] <motivo> ...". */
const char *trama_motivo(trama_resultado r);

/* 1 si el gateway reenvia la trama al PC con ese resultado (OK o FIRMA_INVALIDA). */
int trama_se_reenvia(trama_resultado r);

/* ---- ACK -------------------------------------------------------------------- */
/* ACK como lo arma el gateway: "ACK|<device_id>|<seq tal cual llego>|<hmac8>".
 * Devuelve el largo o -1 (argumento nulo, cuerpo de mas de 39 caracteres o no
 * cabe en 'capacidad'); con -1 no toca 'salida'. */
int ack_construir(const char *device_id, const char *seq, const char *llave,
                  char *salida, size_t capacidad);

/* Comprobacion del nodo: 1 si 'recibido' es EXACTAMENTE
 * "ACK|NODE-%02u|%lu|<hmac8 minuscula>" para (nodo, seq); 0 si no. */
int ack_verificar(const char *recibido, unsigned nodo, uint32_t seq, const char *llave);

#ifdef __cplusplus
}
#endif

#endif /* TRAMA_H */
