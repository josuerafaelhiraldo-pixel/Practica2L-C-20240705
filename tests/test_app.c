#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include "app.h"
#include "app_config.h"
#include "lcd.h"
#include "console.h"
#include "tick.h"
#include "i2c.h"
#include "main.h"
#include "hcsr04.h"
#include "ntc.h"
#include "analog.h"
#include "stepper.h"
#include "pot.h"
#include "dacout.h"
#include "sw2.h"
#include "rgb.h"

GPIO_TypeDef sim_GPIOA, sim_GPIOB, sim_GPIOC;
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FALLA l.%d: %s\n", __LINE__, #c); fails++; } } while (0)

void HAL_I2C_MasterTxCpltCallback(I2C_HandleTypeDef *hi2c);
void HAL_I2C_ErrorCallback(I2C_HandleTypeDef *hi2c);

#include "sim_lcd.inc"

/* ---- teclado simulado ---- */
static int rowLevel[4] = {1,1,1,1};
static GPIO_TypeDef *const rp[4] = { KP_R1_GPIO_Port, KP_R2_GPIO_Port, KP_R3_GPIO_Port, KP_R4_GPIO_Port };
static const uint16_t rpin[4] = { KP_R1_Pin, KP_R2_Pin, KP_R3_Pin, KP_R4_Pin };
static GPIO_TypeDef *const cp[4] = { KP_C1_GPIO_Port, KP_C2_GPIO_Port, KP_C3_GPIO_Port, KP_C4_GPIO_Port };
static const uint16_t cpin[4] = { KP_C1_Pin, KP_C2_Pin, KP_C3_Pin, KP_C4_Pin };
static uint32_t now_ms;
static int pressR = -1, pressC = -1;
void HAL_GPIO_WritePin(GPIO_TypeDef *p, uint16_t pin, GPIO_PinState s)
{ for (int r = 0; r < 4; r++) if (p == rp[r] && pin == rpin[r]) rowLevel[r] = (s == GPIO_PIN_SET); }
GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *p, uint16_t pin)
{
    for (int c = 0; c < 4; c++) if (p == cp[c] && pin == cpin[c])
        for (int r = 0; r < 4; r++) if (rowLevel[r] == 0 && r == pressR && c == pressC) return GPIO_PIN_RESET;
    return GPIO_PIN_SET;
}

/* ---- tick y consola falsos ---- */
void     Tick_Init(void) {}
uint32_t Tick_Ms(void) { return now_ms; }
static char txbuf[8192]; static int ntx;
static uint8_t rxq[512]; static int rxh, rxt;
void Console_Init(void) {}
void Console_Service(void) {}
bool Console_ReadByte(uint8_t *b) { if (rxh == rxt) return false; *b = rxq[rxt++]; return true; }
bool Console_WriteBytes(const uint8_t *p, uint16_t n) { if (ntx + n >= (int)sizeof txbuf) return false; memcpy(&txbuf[ntx], p, n); ntx += n; txbuf[ntx] = 0; return true; }
bool Console_Write(const char *s) { return Console_WriteBytes((const uint8_t *)s, (uint16_t)strlen(s)); }
uint16_t Console_TxFree(void) { return 512; }
uint32_t Console_RxFaultCount(void) { return 0; }
void Console_GetStats(ConsoleStats *o) { (void)o; }

/* ---- sensores falsos: la prueba decide que "miden" ---- */
static HcResult fk_hr = HC_NONE;
static uint32_t fk_us;
static int32_t  fk_temp = 200;
static NtcEvent fk_evt = NTC_EVT_NONE;
static uint16_t fk_raw = 2048;
void     Analog_Init(void) {}
void     Ntc_Init(void) {}
void     Ntc_Service(uint32_t n) { (void)n; }
int32_t  Ntc_TempTenths(void) { return fk_temp; }
NtcEvent Ntc_PollEvent(void) { NtcEvent e = fk_evt; fk_evt = NTC_EVT_NONE; return e; }
uint16_t Ntc_RawMean(void) { return fk_raw; }
void     Hcsr04_Init(void) {}
void     Hcsr04_Service(uint32_t n) { (void)n; }
HcResult Hcsr04_Poll(uint32_t *us) { HcResult r = fk_hr; if (r == HC_ECHO) *us = fk_us; fk_hr = HC_NONE; return r; }

/* ---- motor, SW2 y LED falsos ---- */
static int32_t fk_ang;              /* angulo "real" del eje */
static bool    fk_follow = true;    /* el eje llega al destino al instante */
static int32_t fk_goto = -1;        /* ultimo destino pedido */
static int     fk_stops;            /* cuantas veces se pidio parar */
static bool    fk_sw2;              /* SW2 pulsado: se avisa una vez */
static RgbColor fk_color = RGB_OFF;
static bool    fk_ntcFault;
void     Stepper_Init(void) { fk_ang = 0; fk_goto = -1; fk_stops = 0; }
void     Stepper_Service(void) {}
void     Stepper_GoToTenths(int32_t a) { fk_goto = a; if (fk_follow) fk_ang = a; }
void     Stepper_Stop(void) { fk_stops++; }
int32_t  Stepper_AngleTenths(void) { return fk_ang; }
bool     Stepper_Busy(void) { return false; }
bool     Stepper_AtTarget(void) { return true; }
void     Sw2_Init(void) {}
bool     Sw2_Poll(uint32_t n) { (void)n; bool r = fk_sw2; fk_sw2 = false; return r; }
void     Rgb_Init(void) { fk_color = RGB_OFF; }
void     Rgb_Set(RgbColor c) { fk_color = c; }
bool     Ntc_IsFault(void) { return fk_ntcFault; }

/* ---- potenciometro y DAC falsos ---- */
static int32_t  fk_thr = 50;        /* umbral que da el potenciometro */
static uint16_t fk_potRaw = 2048;
static bool     fk_tone;
static int      fk_toneOn, fk_toneOff;
static int32_t  fk_dacDist = -999;
void     Pot_Init(void) {}
void     Pot_Service(uint32_t n) { (void)n; }
int32_t  Pot_ThresholdCm(void) { return fk_thr; }
uint16_t Pot_RawMean(void) { return fk_potRaw; }
void     Dac_Init(void) {}
void     Dac_SetDistanceTenths(int32_t d) { fk_dacDist = d; }
void     Dac_ToneOn(void) { fk_tone = true; fk_toneOn++; }
void     Dac_ToneOff(void) { fk_tone = false; fk_toneOff++; }
bool     Dac_ToneIsOn(void) { return fk_tone; }

static void step(void)
{
    now_ms++; now_us = (long)now_ms * 1000;
    isr_phase();
    App_Loop();
}
static void run(int ms) { for (int i = 0; i < ms; i++) step(); }
/* n medidas seguidas, una cada 10 ms (la alarma cuenta medidas, no tiempo) */
static void hcn(HcResult r, uint32_t us, int n) { for (int i = 0; i < n; i++) { fk_hr = r; fk_us = us; run(10); } run(120); }
static void press(char key)
{
    const char *map = "123A456B789C*0#D"; const char *p = strchr(map, key);
    int idx = (int)(p - map); pressR = idx / 4; pressC = idx % 4; run(80); pressR = pressC = -1; run(80);
}
static void uart(const char *s) { for (; *s; s++) rxq[rxh++] = (uint8_t)*s; run(20); }
static const char *take(void) { static char t[8192]; strcpy(t, txbuf); ntx = 0; txbuf[0] = 0; return t; }

#if APP_DEBUG
/* Con APP_DEBUG = 1 el programa agrega lineas '#'. Se prueba aparte: las pruebas normales
 * comparan la salida de la UART exacta, sin esas lineas. */
static int count_str(const char *hay, const char *needle)
{
    int n = 0;
    for (const char *p = hay; (p = strstr(p, needle)) != NULL; p++) n++;
    return n;
}
static int debug_scenarios(void)
{
    const char *g;

    /* LCD ausente: FAILED sale una sola vez aunque se reintente cada segundo */
    hw_reset(0);
    App_Init();
    run(6000);
    g = take();
    printf("LCD ausente, 6 s: FAILED x%d, READY x%d, informes de sensores x%d\n",
           count_str(g, "# LCD FAILED"), count_str(g, "# LCD READY"), count_str(g, "# HC us="));
    CHECK(count_str(g, "# LCD FAILED") == 1);
    CHECK(count_str(g, "# LCD READY") == 0);
    CHECK(count_str(g, "# HC us=") >= 5 && count_str(g, "# HC us=") <= 7);
    CHECK(strstr(g, "# HC us=0 ntc=2048 pot=2048 thr=50\r\n") != NULL);

    /* aparece el modulo: READY una sola vez */
    devAddr = 0x27;
    run(4000);
    g = take();
    printf("modulo conectado: READY x%d, FAILED x%d\n", count_str(g, "# LCD READY 0x27"), count_str(g, "# LCD FAILED"));
    CHECK(count_str(g, "# LCD READY 0x27") == 1);
    CHECK(count_str(g, "# LCD FAILED") == 0);

    /* se desconecta otra vez: un solo FAILED mas. El LCD solo escribe cuando algo cambia en
     * pantalla, asi que se cambia el angulo para que haya una escritura que falle. */
    devAddr = 0;
    uart("GOTO 100\r\n");
    run(6000);
    g = take();
    printf("modulo desconectado: FAILED x%d\n", count_str(g, "# LCD FAILED"));
    CHECK(count_str(g, "# LCD FAILED") == 1);
    CHECK(count_str(g, "# LCD READY") == 0);

    /* informe del eco y del NTC */
    fk_hr = HC_ECHO; fk_us = 1166; fk_raw = 1900;
    run(1100);
    g = take();
    CHECK(strstr(g, "# HC us=1166 ntc=1900 pot=2048 thr=50\r\n") != NULL);

    /* SW2: una linea de comentario y el sistema entra en FALLA */
    fk_sw2 = true; run(3);
    g = take();
    CHECK(strstr(g, "# SW2\r\n") != NULL);

    /* el aviso de falla del NTC sale aunque sea depuracion: ver ALERTAS en la prueba normal */
    fk_evt = NTC_EVT_FAULT; run(5);
    g = take();
    CHECK(strstr(g, "# WARN NTC sin lectura valida: se usa 20.0 C\r\n") != NULL);

    printf(fails ? "RESULTADO app (depuracion): %d fallas\n" : "RESULTADO app (depuracion): todo bien (%d fallas)\n", fails);
    return fails != 0;
}
#endif

int main(void)
{
#if APP_DEBUG
    return debug_scenarios();
#endif
    hw_reset(0x27);
    App_Init();

    /* PA-1: bienvenida y MANUAL en menos de 3 s */
    run(200);
    printf("PA-1 a los 200 ms: [%.16s] / [%.16s]\n", &ddram[0], &ddram[0x40]);
    CHECK(!strncmp(&ddram[0], "   SonarStep    ", 16));
    run(1000);
    printf("PA-1 a los 1200 ms: [%.16s] / [%.16s]\n", &ddram[0], &ddram[0x40]);
    CHECK(disp_is("MAN ANG:000.0", "D:---.-cm T:20.0"));

    /* PA-2: A 1 3 5 # */
    press('A'); press('1'); press('3');
    CHECK(disp_is("MAN SET:13_", "D:---.-cm T:20.0"));
    press('5');
    CHECK(disp_is("MAN SET:135_", "D:---.-cm T:20.0"));
    press('#');
    printf("PA-2: [%.16s]\n", &ddram[0]);
    CHECK(disp_is("MAN ANG:135.0", "D:---.-cm T:20.0"));

    /* modos con teclas */
    press('B'); CHECK(disp_is("SCN ANG:000.0", "D:---.-cm T:20.0"));      /* el barrido empieza yendo a 0 grados */
    press('C'); CHECK(disp_is("ALM ANG:000 <050", "D:---.-cm T:20.0"));
    press('A'); CHECK(disp_is("MAN ANG:000.0", "D:---.-cm T:20.0"));
    press('1'); press('3'); press('5'); press('#'); CHECK(disp_is("MAN ANG:135.0", "D:---.-cm T:20.0"));
    /* borrar con * y valor fuera de rango */
    press('9'); press('9'); press('*'); CHECK(disp_is("MAN ANG:135.0", "D:---.-cm T:20.0"));
    press('9'); press('9'); press('9'); press('#');
    CHECK(disp_is("VALOR 0 A 180", "D:---.-cm T:20.0"));
    run(1300); CHECK(disp_is("MAN ANG:135.0", "D:---.-cm T:20.0"));
    press('1'); press('8'); press('0'); press('#'); CHECK(disp_is("MAN ANG:180.0", "D:---.-cm T:20.0"));
    press('1'); press('2'); press('3'); press('4'); CHECK(disp_is("MAN SET:123_", "D:---.-cm T:20.0")); /* el cuarto digito se ignora */
    press('*');
    press('#'); CHECK(disp_is("MAN ANG:180.0", "D:---.-cm T:20.0"));  /* # sin digitos no cambia nada */
    press('D'); CHECK(disp_is("MAN ANG:180.0", "D:---.-cm T:20.0"));

    /* UART */
    take();
    uart("GOTO 135\r\n"); CHECK(!strcmp(take(), "OK\r\n")); run(300); CHECK(disp_is("MAN ANG:135.0", "D:---.-cm T:20.0"));
    uart("MEAS\r\n");     { char exp[80]; snprintf(exp, sizeof exp, "D,%u,135.0,---,20.0\r\nOK\r\n", (unsigned)now_ms - 20 + 0); const char *g = take();
                            CHECK(!strncmp(g, "D,", 2) && strstr(g, ",135.0,---,20.0\r\nOK\r\n") != NULL); (void)exp; printf("MEAS -> %s", g); }
    uart("TEMP\r\n");     CHECK(!strcmp(take(), "T,20.0,343.4\r\nOK\r\n"));
    uart("STATUS\r\n");   CHECK(!strcmp(take(), "S,MAN,135.0,50,20.0\r\nOK\r\n"));
    uart("MODE SCAN\r\n"); CHECK(!strcmp(take(), "OK\r\n")); run(150); CHECK(disp_is("SCN ANG:000.0", "D:---.-cm T:20.0"));
    uart("STATUS\r\n");   CHECK(!strcmp(take(), "S,SCAN,0.0,50,20.0\r\nOK\r\n"));
    uart("GOTO 45\r\n");  CHECK(!strcmp(take(), "OK\r\n")); run(150); CHECK(disp_is("MAN ANG:045.0", "D:---.-cm T:20.0"));
    uart("MODE ALARM\r\n"); CHECK(!strcmp(take(), "OK\r\n"));
    uart("GOTO 200\r\n"); CHECK(!strcmp(take(), "ERR 2\r\n"));
    uart("GOTO\r\n");     CHECK(!strcmp(take(), "ERR 2\r\n"));
    uart("HOLA\r\n");     CHECK(!strcmp(take(), "ERR 1\r\n"));
    uart("mode man\r\n"); CHECK(!strcmp(take(), "ERR 1\r\n"));
    uart("\r\n");         CHECK(!strcmp(take(), ""));                       /* linea vacia: sin respuesta */
    uart("STOP\r\n");     CHECK(!strcmp(take(), "OK\r\n")); run(150); CHECK(disp_is("FALLA  * = RESET", "D:---.-cm T:20.0"));
    uart("MODE MAN\r\n"); CHECK(!strcmp(take(), "ERR 2\r\n"));
    uart("GOTO 10\r\n");  CHECK(!strcmp(take(), "ERR 2\r\n"));
    press('A');           CHECK(disp_is("FALLA  * = RESET", "D:---.-cm T:20.0"));   /* en FALLA solo sirve * */
    uart("RESET\r\n");    CHECK(!strcmp(take(), "OK\r\n")); run(150); CHECK(disp_is("MAN ANG:045.0", "D:---.-cm T:20.0"));
    uart("STOP\r\n"); take(); run(150); press('*'); CHECK(disp_is("MAN ANG:045.0", "D:---.-cm T:20.0"));
    uart("RESET\r\n");    CHECK(!strcmp(take(), "OK\r\n"));                 /* RESET fuera de FALLA no hace dano */
    uart("MEAS\nTEMP\n"); CHECK(strstr(take(), "T,20.0,343.4\r\nOK\r\n") != NULL);     /* LF solo tambien sirve */
    uart("12345678901234567890123456789012345\r\n"); CHECK(!strcmp(take(), "ERR 1\r\n"));  /* linea muy larga */


    /* ---- Sensores: distancia compensada por temperatura y aviso del NTC ---- */
    take();
    fk_hr = HC_ECHO; fk_us = 1166; fk_temp = 200;
    run(150);
    CHECK(disp_is("MAN ANG:045.0", "D: 20.0cm T:20.0"));                 /* 1166 us a 20 C = 20,0 cm */
    uart("MEAS\r\n");   { const char *g = take(); CHECK(strstr(g, ",45.0,20.0,20.0\r\nOK\r\n") != NULL); printf("MEAS -> %s", g); }

    fk_hr = HC_ECHO; fk_us = 1166; fk_temp = 300;                         /* mas calor: el sonido va mas rapido */
    run(150);
    CHECK(disp_is("MAN ANG:045.0", "D: 20.4cm T:30.0"));
    printf("1166 us: 20 C -> 20,0 cm; 30 C -> 20,4 cm\n");

    fk_hr = HC_ECHO; fk_us = 23000; fk_temp = 200;
    run(150);
    CHECK(disp_is("MAN ANG:045.0", "D:394.9cm T:20.0"));

    fk_hr = HC_ECHO; fk_us = 150; fk_temp = 200;
    run(150);
    CHECK(disp_is("MAN ANG:045.0", "D:  2.6cm T:20.0"));                  /* rellena con espacios a 5 caracteres */

    fk_hr = HC_NOECHO;
    run(150);
    CHECK(disp_is("MAN ANG:045.0", "D:---.-cm T:20.0"));
    uart("MEAS\r\n");   CHECK(strstr(take(), ",45.0,---,20.0\r\nOK\r\n") != NULL);

    fk_hr = HC_ECHO; fk_us = 1166; fk_temp = 200;                         /* el eco vuelve */
    run(150);
    CHECK(disp_is("MAN ANG:045.0", "D: 20.0cm T:20.0"));

    take();
    fk_evt = NTC_EVT_FAULT; fk_temp = 200;                                /* el NTC falla: aviso una sola vez */
    run(20);
    { const char *g = take(); CHECK(!strcmp(g, "# WARN NTC sin lectura valida: se usa 20.0 C\r\n")); printf("aviso: %s", g); }
    run(200);
    CHECK(!strcmp(take(), ""));
    uart("TEMP\r\n");   CHECK(!strcmp(take(), "T,20.0,343.4\r\nOK\r\n"));

    fk_evt = NTC_EVT_RECOVERED; fk_temp = 235;
    run(20);
    CHECK(!strcmp(take(), "# INFO NTC recuperado\r\n"));
    uart("TEMP\r\n");   CHECK(!strcmp(take(), "T,23.5,345.5\r\nOK\r\n"));
    run(150);
    CHECK(disp_is("MAN ANG:045.0", "D: 20.0cm T:23.5"));                  /* la distancia ya medida no se recalcula */

    /* ---- Motor: los comandos y el teclado llegan al motor; la pantalla muestra el angulo real ---- */
    take();
    fk_follow = true;
    uart("GOTO 45\r\n");   take();
    CHECK(fk_goto == 450);
    uart("GOTO 90.5\r\n"); take();
    CHECK(fk_goto == 905);
    press('A'); press('1'); press('3'); press('5'); press('#');
    CHECK(fk_goto == 1350);
    printf("A 1 3 5 # -> el motor recibe %d decimas\n", (int)fk_goto);
    press('2'); press('0'); press('0'); press('#');
    CHECK(fk_goto == 1350);                                    /* fuera de rango: el motor no recibe nada */
    run(1300);                                                 /* el aviso VALOR 0 A 180 se va solo */

    fk_follow = false; fk_ang = 300;                           /* el eje todavia va por los 30 grados */
    uart("GOTO 90\r\n"); take();
    CHECK(fk_goto == 900);
    run(150);
    CHECK(disp_is("MAN ANG:030.0", "D: 20.0cm T:23.5"));      /* la pantalla muestra donde esta, no donde va */
    uart("STATUS\r\n"); CHECK(!strcmp(take(), "S,MAN,30.0,50,23.5\r\nOK\r\n"));
    uart("MEAS\r\n");   CHECK(strstr(take(), ",30.0,20.0,23.5\r\nOK\r\n") != NULL);
    fk_ang = 900; run(150);
    CHECK(disp_is("MAN ANG:090.0", "D: 20.0cm T:23.5"));
    fk_follow = true;

    /* ---- STOP y SW2 detienen el motor y entran en FALLA ---- */
    fk_stops = 0;
    uart("STOP\r\n"); CHECK(!strcmp(take(), "OK\r\n"));
    CHECK(fk_stops == 1);
    run(150); CHECK(disp_is("FALLA  * = RESET", "D: 20.0cm T:23.5"));
    press('*'); run(150); CHECK(disp_is("MAN ANG:090.0", "D: 20.0cm T:23.5"));
    fk_stops = 0;
    fk_sw2 = true; run(2);                                     /* en la propia vuelta siguiente */
    CHECK(fk_stops == 1);
    run(150); CHECK(disp_is("FALLA  * = RESET", "D: 20.0cm T:23.5"));
    uart("STATUS\r\n"); CHECK(!strcmp(take(), "S,FAIL,90.0,50,23.5\r\nOK\r\n"));
    uart("RESET\r\n"); CHECK(!strcmp(take(), "OK\r\n"));
    run(150); CHECK(disp_is("MAN ANG:090.0", "D: 20.0cm T:23.5"));
    printf("SW2 -> motor detenido (%d), FALLA, y RESET la deja en MAN\n", fk_stops);

    /* ---- LED RGB: verde normal, amarillo degradado, rojo en alarma y parpadeo rojo en FALLA ---- */
    fk_hr = HC_ECHO; fk_us = 1166; fk_temp = 200; fk_ntcFault = false;
    uart("MODE MAN\r\n"); take();
    run(150); CHECK(fk_color == RGB_GREEN);
    fk_hr = HC_NOECHO; run(150); CHECK(fk_color == RGB_YELLOW);                 /* sin eco */
    fk_hr = HC_ECHO; fk_us = 1166; run(150); CHECK(fk_color == RGB_GREEN);
    fk_ntcFault = true; run(150); CHECK(fk_color == RGB_YELLOW);                /* NTC en falla */
    fk_ntcFault = false; run(150); CHECK(fk_color == RGB_GREEN);
    uart("MODE ALARM\r\n"); take();
    run(150); CHECK(fk_color == RGB_RED);                                       /* 20 cm < umbral de 50 cm */
    hcn(HC_ECHO, 4660, ALARM_OFF_CONFIRM); CHECK(fk_color == RGB_GREEN);        /* ~80 cm: se apaga la alarma tras 3 medidas */
    hcn(HC_ECHO, 2900, 1); CHECK(fk_color == RGB_RED);                          /* 49,8 cm: justo bajo el umbral */
    hcn(HC_ECHO, 2915, 5); CHECK(fk_color == RGB_RED);                          /* 50,05 cm: sigue sonando (histeresis de 1 cm) */
    hcn(HC_ECHO, 3000, ALARM_OFF_CONFIRM - 1); CHECK(fk_color == RGB_RED);      /* 51,5 cm: dos medidas no bastan */
    hcn(HC_ECHO, 3000, 1); CHECK(fk_color == RGB_GREEN);                        /* a la tercera se apaga */
    uart("MODE MAN\r\n"); take();
    fk_hr = HC_ECHO; fk_us = 1166; run(150); CHECK(fk_color == RGB_GREEN);      /* en MAN no hay alarma */
    {
        int red = 0, off = 0;
        uart("STOP\r\n"); take(); run(150);
        for (int i = 0; i < 2000; i++) { run(1); if (i % 50 == 0) { if (fk_color == RGB_RED) red++; else if (fk_color == RGB_OFF) off++; else CHECK(0); } }
        printf("FALLA: LED rojo %d veces y apagado %d veces en 2 s (parpadeo)\n", red, off);
        CHECK(red > 10 && off > 10);
    }
    uart("RESET\r\n"); take(); run(150);
    CHECK(fk_color == RGB_GREEN);

    /* ---- Potenciometro y DAC: umbral, voltaje y tono ---- */
    take();
    uart("MODE MAN\r\n"); take();
    fk_hr = HC_ECHO; fk_us = 1166; fk_temp = 200; run(150);
    CHECK(fk_dacDist == 200);                                  /* 20,0 cm -> el DAC recibe 200 decimas (2,00 V) */
    fk_hr = HC_ECHO; fk_us = 23000; run(150);
    CHECK(fk_dacDist == 3949);                                 /* 394,9 cm: el DAC lo recorta a 3,0 V */
    fk_hr = HC_NOECHO; run(150);
    CHECK(fk_dacDist == -1);                                   /* sin eco: 0 V */
    printf("el DAC recibe 200 decimas a 20,0 cm, 3949 a 394,9 cm y -1 sin eco\n");

    fk_thr = 100; run(20);
    uart("STATUS\r\n"); CHECK(strstr(take(), ",100,20.0\r\nOK\r\n") != NULL);   /* STATUS informa el umbral del potenciometro */

    /* en MAN y SCAN no hay alarma aunque el objeto este cerca */
    fk_toneOn = fk_toneOff = 0;
    fk_hr = HC_ECHO; fk_us = 1166; run(150);
    CHECK(!fk_tone && fk_toneOn == 0);
    uart("MODE SCAN\r\n"); take(); fk_hr = HC_ECHO; fk_us = 1166; run(150);
    CHECK(!fk_tone && fk_toneOn == 0);

    /* ALARMA: a 20 cm con umbral de 100 cm suena una sola vez, y la pantalla muestra el umbral */
    uart("MODE ALARM\r\n"); take();
    fk_hr = HC_ECHO; fk_us = 1166; run(150);
    CHECK(fk_tone && fk_toneOn == 1 && fk_color == RGB_RED);
    CHECK(disp_is("ALM ANG:000 <100", "D: 20.0cm T:20.0"));
    fk_hr = HC_ECHO; fk_us = 1170; run(150);                   /* otra medida bajo el umbral: no se repite la orden */
    CHECK(fk_toneOn == 1);
    printf("ALARMA a 20 cm con umbral 100: tono encendido una vez, LED rojo\n");

    /* al alejarla se apaga, con 1 cm de histeresis */
    hcn(HC_ECHO, 5830, 6); run(150);                           /* ~100,1 cm: todavia dentro de la histeresis */
    CHECK(fk_tone);
    hcn(HC_ECHO, 5950, ALARM_OFF_CONFIRM);                     /* ~102,2 cm, tres medidas seguidas */
    CHECK(!fk_tone && fk_toneOff == 1 && fk_color == RGB_GREEN);
    printf("al alejarla a 102 cm el tono se apaga\n");

    /* cambia el umbral con el potenciometro: ahora 102 cm si esta bajo el nuevo */
    fk_thr = 150; run(150);
    CHECK(fk_tone);
    CHECK(disp_is("ALM ANG:000 <150", "D:102.2cm T:20.0"));

    /* sin eco en ALARMA: no suena */
    hcn(HC_NOECHO, 0, 1); CHECK(fk_tone);                      /* un solo corte de eco no apaga el tono */
    hcn(HC_NOECHO, 0, 1); CHECK(fk_tone);
    hcn(HC_NOECHO, 0, 1); CHECK(!fk_tone);                     /* a la tercera sin eco se apaga */
    CHECK(fk_color == RGB_YELLOW);
    fk_hr = HC_ECHO; fk_us = 1166; run(150);
    CHECK(fk_tone);

    /* salir de ALARMA, entrar en FALLA o pulsar SW2 apagan el tono */
    press('A'); run(20);
    CHECK(!fk_tone);
    press('C'); run(150); CHECK(fk_tone);
    uart("STOP\r\n"); take(); run(20);
    CHECK(!fk_tone);
    uart("RESET\r\n"); take(); uart("MODE ALARM\r\n"); take(); fk_hr = HC_ECHO; fk_us = 1166; run(150);
    CHECK(fk_tone);
    fk_sw2 = true; run(3);
    CHECK(!fk_tone);
    uart("RESET\r\n"); take();
    fk_thr = 50; fk_hr = HC_ECHO; fk_us = 1166; run(150);

    printf("violaciones del LCD simulado: %d  arranques dobles: %d\n", viol, doubleStart);
    CHECK(viol == 0); CHECK(doubleStart == 0);
    printf(fails ? "RESULTADO app: %d fallas\n" : "RESULTADO app: todo bien (%d fallas)\n", fails);
    return fails != 0;
}
