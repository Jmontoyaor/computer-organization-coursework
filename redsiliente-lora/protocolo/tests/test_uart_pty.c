/* =============================================================================
 *  test_uart_pty.c - Linea serie gateway -> PC, de punta a punta por un pty
 * -----------------------------------------------------------------------------
 *  1) Pruebas unitarias del formato de linea, del emulador del gateway y del
 *     clasificador del PC (mismo orden que backend/app/lora/revision.py).
 *  2) Integracion: un pseudo-terminal POSIX hace de puerto COM virtual del
 *     ST-LINK. Ambos extremos se configuran 115200 8N1 en modo crudo. Un
 *     proceso hijo (el gateway) procesa paquetes de radio con la libreria y
 *     escribe la sesion por el maestro, en trozos y al ritmo de 115200 baudios;
 *     el padre (el PC) abre el esclavo por su ruta /dev/pts/N como si fuera
 *     /dev/ttyACM0, arma las lineas y las clasifica.
 * ============================================================================= */
#define _XOPEN_SOURCE 700

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include "prueba.h"
#include "uart_linea.h"

#define LLAVE TRAMA_LLAVE_DEMO

static const char *EJEMPLO = "NODE-02|14|2|5.0714|-75.5246|1|3920|0.48|3|60da5124";

/* Lineas reales que llegaron al PC desde las placas */
static const char *REAL_LATIDO_N1 = "NODE-01|86|H|5.0562|-75.4928|0|4384|0.02|0|181ffdff|-39";
static const char *REAL_VIA_N2 = "NODE-02|53|3|5.0714|-75.5246|0|4202|0.02|0|06246593|-37";
static const char *REAL_COLAPSO_N1 = "NODE-01|75|2|5.0562|-75.4928|0|4362|0.02|0|94a4ee1b|-39";

/* Linea de 11 campos con firma valida armada desde un cuerpo de 9 campos. */
static void linea_firmada(const char *cuerpo, const char *rssi, char *salida)
{
    char h8[HMAC8_LARGO + 1];
    hmac8_hex(LLAVE, strlen(LLAVE), cuerpo, strlen(cuerpo), h8);
    sprintf(salida, "%s|%s|%s", cuerpo, h8, rssi);
}

static uart_clase clasificar(const char *s, uart_info *info)
{
    return uart_clasificar(s, strlen(s), LLAVE, info);
}

/* ---- 1. Pruebas unitarias ---------------------------------------------------- */

static void probar_formato_gateway(void)
{
    trama_recibida t;
    char out[UART_MAX_SALIDA];

    trama_validar(EJEMPLO, strlen(EJEMPLO), LLAVE, &t);
    VERIFICAR_ENTERO(uart_formatear_datos(&t, -84.0f, out, sizeof out), 57);
    VERIFICAR_TEXTO(out, "NODE-02|14|2|5.0714|-75.5246|1|3920|0.48|3|60da5124|-84\r\n");
    uart_formatear_datos(&t, -84.5f, out, sizeof out); /* lroundf: mitad lejos de cero */
    VERIFICAR(strstr(out, "|60da5124|-85\r\n") != NULL);
    uart_formatear_datos(&t, -83.4f, out, sizeof out);
    VERIFICAR(strstr(out, "|60da5124|-83\r\n") != NULL);
    VERIFICAR_ENTERO(uart_formatear_datos(&t, -84.0f, out, 57), -1);
    VERIFICAR_ENTERO(uart_formatear_datos(&t, -84.0f, out, 58), 57);

    /* ejemplo del README del gateway */
    uart_formatear_rechazo(TRAMA_ERR_CAMPOS, -70.0f, "hola", out, sizeof out);
    VERIFICAR_TEXTO(out, "# [RECHAZADA] numero de campos != 10 rssi=-70 raw=hola\r\n");
    uart_formatear_rechazo(TRAMA_ERR_QTY, -70.5f, "x", out, sizeof out); /* print(float, 0) */
    VERIFICAR_TEXTO(out, "# [RECHAZADA] QTY fuera de 0..99 rssi=-71 raw=x\r\n");
}

static void probar_emulador_gateway(void)
{
    uart_gateway gw;
    char out[UART_MAX_SALIDA], ack[UART_MAX_ACK], f[128];
    trama_datos d = {1, 14, '2', 5.0562, -75.4928, 0, 4362, 0.02f, 0};
    int n;

    uart_gateway_iniciar(&gw, 1, 1);
    n = trama_construir(&d, LLAVE, f, sizeof f);

    /* primera trama de NODE-01: ONLINE + datos + ACK */
    VERIFICAR_ENTERO(uart_gateway_procesar(&gw, f, (size_t)n, -40.0f, LLAVE, out, sizeof out, ack, sizeof ack),
                     TRAMA_OK);
    {
        char esperado[UART_MAX_SALIDA];
        sprintf(esperado, "# [NODO] NODE-01 (Lider Palogrande) ONLINE\r\n%s|-40\r\n"
                          "# [ACK] ACK|NODE-01|14|1dcf7874 enviado\r\n", f);
        VERIFICAR_TEXTO(out, esperado);
    }
    VERIFICAR_TEXTO(ack, "ACK|NODE-01|14|1dcf7874");
    VERIFICAR_ENTERO(gw.nodo[0].online, 1);
    VERIFICAR_ENTERO(gw.nodo[0].rx, 1);
    VERIFICAR_ENTERO(gw.acks, 1);

    /* reintento (mismo SEQ): sin ONLINE, cuenta duplicada y se vuelve a confirmar */
    uart_gateway_procesar(&gw, f, (size_t)n, -40.0f, LLAVE, out, sizeof out, ack, sizeof ack);
    VERIFICAR(strncmp(out, "NODE-01|14|", 11) == 0);
    VERIFICAR_ENTERO(gw.nodo[0].duplicadas, 1);
    VERIFICAR_TEXTO(ack, "ACK|NODE-01|14|1dcf7874");

    /* hueco de SEQ 14 -> 17: 2 perdidas */
    d.seq = 17;
    n = trama_construir(&d, LLAVE, f, sizeof f);
    uart_gateway_procesar(&gw, f, (size_t)n, -40.0f, LLAVE, out, sizeof out, ack, sizeof ack);
    VERIFICAR_ENTERO(gw.nodo[0].perdidas, 2);

    /* SEQ menor: el nodo se reinicio */
    d.seq = 3;
    n = trama_construir(&d, LLAVE, f, sizeof f);
    uart_gateway_procesar(&gw, f, (size_t)n, -40.0f, LLAVE, out, sizeof out, ack, sizeof ack);
    {
        const char *inicio = "# [NODO] NODE-01 SEQ reiniciado\r\nNODE-01|3|";
        VERIFICAR(strncmp(out, inicio, strlen(inicio)) == 0);
    }

    /* firma alterada: se reenvia, aviso de FIRMA y sin ACK */
    {
        const char *mala = "NODE-02|58|1|5.0714|-75.5246|0|4100|0.02|3|00000000";
        memset(ack, 'Z', sizeof ack);
        VERIFICAR_ENTERO(uart_gateway_procesar(&gw, mala, strlen(mala), -60.0f, LLAVE, out, sizeof out,
                                               ack, sizeof ack),
                         TRAMA_FIRMA_INVALIDA);
        VERIFICAR_TEXTO(out, "# [NODO] NODE-02 (Brigada Chipre) ONLINE\r\n"
                             "NODE-02|58|1|5.0714|-75.5246|0|4100|0.02|3|00000000|-60\r\n"
                             "# [FIRMA] NODE-02 SEQ 58: HMAC8 invalido, sin ACK\r\n");
        VERIFICAR_TEXTO(ack, "");
        VERIFICAR_ENTERO(gw.firma_mala, 1);
    }

    /* rechazo: solo la linea de diagnostico */
    VERIFICAR_ENTERO(uart_gateway_procesar(&gw, "hola", 4, -70.0f, LLAVE, out, sizeof out, ack, sizeof ack),
                     TRAMA_ERR_CAMPOS);
    VERIFICAR_TEXTO(out, "# [RECHAZADA] numero de campos != 10 rssi=-70 raw=hola\r\n");
    VERIFICAR_ENTERO(gw.rechazadas, 1);

    /* mas de 255 bytes: el receptor recorta a 255 y el HMAC8 queda largo */
    {
        char grande[400];
        size_t largo = strlen(EJEMPLO);
        memcpy(grande, EJEMPLO, largo);
        memset(grande + largo, '0', sizeof grande - largo);
        VERIFICAR_ENTERO(uart_gateway_procesar(&gw, grande, sizeof grande, -70.0f, LLAVE, out, sizeof out,
                                               ack, sizeof ack),
                         TRAMA_ERR_HMAC8);
        VERIFICAR_ENTERO(strlen(out), strlen("# [RECHAZADA] HMAC8 no tiene 8 caracteres rssi=-70 raw=") + 255 + 2);
    }

    /* sin log (GATEWAY_LOG=0) y sin ACK (GATEWAY_SEND_ACK=0): solo la linea de datos */
    uart_gateway_iniciar(&gw, 0, 0);
    d.seq = 20;
    n = trama_construir(&d, LLAVE, f, sizeof f);
    uart_gateway_procesar(&gw, f, (size_t)n, -40.0f, LLAVE, out, sizeof out, ack, sizeof ack);
    {
        char esperado[UART_MAX_SALIDA];
        sprintf(esperado, "%s|-40\r\n", f);
        VERIFICAR_TEXTO(out, esperado);
    }
    VERIFICAR_TEXTO(ack, "");
    VERIFICAR_ENTERO(uart_gateway_procesar(&gw, "hola", 4, -70.0f, LLAVE, out, sizeof out, ack, sizeof ack),
                     TRAMA_ERR_CAMPOS);
    VERIFICAR_TEXTO(out, "");

    /* buffer de salida chico: error y nada cambia */
    {
        char chico[UART_MAX_SALIDA - 1];
        uart_gateway copia;
        memcpy(&copia, &gw, sizeof gw);
        memset(chico, '#', sizeof chico);
        VERIFICAR_ENTERO(uart_gateway_procesar(&gw, f, (size_t)n, -40.0f, LLAVE, chico, sizeof chico,
                                               ack, sizeof ack),
                         TRAMA_ERR_ARGUMENTO);
        VERIFICAR(memcmp(&gw, &copia, sizeof gw) == 0);
        VERIFICAR_ENTERO(chico[0], '#');
    }
}

static void probar_clasificador(void)
{
    uart_info info, centinela;
    char l[300];

    /* lo que se descarta, y sin tocar 'info' */
    memset(&info, 0x5A, sizeof info);
    memcpy(&centinela, &info, sizeof info);
    VERIFICAR_ENTERO(clasificar("", &info), UART_VACIA);
    VERIFICAR_ENTERO(clasificar("   \r", &info), UART_VACIA);
    VERIFICAR_ENTERO(clasificar("\x1c\x1f\t\v\f", &info), UART_VACIA); /* espacios para Python */
    VERIFICAR_ENTERO(clasificar("# [STATS] rx_ok=3", &info), UART_DIAGNOSTICO);
    VERIFICAR_ENTERO(clasificar("# [ACK] ACK|NODE-01|14|b8905636 enviado\r", &info), UART_DIAGNOSTICO);
    VERIFICAR_ENTERO(clasificar("  # [LoRa] OK", &info), UART_DIAGNOSTICO);
    VERIFICAR_ENTERO(clasificar("basura", &info), UART_NO_TRAMA);
    VERIFICAR_ENTERO(clasificar("NODE-01|1|2|5.0|-75.4", &info), UART_NO_TRAMA);
    VERIFICAR_ENTERO(clasificar(EJEMPLO, &info), UART_NO_TRAMA); /* sin RSSI: 10 campos */
    sprintf(l, "%s|sobra", REAL_COLAPSO_N1);
    VERIFICAR_ENTERO(clasificar(l, &info), UART_NO_TRAMA); /* 12 campos */
    VERIFICAR_ENTERO(clasificar("NODE-01|75|2|5.0562|-75.4928|0|4362|0.02|0|94a4ee1b|-3 9", &info), UART_NO_TRAMA);
    VERIFICAR_ENTERO(clasificar("NODE-xx|75|2|5.0562|-75.4928|0|4362|0.02|0|94a4ee1b|-39", &info), UART_NO_TRAMA);
    VERIFICAR(memcmp(&info, &centinela, sizeof info) == 0);
    VERIFICAR_TEXTO(uart_estado_backend(UART_VACIA), "DESCARTADA");
    VERIFICAR_TEXTO(uart_estado_backend(UART_DIAGNOSTICO), "DESCARTADA");
    VERIFICAR_TEXTO(uart_estado_backend(UART_NO_TRAMA), "DESCARTADA");

    /* tramas reales */
    VERIFICAR_ENTERO(clasificar(REAL_LATIDO_N1, &info), UART_LATIDO);
    VERIFICAR_TEXTO(info.device_id, "NODE-01");
    VERIFICAR_ENTERO(info.seq, 86);
    VERIFICAR_ENTERO(info.batt_mv, 4384);
    VERIFICAR_ENTERO(info.rssi_dbm, -39);
    VERIFICAR_ENTERO(info.evento, 'H');
    VERIFICAR_ENTERO(info.firma_ok, 1);
    VERIFICAR_TEXTO(uart_estado_backend(UART_LATIDO), "LATIDO");

    VERIFICAR_ENTERO(clasificar(REAL_VIA_N2, &info), UART_REPORTE);
    VERIFICAR_ENTERO(info.evento, '3');
    VERIFICAR_ENTERO(info.qty, 0);
    VERIFICAR(info.lat > 5.0713 && info.lat < 5.0715);
    VERIFICAR(info.lon < -75.5245 && info.lon > -75.5247);
    VERIFICAR_TEXTO(uart_estado_backend(UART_REPORTE), "ACEPTADA");

    /* basura antes de la trama (al reiniciar la placa): se acepta */
    sprintf(l, "\x01\xff?%s\r", REAL_COLAPSO_N1);
    VERIFICAR_ENTERO(clasificar(l, &info), UART_REPORTE);
    VERIFICAR_ENTERO(info.seq, 75);
    VERIFICAR_ENTERO(info.rssi_dbm, -39);

    /* nodo no registrado, campos ilegibles, firma */
    VERIFICAR_ENTERO(clasificar("NODE-03|1|2|5.0562|-75.4928|0|4000|0.02|0|deadbeef|-50", &info),
                     UART_NODO_NO_REGISTRADO);
    VERIFICAR_TEXTO(info.device_id, "NODE-03");
    VERIFICAR_TEXTO(uart_estado_backend(UART_NODO_NO_REGISTRADO), "RECHAZADA");
    VERIFICAR_ENTERO(clasificar("NODE-01|abc|2|5.0562|-75.4928|0|4000|0.02|0|deadbeef|-50", &info),
                     UART_CAMPOS_ILEGIBLES);
    VERIFICAR_ENTERO(clasificar("NODE-01|1|2|norte|-75.4928|0|4000|0.02|0|deadbeef|-50", &info),
                     UART_CAMPOS_ILEGIBLES);
    VERIFICAR_ENTERO(clasificar("NODE-01|1|2|5.0562|-75.4928|0|4000|0.02|0|deadbeef|x", &info),
                     UART_CAMPOS_ILEGIBLES);
    linea_firmada("NODE-01|1|2|5.0562|-75.4928|0|4000|0.02|100", "-50", l);
    VERIFICAR_ENTERO(clasificar(l, &info), UART_CAMPOS_ILEGIBLES);
    linea_firmada("NODE-01|2|10|5.0562|-75.4928|0|4000|0.02|0", "-50", l);
    VERIFICAR_ENTERO(clasificar(l, &info), UART_CAMPOS_ILEGIBLES);
    linea_firmada("NODE-01|-1|2|5.0562|-75.4928|0|4000|0.02|0", "-50", l);
    VERIFICAR_ENTERO(clasificar(l, &info), UART_CAMPOS_ILEGIBLES);
    VERIFICAR_TEXTO(uart_estado_backend(UART_CAMPOS_ILEGIBLES), "RECHAZADA");
    VERIFICAR_ENTERO(clasificar("NODE-01|75|2|5.0562|-75.4928|0|4362|0.02|0|94a4ee1c|-39", &info),
                     UART_FIRMA_INVALIDA);
    VERIFICAR_ENTERO(info.firma_ok, 0);
    VERIFICAR_TEXTO(uart_estado_backend(UART_FIRMA_INVALIDA), "RECHAZADA");
    /* el backend pasa el HMAC8 a minuscula antes de comparar */
    VERIFICAR_ENTERO(clasificar("NODE-01|75|2|5.0562|-75.4928|0|4362|0.02|0|94A4EE1B|-39", &info),
                     UART_REPORTE);

    /* reglas del backend despues de la firma */
    linea_firmada("NODE-02|5|0|5.0714|-75.5246|0|4000|0.02|0", "-50", l);
    VERIFICAR_ENTERO(clasificar(l, &info), UART_TODO_BIEN);
    VERIFICAR_TEXTO(uart_estado_backend(UART_TODO_BIEN), "IGNORADA");
    linea_firmada("NODE-01|30|6|5.0562|-75.4928|0|4000|0.02|0", "-50", l);
    VERIFICAR_ENTERO(clasificar(l, &info), UART_LIDER_DESAPARECIDOS);
    VERIFICAR_TEXTO(uart_estado_backend(UART_LIDER_DESAPARECIDOS), "RECHAZADA");
    linea_firmada("NODE-02|30|6|5.0714|-75.5246|0|4000|0.02|2", "-50", l);
    VERIFICAR_ENTERO(clasificar(l, &info), UART_REPORTE);

    /* int() y float() de Python: signo, ceros y '_' entre digitos; el backend
     * no revisa GPS_FIX (el gateway si) */
    linea_firmada("NODE-02|+31|07|5.07_14|-75.5246|7|4_100|1e-2|05", "-5_0", l);
    VERIFICAR_ENTERO(clasificar(l, &info), UART_REPORTE);
    VERIFICAR_ENTERO(info.seq, 31);
    VERIFICAR_ENTERO(info.evento, '7');
    VERIFICAR_ENTERO(info.batt_mv, 4100);
    VERIFICAR_ENTERO(info.qty, 5);
    VERIFICAR_ENTERO(info.rssi_dbm, -50);
    linea_firmada("NODE-02|31|2|5.0714|-75.5246|0|4__100|0.02|0", "-50", l);
    VERIFICAR_ENTERO(clasificar(l, &info), UART_CAMPOS_ILEGIBLES);
    linea_firmada("NODE-02|31|2|0x1p3|-75.5246|0|4100|0.02|0", "-50", l);
    VERIFICAR_ENTERO(clasificar(l, &info), UART_CAMPOS_ILEGIBLES);
    linea_firmada("NODE-02|31|2|5.0714|-75.5246|0|4100|.5|0", "-50", l);
    VERIFICAR_ENTERO(clasificar(l, &info), UART_REPORTE);

    /* float() acepta inf y nan, pero al guardar el reporte la base exige
     * LAT en -90..90 y LON en -180..180 */
    linea_firmada("NODE-02|31|2|inf|-75.5246|0|4100|0.02|0", "-50", l);
    VERIFICAR_ENTERO(clasificar(l, &info), UART_COORDENADA_INVALIDA);
    linea_firmada("NODE-02|31|2|5.0714|-nan|0|4100|0.02|0", "-50", l);
    VERIFICAR_ENTERO(clasificar(l, &info), UART_COORDENADA_INVALIDA);
    linea_firmada("NODE-02|31|2|90.0001|-75.5246|0|4100|0.02|0", "-50", l);
    VERIFICAR_ENTERO(clasificar(l, &info), UART_COORDENADA_INVALIDA);
    linea_firmada("NODE-02|31|2|-90|180|0|4100|0.02|0", "-50", l);
    VERIFICAR_ENTERO(clasificar(l, &info), UART_REPORTE);
    VERIFICAR_TEXTO(uart_estado_backend(UART_COORDENADA_INVALIDA), "RECHAZADA");
    /* un latido no se guarda: sus coordenadas no se revisan */
    linea_firmada("NODE-02|32|H|inf|-75.5246|0|4100|0.02|0", "-50", l);
    VERIFICAR_ENTERO(clasificar(l, &info), UART_LATIDO);

    VERIFICAR_TEXTO(uart_clase_nombre(UART_REPORTE), "REPORTE");
}

static void probar_lector(void)
{
    uart_lector lec;
    const char *linea = NULL;
    size_t largo = 0;
    int desb = -1, listas = 0;
    const char *entrada = "abc\r\nde";

    uart_lector_iniciar(&lec);
    for (const char *p = entrada; *p; ++p) {
        listas += uart_lector_agregar(&lec, (unsigned char)*p, &linea, &largo, &desb);
        if (listas == 1 && *p == '\n') {
            VERIFICAR_ENTERO(largo, 4);
            VERIFICAR_TEXTO(linea, "abc\r");
            VERIFICAR_ENTERO(desb, 0);
        }
    }
    VERIFICAR_ENTERO(listas, 1);
    VERIFICAR_ENTERO(uart_lector_agregar(&lec, 'f', &linea, &largo, &desb), 0);
    VERIFICAR_ENTERO(uart_lector_agregar(&lec, '\n', &linea, &largo, &desb), 1);
    VERIFICAR_TEXTO(linea, "def");

    /* linea demasiado larga: se recorta y se marca */
    for (int i = 0; i < 600; ++i) uart_lector_agregar(&lec, 'x', &linea, &largo, &desb);
    VERIFICAR_ENTERO(uart_lector_agregar(&lec, '\n', &linea, &largo, &desb), 1);
    VERIFICAR_ENTERO(largo, UART_MAX_LECTOR - 1);
    VERIFICAR_ENTERO(desb, 1);
    VERIFICAR_ENTERO(uart_lector_agregar(&lec, '\n', &linea, &largo, &desb), 1);
    VERIFICAR_ENTERO(largo, 0);
    VERIFICAR_ENTERO(desb, 0);
}

/* ---- 2. Integracion por pseudo-terminal -------------------------------------- */

static int configurar_115200_8n1_crudo(int fd)
{
    struct termios t;
    if (tcgetattr(fd, &t) != 0) return -1;
    t.c_iflag &= ~(tcflag_t)(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL | IXON | IXOFF);
    t.c_oflag &= ~(tcflag_t)OPOST;
    t.c_lflag &= ~(tcflag_t)(ECHO | ECHONL | ICANON | ISIG | IEXTEN);
    t.c_cflag &= ~(tcflag_t)(CSIZE | PARENB | CSTOPB);
    t.c_cflag |= CS8 | CREAD | CLOCAL;
    t.c_cc[VMIN] = 0;
    t.c_cc[VTIME] = 0;
    if (cfsetispeed(&t, B115200) != 0 || cfsetospeed(&t, B115200) != 0) return -1;
    return tcsetattr(fd, TCSANOW, &t);
}

static int es_115200_8n1_crudo(int fd)
{
    struct termios t;
    if (tcgetattr(fd, &t) != 0) return 0;
    return cfgetispeed(&t) == B115200 && cfgetospeed(&t) == B115200 &&
           (t.c_cflag & CSIZE) == CS8 && !(t.c_cflag & PARENB) && !(t.c_cflag & CSTOPB) &&
           !(t.c_lflag & (ICANON | ECHO | ISIG)) && !(t.c_oflag & OPOST) &&
           !(t.c_iflag & (ICRNL | INLCR | IGNCR | IXON | ISTRIP));
}

typedef struct {
    char   buf[4096];
    size_t n;
} sesion;

static void agregar(sesion *s, const char *datos, size_t largo)
{
    if (s->n + largo <= sizeof s->buf) {
        memcpy(s->buf + s->n, datos, largo);
        s->n += largo;
    }
}

/* Paquete de radio -> lo que el gateway escribe por el puerto. */
static void paquete(sesion *s, uart_gateway *gw, const trama_datos *d, const char *llave, float rssi)
{
    char f[128], out[UART_MAX_SALIDA], ack[UART_MAX_ACK];
    int n = trama_construir(d, llave, f, sizeof f);
    uart_gateway_procesar(gw, f, (size_t)n, rssi, LLAVE, out, sizeof out, ack, sizeof ack);
    agregar(s, out, strlen(out));
}

/* Sesion realista del gateway y la linea de datos de cada paquete. */
static void armar_sesion(sesion *s)
{
    uart_gateway gw;
    char out[UART_MAX_SALIDA], ack[UART_MAX_ACK], linea[UART_MAX_DATOS];
    trama_recibida t;

    s->n = 0;
    uart_gateway_iniciar(&gw, 1, 1);
    agregar(s, "\r\n", 2); /* Serial.println() del arranque */
    const char *arranque = "# [LoRa] Inicializando SX1276...\r\n"
                           "# [LoRa] OK  f=915.0 MHz  BW=125.0 kHz  SF=7  CR=4/5  SW=0x12\r\n";
    agregar(s, arranque, strlen(arranque));

    const trama_datos colapso_n1 = {1, 14, '2', 5.0562, -75.4928, 0, 4362, 0.02f, 0};
    const trama_datos herido_n2 = {2, 58, '1', 5.0714, -75.5246, 0, 4180, 0.02f, 3};
    const trama_datos latido_n1 = {1, 15, 'H', 5.0562, -75.4928, 0, 4360, 0.02f, 0};
    const trama_datos alterada_n2 = {2, 59, '7', 5.0714, -75.5246, 0, 4178, 0.02f, 12};
    const trama_datos bien_n2 = {2, 60, '0', 5.0714, -75.5246, 0, 4175, 0.02f, 0};
    const trama_datos incendio_n1 = {1, 16, '9', 5.0562, -75.4928, 0, 4355, 0.02f, 0};

    paquete(s, &gw, &colapso_n1, LLAVE, -41.3f);
    paquete(s, &gw, &herido_n2, LLAVE, -63.6f);
    /* reintento del nodo (no le llego el ACK): misma trama y mismo SEQ, antes
     * de su siguiente trama; el gateway lo cuenta como duplicado */
    paquete(s, &gw, &herido_n2, LLAVE, -66.5f);
    paquete(s, &gw, &latido_n1, LLAVE, -40.0f);
    paquete(s, &gw, &alterada_n2, "LLAVE_EQUIVOCADA", -55.2f); /* firma que no es de los nodos */
    uart_gateway_procesar(&gw, "hola", 4, -70.0f, LLAVE, out, sizeof out, ack, sizeof ack);
    agregar(s, out, strlen(out));
    paquete(s, &gw, &bien_n2, LLAVE, -70.0f);

    /* linea cortada (la placa se reinicio a mitad de linea) */
    {
        char f[128];
        trama_construir(&herido_n2, LLAVE, f, sizeof f);
        trama_validar(f, strlen(f), LLAVE, &t);
        uart_formatear_datos(&t, -63.6f, linea, sizeof linea);
        agregar(s, linea, 30);
        agregar(s, "\r\n", 2);
    }
    /* bytes basura antes de una linea valida */
    agregar(s, "\x00\xff\xfe", 3);
    paquete(s, &gw, &incendio_n1, LLAVE, -45.0f);

    snprintf(out, sizeof out, "# [STATS] rx_ok=9 crc_err=0 read_err=0 overflow=0 restarts=0 "
             "rechazadas=%lu firma_mala=%lu acks=%lu tx_err=0\r\n",
             (unsigned long)gw.rechazadas, (unsigned long)gw.firma_mala, (unsigned long)gw.acks);
    agregar(s, out, strlen(out));
}

static void dormir_us(long us)
{
    struct timespec ts = {us / 1000000L, (us % 1000000L) * 1000L};
    nanosleep(&ts, NULL);
}

/* Hijo: escribe la sesion por el maestro en trozos de tamano variable, a
 * ~87 us por byte (115200 baudios, 10 bits por byte con 8N1). */
static void escritor(int maestro, int aviso, const sesion *s)
{
    static const size_t trozos[] = {1, 7, 64, 3, 200, 13};
    size_t i = 0, k = 0;
    while (i < s->n) {
        size_t n = trozos[k++ % (sizeof trozos / sizeof trozos[0])];
        if (n > s->n - i) n = s->n - i;
        ssize_t w = write(maestro, s->buf + i, n);
        if (w < 0) {
            if (errno == EINTR || errno == EAGAIN) continue;
            _exit(2);
        }
        i += (size_t)w;
        dormir_us((long)w * 87);
    }
    tcdrain(maestro);
    char c;
    while (read(aviso, &c, 1) < 0 && errno == EINTR) {
    } /* espera a que el PC termine de leer */
    close(maestro);
    _exit(0);
}

typedef struct {
    const char *device_id;
    int64_t     seq;
    int64_t     rssi;
    uart_clase  clase;
} esperado_t;

static void probar_pty(void)
{
    sesion s;
    armar_sesion(&s);

    int maestro = posix_openpt(O_RDWR | O_NOCTTY);
    VERIFICAR(maestro >= 0);
    if (maestro < 0) return;
    VERIFICAR(grantpt(maestro) == 0 && unlockpt(maestro) == 0);
    const char *ruta = ptsname(maestro);
    VERIFICAR(ruta != NULL && strncmp(ruta, "/dev/pts/", 9) == 0);
    if (ruta == NULL) {
        close(maestro);
        return;
    }
    /* el PC abre el esclavo por su ruta, como /dev/ttyACM0 */
    int esclavo = open(ruta, O_RDWR | O_NOCTTY);
    VERIFICAR(esclavo >= 0);
    if (esclavo < 0) {
        close(maestro);
        return;
    }
    VERIFICAR(configurar_115200_8n1_crudo(maestro) == 0);
    VERIFICAR(configurar_115200_8n1_crudo(esclavo) == 0);
    VERIFICAR(es_115200_8n1_crudo(maestro));
    VERIFICAR(es_115200_8n1_crudo(esclavo));

    int tubo[2];
    VERIFICAR(pipe(tubo) == 0);
    fflush(NULL);
    pid_t hijo = fork();
    VERIFICAR(hijo >= 0);
    if (hijo == 0) {
        close(esclavo);
        close(tubo[1]);
        escritor(maestro, tubo[0], &s);
    }
    close(maestro);
    close(tubo[0]);

    /* lector del PC */
    static char recibido[4096];
    size_t total = 0;
    int cuenta[UART_REPORTE + 1] = {0};
    int fin = 0, desbordadas = 0;
    esperado_t vistos[16];
    size_t nvistos = 0;
    uart_lector lec;
    uart_lector_iniciar(&lec);
    struct timespec t0;
    clock_gettime(CLOCK_MONOTONIC, &t0);

    while (!fin) {
        struct pollfd p = {esclavo, POLLIN, 0};
        struct timespec ahora;
        clock_gettime(CLOCK_MONOTONIC, &ahora);
        if (ahora.tv_sec - t0.tv_sec > 5) break; /* seguro: 5 s */
        if (poll(&p, 1, 200) <= 0) continue;
        char trozo[256];
        ssize_t n = read(esclavo, trozo, sizeof trozo);
        if (n <= 0) break;
        for (ssize_t i = 0; i < n; ++i) {
            const char *linea;
            size_t largo;
            int desb;
            if (total < sizeof recibido) recibido[total] = trozo[i];
            total++;
            if (!uart_lector_agregar(&lec, (unsigned char)trozo[i], &linea, &largo, &desb)) continue;
            desbordadas += desb;
            uart_info info;
            uart_clase c = uart_clasificar(linea, largo, LLAVE, &info);
            cuenta[c]++;
            if (c >= UART_FIRMA_INVALIDA && nvistos < 16) {
                static char ids[16][UART_MAX_ID];
                strcpy(ids[nvistos], info.device_id);
                vistos[nvistos].device_id = ids[nvistos];
                vistos[nvistos].seq = info.seq;
                vistos[nvistos].rssi = info.rssi_dbm;
                vistos[nvistos].clase = c;
                nvistos++;
            }
            if (c == UART_DIAGNOSTICO && strncmp(linea, "# [STATS]", 9) == 0) fin = 1;
        }
    }
    VERIFICAR(fin);

    /* avisar al gateway y comprobar que el PC ve la desconexion (como al
     * desenchufar el USB) */
    VERIFICAR(write(tubo[1], "x", 1) == 1);
    close(tubo[1]);
    int estado = -1;
    VERIFICAR(waitpid(hijo, &estado, 0) == hijo);
    VERIFICAR(WIFEXITED(estado) && WEXITSTATUS(estado) == 0);
    {
        char c;
        ssize_t n = read(esclavo, &c, 1);
        VERIFICAR(n <= 0);
    }
    close(esclavo);

    /* el enlace es transparente: llegan los mismos bytes, sin traducir \r\n */
    VERIFICAR_ENTERO(total, s.n);
    VERIFICAR(total == s.n && memcmp(recibido, s.buf, s.n) == 0);
    VERIFICAR_ENTERO(desbordadas, 0);

    /* conteos */
    VERIFICAR_ENTERO(cuenta[UART_VACIA], 1);
    VERIFICAR_ENTERO(cuenta[UART_DIAGNOSTICO], 13); /* 2 LoRa + 2 ONLINE + 6 ACK + FIRMA + RECHAZADA + STATS */
    VERIFICAR_ENTERO(cuenta[UART_NO_TRAMA], 1);     /* la linea cortada */
    VERIFICAR_ENTERO(cuenta[UART_NODO_NO_REGISTRADO], 0);
    VERIFICAR_ENTERO(cuenta[UART_CAMPOS_ILEGIBLES], 0);
    VERIFICAR_ENTERO(cuenta[UART_FIRMA_INVALIDA], 1);
    VERIFICAR_ENTERO(cuenta[UART_LATIDO], 1);
    VERIFICAR_ENTERO(cuenta[UART_TODO_BIEN], 1);
    VERIFICAR_ENTERO(cuenta[UART_LIDER_DESAPARECIDOS], 0);
    VERIFICAR_ENTERO(cuenta[UART_COORDENADA_INVALIDA], 0);
    VERIFICAR_ENTERO(cuenta[UART_REPORTE], 4);

    /* campos leidos en orden de llegada */
    static const esperado_t esperados[] = {
        {"NODE-01", 14, -41, UART_REPORTE},
        {"NODE-02", 58, -64, UART_REPORTE},
        {"NODE-02", 58, -67, UART_REPORTE}, /* reintento; -66.5 redondea a -67 */
        {"NODE-01", 15, -40, UART_LATIDO},
        {"NODE-02", 59, -55, UART_FIRMA_INVALIDA},
        {"NODE-02", 60, -70, UART_TODO_BIEN},
        {"NODE-01", 16, -45, UART_REPORTE}, /* despues de la basura */
    };
    VERIFICAR_ENTERO(nvistos, sizeof esperados / sizeof esperados[0]);
    for (size_t i = 0; i < nvistos && i < sizeof esperados / sizeof esperados[0]; ++i) {
        VERIFICAR_TEXTO(vistos[i].device_id, esperados[i].device_id);
        VERIFICAR_ENTERO(vistos[i].seq, esperados[i].seq);
        VERIFICAR_ENTERO(vistos[i].rssi, esperados[i].rssi);
        VERIFICAR_ENTERO(vistos[i].clase, esperados[i].clase);
    }
    printf("pty %s: %zu bytes a 115200 8N1, %d lineas\n", ruta ? "ok" : "?", total,
           cuenta[UART_VACIA] + cuenta[UART_DIAGNOSTICO] + cuenta[UART_NO_TRAMA] + cuenta[UART_FIRMA_INVALIDA] +
               cuenta[UART_LATIDO] + cuenta[UART_TODO_BIEN] + cuenta[UART_REPORTE]);
}

int main(void)
{
    probar_formato_gateway();
    probar_emulador_gateway();
    probar_clasificador();
    probar_lector();
    probar_pty();
    return PRUEBA_FIN("test_uart_pty");
}
