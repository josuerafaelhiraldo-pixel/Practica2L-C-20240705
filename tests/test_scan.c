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

/* ---- sensor falso: mide cada 60 ms, con el eco listo 25 ms despues del disparo (como el real) ----
 * El valor sale de donde estaba el eje en el instante del disparo: si el barrido usara una medida
 * que empezo antes de llegar al punto, el valor seria el del punto anterior y la prueba fallaria. */
typedef enum { SCENE_NONE = 0, SCENE_FLAT, SCENE_OBJECTS } Scene;
static Scene    scene = SCENE_FLAT;
static HcResult fk_hr = HC_NONE;
static uint32_t fk_us;
static bool     hc_pending;
static unsigned hc_count;           /* medidas terminadas hasta ahora */
static uint32_t hc_trig_t;
static int32_t  hc_trig_ang;
static int32_t  fk_temp = 200;
static NtcEvent fk_evt = NTC_EVT_NONE;
#define ECHO_50CM 2900U             /* ~49,8 cm a 20 C */
#define FLAT_US   1166U             /* 20,0 cm a 20 C */

static uint32_t echo_for(int32_t angTenths)
{
    if (scene == SCENE_NONE) return 0;
    if (scene == SCENE_FLAT) return FLAT_US;
    /* tres objetos de +-5 grados alrededor de 30, 90 y 150 */
    if ((angTenths >= 250 && angTenths <= 350) || (angTenths >= 850 && angTenths <= 950) ||
        (angTenths >= 1450 && angTenths <= 1550)) return ECHO_50CM;
    return 0;
}
void     Analog_Init(void) {}
void     Ntc_Init(void) {}
void     Ntc_Service(uint32_t n) { (void)n; }
int32_t  Ntc_TempTenths(void) { return fk_temp; }
NtcEvent Ntc_PollEvent(void) { NtcEvent e = fk_evt; fk_evt = NTC_EVT_NONE; return e; }
uint16_t Ntc_RawMean(void) { return 2048; }
void     Hcsr04_Init(void) {}
void     Hcsr04_Service(uint32_t n)
{
    if ((n % HC_PERIOD_MS) == 0U) { hc_pending = true; hc_trig_t = n; hc_trig_ang = Stepper_AngleTenths(); }
    if (hc_pending && (uint32_t)(n - hc_trig_t) >= 25U) {
        uint32_t us = echo_for(hc_trig_ang);
        hc_pending = false;
        fk_hr = (us != 0U) ? HC_ECHO : HC_NOECHO; fk_us = us; hc_count++;
    }
}
HcResult Hcsr04_Poll(uint32_t *us) { HcResult r = fk_hr; if (r == HC_ECHO) *us = fk_us; fk_hr = HC_NONE; return r; }

/* ---- motor falso: tarda lo mismo que el real (400 pasos por segundo = 14,2 ms por grado) ---- */
static int32_t  mv_from, mv_to;
static uint32_t mv_t0, mv_t1;
static int      fk_stops;
static int32_t  fk_goto = -1;
static bool     fk_sw2;
static RgbColor fk_color = RGB_OFF;
static bool     fk_ntcFault;
int32_t Stepper_AngleTenths(void)
{
    if (now_ms >= mv_t1) return mv_to;
    return mv_from + (int32_t)(((int64_t)(mv_to - mv_from) * (int64_t)(now_ms - mv_t0)) / (int64_t)(mv_t1 - mv_t0));
}
void     Stepper_Init(void) { mv_from = mv_to = 0; mv_t0 = mv_t1 = 0; fk_goto = -1; fk_stops = 0; }
void     Stepper_Service(void) {}
void     Stepper_GoToTenths(int32_t a)
{
    int32_t cur = Stepper_AngleTenths(), d = a - cur;
    if (d < 0) d = -d;
    mv_from = cur; mv_to = a; mv_t0 = now_ms; mv_t1 = now_ms + (uint32_t)((d * 142 + 50) / 100);
    fk_goto = a;
}
void     Stepper_Stop(void) { int32_t cur = Stepper_AngleTenths(); mv_from = mv_to = cur; mv_t0 = mv_t1 = now_ms; fk_stops++; }
bool     Stepper_Busy(void) { return now_ms < mv_t1; }
bool     Stepper_AtTarget(void) { return now_ms >= mv_t1; }
void     Sw2_Init(void) {}
bool     Sw2_Poll(uint32_t n) { (void)n; bool r = fk_sw2; fk_sw2 = false; return r; }
void     Rgb_Init(void) { fk_color = RGB_OFF; }
void     Rgb_Set(RgbColor c) { fk_color = c; }
bool     Ntc_IsFault(void) { return fk_ntcFault; }

/* ---- potenciometro y DAC falsos ---- */
static int32_t  fk_thr = 50;
static bool     fk_tone;
void     Pot_Init(void) {}
void     Pot_Service(uint32_t n) { (void)n; }
int32_t  Pot_ThresholdCm(void) { return fk_thr; }
uint16_t Pot_RawMean(void) { return 2048; }
void     Dac_Init(void) {}
void     Dac_SetDistanceTenths(int32_t d) { (void)d; }
void     Dac_ToneOn(void) { fk_tone = true; }
void     Dac_ToneOff(void) { fk_tone = false; }
bool     Dac_ToneIsOn(void) { return fk_tone; }

static void step(void)
{
    now_ms++; now_us = (long)now_ms * 1000;
    isr_phase();
    App_Loop();
}
static void run(int ms) { for (int i = 0; i < ms; i++) step(); }
static void press(char key)
{
    const char *map = "123A456B789C*0#D"; const char *p = strchr(map, key);
    int idx = (int)(p - map); pressR = idx / 4; pressC = idx % 4; run(80); pressR = pressC = -1; run(80);
}
static void uart(const char *s) { for (; *s; s++) rxq[rxh++] = (uint8_t)*s; run(20); }
static const char *take(void) { static char t[8192]; strcpy(t, txbuf); ntx = 0; txbuf[ntx] = 0; return t; }

/* ---- lectura de las lineas D ---- */
typedef struct { unsigned t; double ang; bool echo; double dist; } Row;
static int parse_d(const char *buf, Row *rows, int max)
{
    int n = 0;
    for (const char *p = buf; *p && n < max; ) {
        const char *e = strstr(p, "\r\n");
        if (!e) break;
        if (!strncmp(p, "D,", 2)) {
            char tmp[64]; size_t len = (size_t)(e - p); if (len >= sizeof tmp) len = sizeof tmp - 1;
            memcpy(tmp, p, len); tmp[len] = 0;
            unsigned t; double a, tt; char dist[16];
            if (sscanf(tmp, "D,%u,%lf,%15[^,],%lf", &t, &a, dist, &tt) == 4) {
                rows[n].t = t; rows[n].ang = a; rows[n].echo = strcmp(dist, "---") != 0;
                rows[n].dist = rows[n].echo ? atof(dist) : -1; n++;
            }
        }
        p = e + 2;
    }
    return n;
}
static int count_str(const char *hay, const char *needle)
{
    int n = 0;
    for (const char *p = hay; (p = strstr(p, needle)) != NULL; p++) n++;
    return n;
}
static bool in_mode(const char *name)
{
    char want[40]; snprintf(want, sizeof want, "S,%s,", name);
    uart("STATUS\r\n");
    return strstr(take(), want) != NULL;
}

static Row rows[400];

/* avanza hasta que terminen k medidas mas (la aplicacion ya las proceso al volver) */
static void readings(unsigned k) { unsigned target = hc_count + k; for (int guard = 0; hc_count < target && guard < 5000; guard++) run(1); }

int main(void)
{
    hw_reset(0x27);
    App_Init();
    run(1300);
    take();

    /* ---- Telemetria continua en MANUAL (M3) ---- */
    scene = SCENE_FLAT;
    run(5000);
    {
        const char *g = take();
        int n = parse_d(g, rows, 400);
        printf("MANUAL, 5 s: %d lineas D (%.1f por segundo)\n", n, n / 5.0);
        CHECK(n >= 5 * 15);                                      /* M3: 15 por segundo o mas */
        CHECK(rows[0].echo && rows[0].dist > 19.9 && rows[0].dist < 20.1);
        CHECK(rows[0].ang == 0.0);
        for (int i = 1; i < n; i++) CHECK(rows[i].t > rows[i - 1].t);
        CHECK(strstr(g, "D,") == g);                             /* nada mas que lineas D */
        CHECK(strstr(g, "\r\nD,") != NULL);
        printf("primera linea: D,%u,%.1f,%.1f,20.0\n", rows[0].t, rows[0].ang, rows[0].dist);
    }

    /* MEAS y STATUS siguen respondiendo, con las lineas D intercaladas */
    uart("MEAS\r\n");
    { const char *g = take(); CHECK(strstr(g, "OK\r\n") != NULL); CHECK(strstr(g, "ERR") == NULL); }
    CHECK(in_mode("MAN"));

    /* ---- Falla por 5 lecturas seguidas sin eco (MAN) ---- */
    scene = SCENE_NONE; take(); fk_stops = 0;
    readings(4);                                                 /* cuatro lecturas sin eco: todavia MAN */
    CHECK(fk_stops == 0);
    scene = SCENE_FLAT; readings(1);                             /* un eco cuenta desde cero otra vez */
    scene = SCENE_NONE; take();
    readings(4);
    CHECK(fk_stops == 0);
    readings(1);                                                 /* la quinta seguida: FALLA */
    CHECK(fk_stops == 1);
    {
        const char *g = take();
        int n = parse_d(g, rows, 400), noecho = 0;
        for (int i = 0; i < n; i++) if (!rows[i].echo) noecho++;
        printf("sin eco: %d lineas D con ---, %d aviso(s) de FALLA\n", noecho, count_str(g, "# FALLA 5 lecturas seguidas sin eco"));
        CHECK(noecho == 5);
        CHECK(count_str(g, "# FALLA 5 lecturas seguidas sin eco") == 1);
    }
    CHECK(in_mode("FAIL"));
    run(200);
    CHECK(disp_is("FALLA  * = RESET", "D:---.-cm T:20.0"));      /* el LCD muestra --- y el sistema sigue respondiendo */
    take(); run(500);
    CHECK(strstr(take(), "D,") == NULL);                         /* en FALLA no hay telemetria */
    scene = SCENE_FLAT;
    uart("RESET\r\n"); CHECK(strstr(take(), "OK\r\n") != NULL);
    run(300);
    CHECK(in_mode("MAN"));

    /* ---- Barrido con tres objetos (PA-5): 37 puntos, cada objeto en su angulo ---- */
    scene = SCENE_OBJECTS;
    uart("MODE SCAN\r\n"); take();
    run(10500);                                                  /* un barrido de 0 a 180 y el regreso */
    {
        const char *g = take();
        int n = parse_d(g, rows, 400);
        int first_pass = 0, i;
        printf("BARRIDO: %d lineas D en 10,5 s\n", n);
        CHECK(n >= 37);
#if APP_DEBUG
        printf("marcas del barrido: %d SWEEP START, %d SWEEP END\n", count_str(g, "# SWEEP START ms="), count_str(g, "# SWEEP END ms="));
        CHECK(count_str(g, "# SWEEP START ms=") >= 1);
        CHECK(count_str(g, "# SWEEP END ms=") >= 1);
#endif
        for (i = 0; i < 37 && i < n; i++) {
            double want = i * 5.0;
            bool obj = (want >= 25.0 && want <= 35.0) || (want >= 85.0 && want <= 95.0) || (want >= 145.0 && want <= 155.0);
            if (rows[i].ang != want) { printf("  linea %d: angulo %.1f, esperado %.1f\n", i, rows[i].ang, want); fails++; }
            if (rows[i].echo != obj) { printf("  linea %d (%.1f): eco=%d, esperado %d\n", i, rows[i].ang, rows[i].echo, obj); fails++; }
            if (obj && rows[i].echo && (rows[i].dist < 49.0 || rows[i].dist > 51.0)) { printf("  linea %d: distancia %.1f\n", i, rows[i].dist); fails++; }
            first_pass++;
        }
        CHECK(first_pass == 37);
        {
            unsigned dt = rows[36].t - rows[0].t;
            printf("M5 simulado: de 0 a 180 en %u ms (limite 10000 ms)\n", dt);
            CHECK(dt <= 10000U);
        }
        for (i = 1; i < 37 && i < n; i++) CHECK(rows[i].t > rows[i - 1].t);
        {
            int objects = 0, prev = 0;
            for (i = 0; i < 37 && i < n; i++) { if (rows[i].echo && !prev) objects++; prev = rows[i].echo; }
            printf("objetos distintos en el barrido: %d (esperados 3)\n", objects);
            CHECK(objects == 3);
        }
        if (n > 37) { CHECK(rows[37].ang == 0.0); }               /* el barrido siguiente empieza otra vez en 0 */
    }
    CHECK(in_mode("SCAN"));                                      /* los puntos sin eco no llevan a FALLA */
    CHECK(fk_color == RGB_GREEN || fk_color == RGB_YELLOW);

    /* ---- SW2 durante un barrido (PA-7) ---- */
    take();
    run(2500);
    fk_stops = 0; fk_sw2 = true; run(3);
    CHECK(fk_stops == 1);
    CHECK(in_mode("FAIL"));
    take(); run(1500);
    CHECK(strstr(take(), "D,") == NULL);                         /* el barrido no sigue */
    scene = SCENE_FLAT;                                          /* con un objeto delante, para que no vuelva a FALLA por falta de eco */
    uart("RESET\r\n"); take(); run(300);
    CHECK(in_mode("MAN"));
    printf("SW2 durante el barrido: motor detenido, FALLA, RESET vuelve a MAN\n");

    /* ---- Salir del barrido: el eje se queda donde esta ---- */
    uart("GOTO 135\r\n"); take(); run(2500);
    press('B'); take();                                          /* la tecla B tambien inicia el barrido */
    run(1000);                                                   /* esta yendo a 0 grados para empezar */
    {
        const char *g = take();
        int n = parse_d(g, rows, 400);
        CHECK(n == 0);                                           /* nada se mide hasta llegar a 0 */
    }
    run(2500);
    fk_stops = 0; take();
    uart("MODE ALARM\r\n"); take();
    CHECK(fk_stops == 1);                                        /* el motor se detiene donde estaba */
    {
        int32_t a1 = Stepper_AngleTenths();
        run(1000);
        CHECK(Stepper_AngleTenths() == a1);
        CHECK(strstr(take(), "D,") == NULL);                     /* ALARMA no manda lineas D */
    }
    uart("MODE SCAN\r\n"); take(); run(500);
    uart("GOTO 45\r\n"); CHECK(strstr(take(), "OK\r\n") != NULL);
    CHECK(fk_goto == 450);                                       /* GOTO durante el barrido lo cancela y mueve el eje */
    CHECK(in_mode("MAN"));
    run(1500);
    CHECK(Stepper_AngleTenths() == 450);

    /* ---- ALARMA: se apaga a la tercera lectura y FALLA llega a la quinta sin eco ---- */
    uart("MODE ALARM\r\n"); take();
    fk_thr = 100; scene = SCENE_FLAT; readings(2);
    CHECK(fk_tone);
    scene = SCENE_NONE; fk_stops = 0;
    readings(2); CHECK(fk_tone);                                 /* uno o dos cortes de eco no la apagan */
    readings(1); CHECK(!fk_tone);                                /* a la tercera se apaga */
    CHECK(fk_stops == 0);
    readings(2); CHECK(fk_stops == 1);                           /* y a la quinta, FALLA */
    CHECK(in_mode("FAIL"));
    scene = SCENE_FLAT;
    uart("RESET\r\n"); take();
    fk_thr = 50;

    printf("violaciones del LCD simulado: %d  arranques dobles: %d\n", viol, doubleStart);
    CHECK(viol == 0); CHECK(doubleStart == 0);
#if APP_DEBUG
    printf("(prueba con APP_DEBUG = 1)\n");
#endif
    printf(fails ? "RESULTADO barrido: %d fallas\n" : "RESULTADO barrido: todo bien (%d fallas)\n", fails);
    return fails != 0;
}
