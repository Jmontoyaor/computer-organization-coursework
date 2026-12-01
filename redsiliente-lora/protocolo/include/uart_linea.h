/* =============================================================================
 *  uart_linea.h - Enlace serie gateway -> PC (LPUART1 -> VCP del ST-LINK)
 * -----------------------------------------------------------------------------
 *  115200 baudios, 8N1. Una linea por mensaje, terminada en "\r\n"
 *  (Serial.println del core STM32duino):
 *    - datos:       <trama saneada>|<RSSI entero>\r\n   (11 campos)
 *    - diagnostico: "# [...] ..."\r\n                   (el PC la ignora)
 *
 *  Lado gateway: formatea las lineas y emula MessageProcessor::process.
 *  Lado PC: arma lineas desde los bytes del puerto (como readline de pyserial)
 *  y las clasifica en el mismo orden que backend/app/lora/revision.py.
 * ============================================================================= */
#ifndef UART_LINEA_H
#define UART_LINEA_H

#include <stddef.h>
#include <stdint.h>

#include "trama.h"

#ifdef __cplusplus
extern "C" {
#endif

#define UART_BAUDIOS    115200
#define UART_FIN_LINEA  "\r\n"
/* trama (255) + '|' + RSSI int16 (hasta 6) + "\r\n" + '\0' */
#define UART_MAX_DATOS  (TRAMA_MAX_CARGA + 1 + 6 + 2 + 1)
/* todas las lineas que el gateway puede escribir por un paquete */
#define UART_MAX_SALIDA 640
#define UART_MAX_ACK    64
#define UART_MAX_LECTOR 512  /* linea mas larga que arma el lector */
#define UART_MAX_ID     24

/* ---- Lado gateway ----------------------------------------------------------- */

/* "<linea>|<lroundf(rssi)>\r\n". Devuelve el largo o -1 si no cabe. */
int uart_formatear_datos(const trama_recibida *t, float rssi_dbm, char *salida, size_t capacidad);

/* "# [RECHAZADA] <motivo> rssi=<rssi sin decimales> raw=<crudo>\r\n" */
int uart_formatear_rechazo(trama_resultado r, float rssi_dbm, const char *crudo,
                           char *salida, size_t capacidad);

typedef struct {
    int      online;
    int32_t  ultimo_seq;   /* -1 = sin tramas todavia */
    uint32_t rx;
    uint32_t perdidas;     /* huecos de SEQ */
    uint32_t duplicadas;   /* SEQ repetido (reintento del nodo) */
    int16_t  ultimo_rssi;
} uart_nodo_estado;

typedef struct {
    uart_nodo_estado nodo[TRAMA_NUM_NODOS];
    uint32_t rechazadas;
    uint32_t firma_mala;
    uint32_t acks;
    int      con_log;  /* GATEWAY_LOG: lineas "# ..." */
    int      con_ack;  /* GATEWAY_SEND_ACK */
} uart_gateway;

void uart_gateway_iniciar(uart_gateway *gw, int con_log, int con_ack);

/* Procesa un paquete recibido por radio igual que el gateway: recorta a 255
 * bytes (como lora_receiver), sanea, valida, actualiza el estado del nodo y
 * escribe en 'salida' TODAS las lineas que el gateway manda al PC por ese
 * paquete. Si corresponde ACK lo deja en 'ack' (si no, ack[0] = '\0').
 * 'capacidad' >= UART_MAX_SALIDA y 'capacidad_ack' >= UART_MAX_ACK; si no,
 * devuelve TRAMA_ERR_ARGUMENTO sin tocar nada. */
trama_resultado uart_gateway_procesar(uart_gateway *gw, const void *datos, size_t largo,
                                      float rssi_dbm, const char *llave,
                                      char *salida, size_t capacidad,
                                      char *ack, size_t capacidad_ack);

/* ---- Lado PC: armado de lineas ---------------------------------------------- */
typedef struct {
    char   buf[UART_MAX_LECTOR];
    size_t n;
    int    desbordada; /* la linea supero UART_MAX_LECTOR - 1 bytes y se recorto */
    int    lista;      /* la ultima llamada entrego una linea */
} uart_lector;

void uart_lector_iniciar(uart_lector *l);

/* Agrega un byte. Devuelve 1 cuando llega '\n' y entrega la linea (sin el '\n',
 * terminada en '\0'); el puntero vale hasta la siguiente llamada. */
int uart_lector_agregar(uart_lector *l, unsigned char byte,
                        const char **linea, size_t *largo, int *desbordada);

/* ---- Lado PC: clasificacion (orden de revision.revisar_linea) --------------- */
typedef enum {
    UART_VACIA = 0,            /* DESCARTADA: vacia o solo espacios */
    UART_DIAGNOSTICO,          /* DESCARTADA: empieza por '#' */
    UART_NO_TRAMA,             /* DESCARTADA: basura o no son 11 campos */
    UART_NODO_NO_REGISTRADO,   /* RECHAZADA */
    UART_CAMPOS_ILEGIBLES,     /* RECHAZADA: numeros ilegibles o fuera de rango */
    UART_FIRMA_INVALIDA,       /* RECHAZADA: HMAC8 no coincide */
    UART_LATIDO,               /* LATIDO: EVENT_CODE 'H' */
    UART_TODO_BIEN,            /* IGNORADA: EVENT_CODE 0 */
    UART_LIDER_DESAPARECIDOS,  /* RECHAZADA: el lider reporta 6 */
    UART_COORDENADA_INVALIDA,  /* RECHAZADA al guardar: LAT fuera de -90..90 o LON de -180..180 */
    UART_REPORTE               /* ACEPTADA (o DUPLICADA si la base ya tiene ese SEQ) */
} uart_clase;

typedef struct {
    char    device_id[UART_MAX_ID]; /* "NODE-xx" (recortado si es mas largo) */
    int64_t seq;
    int64_t batt_mv;
    int64_t qty;
    int64_t rssi_dbm;
    double  lat;
    double  lon;
    double  accel_g;
    char    evento;    /* 'H' o '0'..'9' */
    int     firma_ok;
} uart_info;

/* Clasifica una linea del puerto (con o sin "\r\n"). Para VACIA, DIAGNOSTICO y
 * NO_TRAMA no toca *info; para las demas la llena hasta donde se pudo leer. */
uart_clase uart_clasificar(const void *linea, size_t largo, const char *llave, uart_info *info);

/* Estado de revision.py para la clase: "DESCARTADA", "RECHAZADA", "LATIDO",
 * "IGNORADA" o "ACEPTADA". */
const char *uart_estado_backend(uart_clase c);

/* Nombre corto de la clase (para mensajes). */
const char *uart_clase_nombre(uart_clase c);

#ifdef __cplusplus
}
#endif

#endif /* UART_LINEA_H */
