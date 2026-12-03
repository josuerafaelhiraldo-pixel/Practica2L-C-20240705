/* app.c - Une los modulos de la aplicacion (maquina de modos, teclas, comandos, sensores, motor y pantalla).
 * Los modulos se agregan por dias; el umbral de alarma sigue siendo provisional hasta tener el
 * potenciometro (ver app_config.h). */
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
#include "sonic.h"
#include "hcsr04.h"
#include "ntc.h"
#include "analog.h"
#include "pot.h"
#include "dacout.h"
#include "stepper.h"
#include "sw2.h"
#include "rgb.h"

#include <stdbool.h>

/* ---- Estado del sistema ---- */
static SonarMode s_mode;
static int32_t   s_thrCm;           /* umbral de alarma, lo da el potenciometro */
static int32_t   s_tempTenths;      /* temperatura */
static int32_t   s_distTenths;      /* distancia; negativa = sin eco */
static bool      s_alarmOn;         /* la alarma esta sonando (solo en modo ALARMA) */
static uint8_t   s_offCount;        /* lecturas seguidas que piden apagar la alarma */
static uint8_t   s_noEchoRun;       /* lecturas seguidas sin eco (solo cuentan en MAN y ALARMA) */

/* ---- Barrido (modo SCAN): de 0 a 180 grados en pasos de 5, una medida por punto ---- */
typedef enum {
    SCAN_OFF = 0,
    SCAN_HOME,          /* yendo a 0 grados para empezar */
    SCAN_MOVE,          /* yendo al punto siguiente */
    SCAN_SETTLE,        /* ya llego: se espera a que el eje quede quieto y la medida en curso termine */
    SCAN_WAIT,          /* esperando la medida de este punto */
    SCAN_RETURN         /* terminado el barrido: volviendo a 0 grados para repetirlo */
} ScanState;
static ScanState s_scan;
static int32_t   s_scanAng;         /* angulo del punto actual, en decimas */
static uint32_t  s_scanT;           /* fin de la espera de SCAN_SETTLE */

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
static uint32_t   s_tDbg;           /* proximo informe de sensores por la UART */
static uint32_t   s_dbgUs;          /* ultimo eco valido en us (0 = sin eco) */
#endif

/* El texto del aviso del NTC dice 20.0 C: si el respaldo cambia, hay que cambiar el texto. */
_Static_assert(APP_TEMP_DEFAULT_TENTHS == 200, "el aviso del NTC menciona 20.0 C");
_Static_assert(APP_NOECHO_FAULT_COUNT == 5U, "el aviso de falla por falta de eco menciona 5 lecturas");

/* ---------------- Acciones ---------------- */

static void entry_clear(void)
{
    s_entryLen = 0U;
    s_entry[0] = '\0';
}

static void scan_start(void)
{
    s_scan = SCAN_HOME;
    s_scanAng = 0;
    Stepper_GoToTenths(0);
}

static void set_mode(SonarMode m)
{
    SonarMode old = s_mode;

    s_mode = m;
    entry_clear();
    s_noEchoRun = 0U;
    s_scan = SCAN_OFF;
    if (m == SONAR_FAIL) {
        Stepper_Stop();                 /* FALLA: motor detenido y bobinas apagadas */
    } else if (m == SONAR_SCAN) {
        scan_start();
    } else if (old == SONAR_SCAN) {
        Stepper_Stop();                 /* se sale del barrido: el eje se queda donde esta */
    } else {
        /* MAN <-> ALARMA: el motor sigue con lo que tenia */
    }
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
        Stepper_GoToTenths(v * 10);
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
            set_mode((s_mode == SONAR_SCAN) ? SONAR_MAN : s_mode);   /* GOTO durante un barrido lo cancela */
            Stepper_GoToTenths(c.angleTenths);
            reply(CMD_REPLY_OK);
        }
        break;
    case CMD_MEAS:
        n = Cmd_FormatD(out, (uint16_t)sizeof(out), now, Stepper_AngleTenths(), s_distTenths, s_tempTenths);
        (void)Console_WriteBytes((const uint8_t *)out, n);
        reply(CMD_REPLY_OK);
        break;
    case CMD_TEMP:
        n = Cmd_FormatTemp(out, (uint16_t)sizeof(out), s_tempTenths);
        (void)Console_WriteBytes((const uint8_t *)out, n);
        reply(CMD_REPLY_OK);
        break;
    case CMD_STATUS:
        n = Cmd_FormatStatus(out, (uint16_t)sizeof(out), s_mode, Stepper_AngleTenths(), s_thrCm, s_tempTenths);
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

/* ---------------- Sensores ---------------- */

/* Avisos para quien lee la UART. Empiezan con '#': son comentarios, no parte del protocolo. Se
 * escriben siempre (no dependen de APP_DEBUG) porque la falla del NTC debe avisarse. */
static void warn_line(const char *text)
{
    if (Console_TxFree() >= APP_LINE_OUT_MAX) {
        (void)Console_Write(text);
        (void)Console_Write("\r\n");
    }
}

/* Recoge lo que terminaron los sensores: la temperatura (con su aviso si falla el NTC) y la
 * distancia, calculada con la velocidad del sonido a esa temperatura. */
/* Escribe una linea D (D,t_ms,ang,dist,temp) si cabe en la cola de TX. Devuelve si la escribio. */
static bool send_d_line(uint32_t now, int32_t angTenths)
{
    char     out[APP_LINE_OUT_MAX];
    uint16_t n;

    if (Console_TxFree() < APP_LINE_OUT_MAX) {
        return false;
    }
    n = Cmd_FormatD(out, (uint16_t)sizeof(out), now, angTenths, s_distTenths, s_tempTenths);
    if (n == 0U) {
        return false;
    }
    return Console_WriteBytes((const uint8_t *)out, n);
}

/* Cuenta las lecturas seguidas sin eco. En MAN y ALARMA, APP_NOECHO_FAULT_COUNT seguidas llevan a
 * FALLA. En el barrido no cuentan: los puntos que miran al vacio son datos normales (---). */
static void check_no_echo(HcResult hr)
{
    if (hr == HC_ECHO) {
        s_noEchoRun = 0U;
    } else if ((hr == HC_NOECHO) && ((s_mode == SONAR_MAN) || (s_mode == SONAR_ALARM))) {
        if (s_noEchoRun < 255U) {
            s_noEchoRun++;
        }
        if (s_noEchoRun >= APP_NOECHO_FAULT_COUNT) {
            set_mode(SONAR_FAIL);
            warn_line("# FALLA 5 lecturas seguidas sin eco");
        }
    } else {
        /* sin medida nueva, o sin eco fuera de MAN y ALARMA */
    }
}

/* Devuelve verdadero si termino una medida nueva en esta vuelta. */
static bool serve_sensors(uint32_t now)
{
    uint32_t us = 0U;
    HcResult hr;
    NtcEvent ev;

    (void)now;                          /* sin telemetria en MANUAL no se usa */

    s_tempTenths = Ntc_TempTenths();

    ev = Ntc_PollEvent();
    if (ev == NTC_EVT_FAULT) {
        warn_line("# WARN NTC sin lectura valida: se usa 20.0 C");
    } else if (ev == NTC_EVT_RECOVERED) {
        warn_line("# INFO NTC recuperado");
    } else {
        /* sin cambios */
    }

    hr = Hcsr04_Poll(&us);
    if (hr == HC_ECHO) {
        s_distTenths = Sonic_DistTenths(us, s_tempTenths);
    } else if (hr == HC_NOECHO) {
        s_distTenths = -1;
    } else {
        /* sin medida nueva */
    }
    if (hr != HC_NONE) {
        Dac_SetDistanceTenths(s_distTenths);    /* voltaje proporcional a la distancia (DAC-01) */
#if APP_TELEMETRY_MAN
        if (s_mode == SONAR_MAN) {
            (void)send_d_line(now, Stepper_AngleTenths());      /* telemetria continua en MANUAL */
        }
#endif
        check_no_echo(hr);
    }
#if APP_DEBUG
    if (hr == HC_ECHO) {
        s_dbgUs = us;
    } else if (hr == HC_NOECHO) {
        s_dbgUs = 0U;
    } else {
        /* sin medida nueva */
    }
#endif
    return hr != HC_NONE;
}

/* ---------------- Barrido ---------------- */

#if APP_DEBUG
static void scan_note(const char *text, uint32_t now)
{
    char   buf[APP_LINE_OUT_MAX];
    FmtOut o;

    Fmt_Init(&o, buf, (uint16_t)(APP_LINE_OUT_MAX - 1U));
    Fmt_Str(&o, text);
    Fmt_U32(&o, now);
    Fmt_Terminate(&o);
    debug_line(buf, "");
}
#endif

/* Un paso de la maquina del barrido por cada vuelta del bucle. 'fresh' es verdadero cuando termino
 * una medida nueva en esta vuelta.
 *
 * La medida de cada punto tiene que empezar con el eje quieto. Una medida dura como mucho
 * HC_TIMEOUT_MS y SCAN_SETTLE_MS es mayor: toda medida que termine despues de la espera ya
 * empezo con el eje en el punto. Las que terminan durante la espera se descartan. */
static void scan_service(uint32_t now, bool fresh)
{
    switch (s_scan) {
    case SCAN_HOME:
    case SCAN_RETURN:
        if (Stepper_AtTarget()) {
            s_scanAng = 0;
            s_scanT = now + SCAN_SETTLE_MS;
            s_scan = SCAN_SETTLE;
#if APP_DEBUG
            scan_note("# SWEEP START ms=", now);
#endif
        }
        break;
    case SCAN_MOVE:
        if (Stepper_AtTarget()) {
            s_scanT = now + SCAN_SETTLE_MS;
            s_scan = SCAN_SETTLE;
        }
        break;
    case SCAN_SETTLE:
        if ((int32_t)(now - s_scanT) >= 0) {
            s_scan = SCAN_WAIT;
        }
        break;
    case SCAN_WAIT:
        if (fresh && send_d_line(now, s_scanAng)) {
            if (s_scanAng >= APP_ANG_MAX_TENTHS) {
#if APP_DEBUG
                scan_note("# SWEEP END ms=", now);
#endif
                Stepper_GoToTenths(0);
                s_scan = SCAN_RETURN;
            } else {
                s_scanAng += SCAN_STEP_TENTHS;
                Stepper_GoToTenths(s_scanAng);
                s_scan = SCAN_MOVE;
            }
        }
        break;
    default:                            /* SCAN_OFF */
        break;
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

/* Alarma (solo en modo ALARMA). Suena en cuanto hay una distancia valida por debajo del umbral. Se
 * apaga cuando ALARM_OFF_CONFIRM lecturas seguidas estan ALARM_HYST_TENTHS por encima del umbral o
 * sin eco: una mano justo en el borde del umbral no hace tartamudear el tono. Salir del modo
 * ALARMA lo apaga al instante. 'fresh' es verdadero si termino una medida nueva en esta vuelta. */
static void update_alarm(bool fresh)
{
    bool    on = s_alarmOn;
    int32_t limit = (s_thrCm * 10) + (s_alarmOn ? ALARM_HYST_TENTHS : 0);
    bool    near = (s_distTenths >= 0) && (s_distTenths < limit);

    if (s_mode != SONAR_ALARM) {
        on = false;
        s_offCount = 0U;
    } else if (!s_alarmOn) {
        on = near;
        s_offCount = 0U;
    } else if (near) {
        s_offCount = 0U;
    } else if (fresh) {
        s_offCount++;
        if (s_offCount >= ALARM_OFF_CONFIRM) {
            on = false;
        }
    } else {
        /* sin medida nueva: se sigue esperando */
    }

    if (on != s_alarmOn) {
        s_alarmOn = on;
        s_offCount = 0U;
        if (on) {
            Dac_ToneOn();
        } else {
            Dac_ToneOff();
        }
#if APP_DEBUG
        debug_line(on ? "# ALARM ON" : "# ALARM OFF", "");
#endif
    }
}

/* Color del LED: rojo parpadeando en FALLA, rojo fijo con la alarma activa, amarillo si algo
 * esta degradado (sin eco, NTC o LCD en falla) y verde si todo esta normal. */
static RgbColor pick_color(uint32_t now)
{
    if (s_mode == SONAR_FAIL) {
        return (((now / APP_BLINK_MS) & 1U) == 0U) ? RGB_RED : RGB_OFF;
    }
    if (s_alarmOn) {
        return RGB_RED;
    }
    if ((s_distTenths < 0) || Ntc_IsFault() || (Lcd_GetState() == LCD_FAILED)) {
        return RGB_YELLOW;
    }
    return RGB_GREEN;
}

/* Entero de 0 a 999 con tres cifras: 5 -> "005". */
static void put_int3(FmtOut *o, int32_t v)
{
    if (v < 0) {
        v = 0;
    }
    if (v > 999) {
        v = 999;
    }
    Fmt_Char(o, (char)('0' + (v / 100)));
    Fmt_Char(o, (char)('0' + ((v / 10) % 10)));
    Fmt_Char(o, (char)('0' + (v % 10)));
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
    } else if (s_mode == SONAR_ALARM) {
        /* En ALARMA se ve el umbral que fija el potenciometro: "ALM ANG:090 <050" */
        Fmt_Str(&o, "ALM ANG:");
        put_int3(&o, (Stepper_AngleTenths() + 5) / 10);
        Fmt_Str(&o, " <");
        put_int3(&o, s_thrCm);
    } else {
        Fmt_Str(&o, (s_mode == SONAR_MAN) ? "MAN" : "SCN");
        Fmt_Str(&o, " ANG:");
        Fmt_Tenths(&o, Stepper_AngleTenths(), 3U);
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

    Rgb_Set(pick_color(now));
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
    s_thrCm = APP_THR_DEFAULT_CM;
    s_alarmOn = false;
    s_offCount = 0U;
    s_noEchoRun = 0U;
    s_scan = SCAN_OFF;
    s_scanAng = 0;
    s_scanT = 0U;
    s_tempTenths = APP_TEMP_DEFAULT_TENTHS;
    s_distTenths = -1;
    s_msgText = 0;
    entry_clear();

    Line_Init(&s_line);
    Console_Init();         /* USART2: recepcion por interrupcion y cola de transmision */
    s_rxFaults = Console_RxFaultCount();
    Keypad_Init();
    Lcd_Init();
    Analog_Init();          /* ADC1 + DMA: potenciometro y NTC */
    Pot_Init();
    Dac_Init();             /* DAC1 + TIM2 + DMA: voltaje y tono */
    Ntc_Init();
    Hcsr04_Init();          /* TIM3 en captura y TRIG en bajo */
    Stepper_Init();         /* TIM7: ritmo del motor; bobinas apagadas, posicion actual = 0 grados */
    Sw2_Init();
    Rgb_Init();
#if APP_DEBUG
    s_lcdSeen = LCD_INIT;
    s_tDbg = now;
    s_dbgUs = 0U;
#endif
    ui_refresh(now);
}

void App_Loop(void)
{
    uint32_t now = Tick_Ms();
    char     k;
    bool     fresh;

    Console_Service();
    Stepper_Service();

    if (Sw2_Poll(now)) {
#if APP_DEBUG
        debug_line("# SW2", "");
#endif
        set_mode(SONAR_FAIL);           /* paro de emergencia: motor detenido y estado FALLA */
    }

    /* Tarea de 1 ms: una fila del teclado y, como maximo, una transferencia del LCD. */
    if (Sched_Due(&s_t1ms, APP_TICK_MS_PERIOD, now) != 0U) {
        Keypad_Service();
        Lcd_Service();
        Ntc_Service(now);
        Pot_Service(now);
        Hcsr04_Service(now);
    }

    s_thrCm = Pot_ThresholdCm();
    fresh = serve_sensors(now);
    scan_service(now, fresh);
    update_alarm(fresh);

    while (Keypad_GetKey(&k)) {
        handle_key(k, now);
    }

    serve_console(now);

    if (Sched_Due(&s_tUi, APP_UI_PERIOD_MS, now) != 0U) {
        ui_refresh(now);
    }

#if APP_DEBUG
    /* LCD_INIT no se informa ni se recuerda: con el LCD en falla, cada reintento pasa por INIT y
     * volveria a avisar FAILED una vez por segundo. Asi FAILED sale una sola vez hasta que haya READY. */
    {
        LcdState st = Lcd_GetState();

        if ((st != LCD_INIT) && (st != s_lcdSeen)) {
            s_lcdSeen = st;
            if (st == LCD_READY) {
                debug_line("# LCD READY", (Lcd_GetAddr() == LCD_ADDR_A) ? " 0x27" : " 0x3F");
            } else {
                debug_line("# LCD FAILED", "");
            }
        }
    }

    /* Una vez por segundo: ancho del ultimo eco y promedio crudo del NTC (para calibrar). */
    if (Sched_Due(&s_tDbg, 1000U, now) != 0U) {
        char   buf[APP_LINE_OUT_MAX];
        FmtOut o;

        Fmt_Init(&o, buf, (uint16_t)(APP_LINE_OUT_MAX - 1U));
        Fmt_Str(&o, "# HC us=");
        Fmt_U32(&o, s_dbgUs);
        Fmt_Str(&o, " ntc=");
        Fmt_U32(&o, Ntc_RawMean());
        Fmt_Str(&o, " pot=");
        Fmt_U32(&o, Pot_RawMean());
        Fmt_Str(&o, " thr=");
        Fmt_U32(&o, (uint32_t)s_thrCm);
        Fmt_Terminate(&o);
        debug_line(buf, "");
    }
#endif
}
