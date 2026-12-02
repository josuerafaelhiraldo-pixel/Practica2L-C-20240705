/* cmd.h - Analisis de comandos y formato de las lineas de salida (UART-01).
 * Funciones puras: no usan el HAL ni la UART, por eso se prueban en el PC.
 *
 * Comandos (texto ASCII, mayusculas, un solo espacio entre palabra y valor):
 *   MODE MAN | MODE SCAN | MODE ALARM     GOTO <grados>      MEAS
 *   TEMP                                  STATUS             STOP
 *   RESET
 * Errores: ERR 1 = comando desconocido, ERR 2 = valor fuera de rango (o argumentos que sobran). */
#ifndef CMD_H
#define CMD_H

#include <stdint.h>

typedef enum {
    SONAR_MAN = 0,
    SONAR_SCAN,
    SONAR_ALARM,
    SONAR_FAIL
} SonarMode;

typedef enum {
    CMD_MODE = 0,       /* mode = modo pedido (MAN, SCAN o ALARM) */
    CMD_GOTO,           /* angleTenths = angulo pedido en decimas, ya validado de 0 a 1800 */
    CMD_MEAS,
    CMD_TEMP,
    CMD_STATUS,
    CMD_STOP,
    CMD_RESET,
    CMD_ERR_UNKNOWN,    /* responder ERR 1 */
    CMD_ERR_VALUE       /* responder ERR 2 */
} CmdType;

typedef struct {
    CmdType   type;
    SonarMode mode;
    int32_t   angleTenths;
} Cmd;

/* Analiza una linea (sin terminador). Solo se aceptan, escritos exactamente, los comandos de arriba.
 * GOTO admite de 1 a 3 digitos y, opcionalmente, un punto y un decimal (GOTO 90 o GOTO 90.5).
 * Mayusculas, espacios de mas o texto extra dan error. */
void Cmd_Parse(const char *line, Cmd *out);

const char *Cmd_ModeName(SonarMode m);      /* "MAN", "SCAN", "ALARM" o "FAIL" */

/* Cada funcion escribe una linea terminada en CRLF y devuelve su largo, o 0 si no cabe en size.
 * Los angulos y la temperatura van en decimas; la distancia en decimas de cm, y un valor
 * negativo significa "sin eco" y se escribe ---. */
uint16_t Cmd_FormatD(char *buf, uint16_t size, uint32_t t_ms, int32_t angTenths,
                     int32_t distTenths, int32_t tempTenths);      /* D,t_ms,ang,dist,temp */
uint16_t Cmd_FormatStatus(char *buf, uint16_t size, SonarMode m, int32_t angTenths,
                          int32_t thrCm, int32_t tempTenths);       /* S,modo,ang,umbral,temp */
uint16_t Cmd_FormatTemp(char *buf, uint16_t size, int32_t tempTenths);   /* T,temp,velocidad */

/* Respuestas fijas, todas terminadas en CRLF. */
#define CMD_REPLY_OK        "OK\r\n"
#define CMD_REPLY_ERR1      "ERR 1\r\n"
#define CMD_REPLY_ERR2      "ERR 2\r\n"

#endif /* CMD_H */
