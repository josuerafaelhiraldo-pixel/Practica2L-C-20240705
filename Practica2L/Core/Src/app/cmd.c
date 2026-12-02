/* cmd.c - Analisis estricto de comandos y formato de las lineas de salida (UART-01). */
#include "cmd.h"
#include "app_config.h"
#include "fmt.h"
#include "sonic.h"
#include <stdbool.h>

static bool str_equal(const char *a, const char *b)
{
    while ((*a != '\0') && (*a == *b)) {
        a++;
        b++;
    }
    return (*a == *b);
}

/* Compara la palabra de n caracteres que empieza en w con un texto completo. */
static bool word_is(const char *w, uint8_t n, const char *text)
{
    uint8_t i;

    for (i = 0U; i < n; i++) {
        if ((text[i] == '\0') || (text[i] != w[i])) {
            return false;
        }
    }
    return (text[n] == '\0');
}

/* Valida "n" o "n.d": de 1 a 3 digitos y, si hay punto, exactamente un decimal. Devuelve las
 * decimas (0 a 1800) o -1 si el texto no es valido o se pasa de 180,0. */
static int32_t parse_angle(const char *s)
{
    int32_t whole = 0;
    int32_t dec = 0;
    uint8_t digits = 0U;

    while ((*s >= '0') && (*s <= '9')) {
        if (digits >= 3U) {
            return -1;
        }
        whole = (whole * 10) + (int32_t)(*s - '0');
        digits++;
        s++;
    }
    if (digits == 0U) {
        return -1;
    }
    if (*s == '.') {
        s++;
        if ((*s < '0') || (*s > '9')) {
            return -1;
        }
        dec = (int32_t)(*s - '0');
        s++;
    }
    if (*s != '\0') {
        return -1;
    }
    whole = (whole * 10) + dec;
    return (whole <= APP_ANG_MAX_TENTHS) ? whole : -1;
}

void Cmd_Parse(const char *line, Cmd *out)
{
    uint8_t     n = 0U;
    const char *arg;
    bool        hasArg;

    out->type = CMD_ERR_UNKNOWN;
    out->mode = SONAR_MAN;
    out->angleTenths = 0;

    while ((line[n] != '\0') && (line[n] != ' ')) {
        n++;
    }
    hasArg = (line[n] == ' ');
    arg = hasArg ? &line[n + 1U] : &line[n];

    if (word_is(line, n, "MODE")) {
        out->type = CMD_ERR_VALUE;
        if (!hasArg) {
            return;
        }
        if (str_equal(arg, "MAN")) {
            out->mode = SONAR_MAN;
        } else if (str_equal(arg, "SCAN")) {
            out->mode = SONAR_SCAN;
        } else if (str_equal(arg, "ALARM")) {
            out->mode = SONAR_ALARM;
        } else {
            return;
        }
        out->type = CMD_MODE;
    } else if (word_is(line, n, "GOTO")) {
        int32_t a;

        out->type = CMD_ERR_VALUE;
        if (!hasArg) {
            return;
        }
        a = parse_angle(arg);
        if (a < 0) {
            return;
        }
        out->angleTenths = a;
        out->type = CMD_GOTO;
    } else if (word_is(line, n, "MEAS")) {
        out->type = hasArg ? CMD_ERR_VALUE : CMD_MEAS;
    } else if (word_is(line, n, "TEMP")) {
        out->type = hasArg ? CMD_ERR_VALUE : CMD_TEMP;
    } else if (word_is(line, n, "STATUS")) {
        out->type = hasArg ? CMD_ERR_VALUE : CMD_STATUS;
    } else if (word_is(line, n, "STOP")) {
        out->type = hasArg ? CMD_ERR_VALUE : CMD_STOP;
    } else if (word_is(line, n, "RESET")) {
        out->type = hasArg ? CMD_ERR_VALUE : CMD_RESET;
    }
    /* cualquier otra palabra se queda en CMD_ERR_UNKNOWN */
}

const char *Cmd_ModeName(SonarMode m)
{
    switch (m) {
    case SONAR_MAN:   return "MAN";
    case SONAR_SCAN:  return "SCAN";
    case SONAR_ALARM: return "ALARM";
    default:          return "FAIL";
    }
}

/* Cierra la linea con CRLF y devuelve su largo, o 0 si no cupo. */
static uint16_t finish(FmtOut *o)
{
    Fmt_Char(o, '\r');
    Fmt_Char(o, '\n');
    return Fmt_Ok(o) ? Fmt_Len(o) : 0U;
}

uint16_t Cmd_FormatD(char *buf, uint16_t size, uint32_t t_ms, int32_t angTenths,
                     int32_t distTenths, int32_t tempTenths)
{
    FmtOut o;

    Fmt_Init(&o, buf, size);
    Fmt_Str(&o, "D,");
    Fmt_U32(&o, t_ms);
    Fmt_Char(&o, ',');
    Fmt_Tenths(&o, angTenths, 1U);
    Fmt_Char(&o, ',');
    if (distTenths < 0) {
        Fmt_Str(&o, "---");
    } else {
        Fmt_Tenths(&o, distTenths, 1U);
    }
    Fmt_Char(&o, ',');
    Fmt_Tenths(&o, tempTenths, 1U);
    return finish(&o);
}

uint16_t Cmd_FormatStatus(char *buf, uint16_t size, SonarMode m, int32_t angTenths,
                          int32_t thrCm, int32_t tempTenths)
{
    FmtOut o;

    Fmt_Init(&o, buf, size);
    Fmt_Str(&o, "S,");
    Fmt_Str(&o, Cmd_ModeName(m));
    Fmt_Char(&o, ',');
    Fmt_Tenths(&o, angTenths, 1U);
    Fmt_Char(&o, ',');
    Fmt_U32(&o, (uint32_t)thrCm);
    Fmt_Char(&o, ',');
    Fmt_Tenths(&o, tempTenths, 1U);
    return finish(&o);
}

uint16_t Cmd_FormatTemp(char *buf, uint16_t size, int32_t tempTenths)
{
    FmtOut o;

    Fmt_Init(&o, buf, size);
    Fmt_Str(&o, "T,");
    Fmt_Tenths(&o, tempTenths, 1U);
    Fmt_Char(&o, ',');
    Fmt_Tenths(&o, Sonic_SpeedDms(tempTenths), 1U);
    return finish(&o);
}
