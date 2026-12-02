/* app.c - Une los modulos de la aplicacion (maquina de modos, teclas, comandos y pantalla).
 * Los modulos se agregan por dias; los valores que aun no tienen sensor (distancia, temperatura,
 * umbral) son provisionales y estan marcados en app_config.h. */
#include "app.h"
#include "app_config.h"
#include "tick.h"
#include "sched.h"
#include "console.h"
#include "line.h"
#include "cmd.h"
#include "fmt.h"
#include "keypad.h"
#include "lcd.h"

#include <stdbool.h>

/* ---- Estado del sistema ---- */
static SonarMode s_mode;
static int32_t   s_angleTenths;     /* angulo pedido (luego, el del motor) */
static int32_t   s_thrCm;           /* umbral de alarma */
static int32_t   s_tempTenths;      /* temperatura */
static int32_t   s_distTenths;      /* distancia; negativa = sin eco */

/* ---- Entrada de angulo por teclado (modo MAN) ---- */
static char      s_entry[4];
static uint8_t   s_entryLen;

/* ---- Mensaje corto en el LCD ---- */
static const char *s_msgText;
static uint32_t    s_msgUntil;      /* instante en que el mensaje desaparece */

/* ---- Tareas periodicas y UART ---- */
static uint32_t   s_t1ms;           /* proximo instante de la tarea de 1 ms */
static uint32_t   s_tUi;            /* proximo refresco de pantalla */
static uint32_t   s_t0;             /* instante de arranque (para la bienvenida) */
static LineReader s_line;
static uint32_t   s_rxFaults;       /* ultimo valor visto de Console_RxFaultCount */

#if APP_DEBUG
static LcdState   s_lcdSeen;
#endif

/* ---------------- Acciones ---------------- */

static void entry_clear(void)
{
    s_entryLen = 0U;
    s_entry[0] = '\0';
}

static void set_mode(SonarMode m)
{
    s_mode = m;
    entry_clear();
}

static void show_msg(const char *text, uint32_t now)
{
    s_msgText = text;
    s_msgUntil = now + APP_MSG_MS;
}

static void entry_confirm(uint32_t now)
{
    int32_t v = 0;
    uint8_t i;

    if (s_entryLen == 0U) {
        return;                         /* # sin digitos: no hace nada */
    }
    for (i = 0U; i < s_entryLen; i++) {
        v = (v * 10) + (int32_t)(s_entry[i] - '0');
    }
    if ((v * 10) <= APP_ANG_MAX_TENTHS) {
        s_angleTenths = v * 10;
    } else {
        show_msg("VALOR 0 A 180", now);
    }
    entry_clear();
}

#if APP_DEBUG
static void debug_line(const char *a, const char *b)
{
    if (Console_TxFree() >= APP_LINE_OUT_MAX) {
        (void)Console_Write(a);
        (void)Console_Write(b);
        (void)Console_Write("\r\n");
    }
}
#endif

/* Teclado: 0-9 numeros, * borra, # confirma, A/B/C cambian de modo. En FALLA solo * sirve. */
static void handle_key(char k, uint32_t now)
{
#if APP_DEBUG
    {
        char one[2] = { k, '\0' };
        debug_line("# KEY ", one);
    }
#endif
    if (s_mode == SONAR_FAIL) {
        if (k == '*') {
            set_mode(SONAR_MAN);        /* sale de FALLA */
        }
        return;
    }

    if ((k >= '0') && (k <= '9')) {
        if ((s_mode == SONAR_MAN) && (s_entryLen < 3U)) {
            s_entry[s_entryLen] = k;
            s_entryLen++;
            s_entry[s_entryLen] = '\0';
        }
    } else if (k == '*') {
        entry_clear();
    } else if (k == '#') {
        if (s_mode == SONAR_MAN) {
            entry_confirm(now);
        }
    } else if (k == 'A') {
        set_mode(SONAR_MAN);
    } else if (k == 'B') {
        set_mode(SONAR_SCAN);
    } else if (k == 'C') {
        set_mode(SONAR_ALARM);
    } else {
        /* D no tiene funcion */
    }
}

/* ---------------- Comandos por UART ---------------- */

static void reply(const char *s)
{
    (void)Console_Write(s);
}

/* Ejecuta un comando completo y encola su respuesta. Los comandos con datos (MEAS, TEMP, STATUS)
 * responden primero la linea de datos y despues OK. */
static void run_command(const char *text, uint32_t now)
{
    char     out[APP_LINE_OUT_MAX];
    uint16_t n;
    Cmd      c;

    Cmd_Parse(text, &c);
    switch (c.type) {
    case CMD_MODE:
        if (s_mode == SONAR_FAIL) {
            reply(CMD_REPLY_ERR2);          /* en FALLA solo sirven RESET o la tecla * */
        } else {
            set_mode(c.mode);
            reply(CMD_REPLY_OK);
        }
        break;
    case CMD_GOTO:
        if (s_mode == SONAR_FAIL) {
            reply(CMD_REPLY_ERR2);
        } else {
            s_angleTenths = c.angleTenths;
            set_mode((s_mode == SONAR_SCAN) ? SONAR_MAN : s_mode);   /* GOTO durante un barrido lo cancela */
            reply(CMD_REPLY_OK);
        }
        break;
    case CMD_MEAS:
        n = Cmd_FormatD(out, (uint16_t)sizeof(out), now, s_angleTenths, s_distTenths, s_tempTenths);
        (void)Console_WriteBytes((const uint8_t *)out, n);
        reply(CMD_REPLY_OK);
        break;
    case CMD_TEMP:
        n = Cmd_FormatTemp(out, (uint16_t)sizeof(out), s_tempTenths);
        (void)Console_WriteBytes((const uint8_t *)out, n);
        reply(CMD_REPLY_OK);
        break;
    case CMD_STATUS:
        n = Cmd_FormatStatus(out, (uint16_t)sizeof(out), s_mode, s_angleTenths, s_thrCm, s_tempTenths);
        (void)Console_WriteBytes((const uint8_t *)out, n);
        reply(CMD_REPLY_OK);
        break;
    case CMD_STOP:
        set_mode(SONAR_FAIL);               /* igual que SW2: motor detenido y estado FALLA */
        reply(CMD_REPLY_OK);
        break;
    case CMD_RESET:
        if (s_mode == SONAR_FAIL) {
            set_mode(SONAR_MAN);
        }
        reply(CMD_REPLY_OK);
        break;
    case CMD_ERR_VALUE:
        reply(CMD_REPLY_ERR2);
        break;
    default:                                /* CMD_ERR_UNKNOWN */
        reply(CMD_REPLY_ERR1);
        break;
    }
}

/* Lee los bytes recibidos. Antes de leer cada uno comprueba que cabe en la cola de TX la mayor
 * respuesta posible: asi ninguna respuesta se pierde, y si la cola esta llena el byte espera
 * en el buffer de RX. */
static void serve_console(uint32_t now)
{
    uint32_t faults = Console_RxFaultCount();
    uint8_t  b;

    if (faults != s_rxFaults) {
        s_rxFaults = faults;
        Line_Poison(&s_line);               /* se perdieron bytes: la linea en curso no es confiable */
    }

    while ((Console_TxFree() >= APP_LINE_OUT_MAX) && (Console_ReadByte(&b) != false)) {
        switch (Line_Feed(&s_line, b)) {
        case LINE_READY:
            run_command(Line_Text(&s_line), now);
            break;
        case LINE_ERROR:
            reply(CMD_REPLY_ERR1);
            break;
        default:                            /* LINE_NONE y LINE_EMPTY: no hay nada que responder */
            break;
        }
    }
}

/* ---------------- Pantalla ---------------- */

/* Distancia en 5 caracteres, alineada a la derecha: "123.4", "  5.0" o "---.-". */
static void put_dist(FmtOut *o, int32_t distTenths)
{
    char   tmp[8];
    FmtOut t;
    uint16_t len;
    uint16_t i;

    Fmt_Init(&t, tmp, 6U);
    if (distTenths < 0) {
        Fmt_Str(&t, "---.-");
    } else {
        Fmt_Tenths(&t, distTenths, 1U);
    }
    Fmt_Terminate(&t);
    len = Fmt_Len(&t);
    for (i = len; i < 5U; i++) {
        Fmt_Char(o, ' ');
    }
    Fmt_Str(o, tmp);
}

static void ui_refresh(uint32_t now)
{
    char   line0[LCD_COLS + 1U];
    char   line1[LCD_COLS + 1U];
    FmtOut o;

    /* Fila 0 */
    Fmt_Init(&o, line0, LCD_COLS);
    if ((uint32_t)(now - s_t0) < APP_SPLASH_MS) {
        Fmt_Str(&o, "   SonarStep");
    } else if ((s_msgText != 0) && ((uint32_t)(s_msgUntil - now) <= APP_MSG_MS)) {
        Fmt_Str(&o, s_msgText);
    } else if (s_mode == SONAR_FAIL) {
        Fmt_Str(&o, "FALLA  * = RESET");
    } else if ((s_mode == SONAR_MAN) && (s_entryLen > 0U)) {
        Fmt_Str(&o, "MAN SET:");
        Fmt_Str(&o, s_entry);
        Fmt_Char(&o, '_');
    } else {
        Fmt_Str(&o, (s_mode == SONAR_MAN) ? "MAN" : ((s_mode == SONAR_SCAN) ? "SCN" : "ALM"));
        Fmt_Str(&o, " ANG:");
        Fmt_Tenths(&o, s_angleTenths, 3U);
    }
    Fmt_Terminate(&o);
    Lcd_SetLine(0U, line0);

    /* Fila 1 */
    Fmt_Init(&o, line1, LCD_COLS);
    if ((uint32_t)(now - s_t0) < APP_SPLASH_MS) {
        Fmt_Str(&o, "  Practica 2L");
    } else {
        Fmt_Str(&o, "D:");
        put_dist(&o, s_distTenths);
        Fmt_Str(&o, "cm T:");
        Fmt_Tenths(&o, s_tempTenths, 1U);
    }
    Fmt_Terminate(&o);
    Lcd_SetLine(1U, line1);
}

/* ---------------- Inicio y bucle ---------------- */

void App_Init(void)
{
    uint32_t now;

    Tick_Init();            /* arranca TIM6: desde aqui el contador cuenta milisegundos */
    now = Tick_Ms();
    s_t0 = now;
    s_t1ms = now;
    s_tUi = now;

    s_mode = SONAR_MAN;
    s_angleTenths = APP_ANG_DEFAULT_TENTHS;
    s_thrCm = APP_THR_DEFAULT_CM;
    s_tempTenths = APP_TEMP_DEFAULT_TENTHS;
    s_distTenths = -1;
    s_msgText = 0;
    entry_clear();

    Line_Init(&s_line);
    Console_Init();         /* USART2: recepcion por interrupcion y cola de transmision */
    s_rxFaults = Console_RxFaultCount();
    Keypad_Init();
    Lcd_Init();
#if APP_DEBUG
    s_lcdSeen = LCD_INIT;
#endif
    ui_refresh(now);
}

void App_Loop(void)
{
    uint32_t now = Tick_Ms();
    char     k;

    Console_Service();

    /* Tarea de 1 ms: una fila del teclado y, como maximo, una transferencia del LCD. */
    if (Sched_Due(&s_t1ms, APP_TICK_MS_PERIOD, now) != 0U) {
        Keypad_Service();
        Lcd_Service();
    }

    while (Keypad_GetKey(&k)) {
        handle_key(k, now);
    }

    serve_console(now);

    if (Sched_Due(&s_tUi, APP_UI_PERIOD_MS, now) != 0U) {
        ui_refresh(now);
    }

#if APP_DEBUG
    if (Lcd_GetState() != s_lcdSeen) {
        s_lcdSeen = Lcd_GetState();
        if (s_lcdSeen == LCD_READY) {
            debug_line("# LCD READY", (Lcd_GetAddr() == LCD_ADDR_A) ? " 0x27" : " 0x3F");
        } else if (s_lcdSeen == LCD_FAILED) {
            debug_line("# LCD FAILED", "");
        } else {
            /* LCD_INIT: no se informa */
        }
    }
#endif
}
