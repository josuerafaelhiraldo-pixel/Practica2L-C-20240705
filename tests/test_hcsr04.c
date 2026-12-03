/* test_hcsr04.c - Prueba en el PC del driver del HC-SR04 con un sensor simulado.
 *
 * El sensor simulado hace lo que hace el real: despues de un pulso de TRIG de al menos 10 us
 * espera 460 us, sube ECHO y lo baja 'echoWidth' us despues (0 = no contesta). Las capturas
 * llegan a Hcsr04_OnCapture con el contador de 16 bits de TIM3, que da la vuelta cada 65,5 ms.
 * Un flanco que no coincide con la polaridad armada se pierde, como en el hardware. */
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include "hcsr04.h"
#include "app_config.h"
#include "main.h"
#include "tim.h"
#include "tick.h"

GPIO_TypeDef sim_GPIOA, sim_GPIOB, sim_GPIOC;
TIM_TypeDef  sim_TIM3;
TIM_HandleTypeDef htim3;

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FALLA l.%d: %s\n", __LINE__, #c); fails++; } } while (0)

/* ---- reloj y temporizador simulados ---- */
static uint32_t now_ms;
static long     clk_us;                     /* microsegundos absolutos */
static long     stepBase;                   /* inicio del milisegundo en curso */
static bool     timerStuck;                 /* el contador no avanza (prueba de la guarda) */
static long     counterReads;
static uint32_t polarity;                   /* flanco que dispara la captura ahora */
static int      icStarts;

uint32_t Tick_Ms(void) { return now_ms; }
uint32_t sim_tim_counter(void)
{
    counterReads++;
    if (!timerStuck) clk_us++;
    return (uint32_t)(clk_us & 0xFFFF);
}
void sim_tim_polarity(uint32_t p) { polarity = p; }
HAL_StatusTypeDef HAL_TIM_IC_Start_IT(TIM_HandleTypeDef *h, uint32_t ch) { (void)h; (void)ch; icStarts++; return HAL_OK; }
uint32_t HAL_TIM_ReadCapturedValue(TIM_HandleTypeDef *h, uint32_t ch) { (void)h; (void)ch; return 0; }

/* ---- sensor simulado ---- */
static int      trigHigh;
static long     trigRise_us;
static long     trigWidthLast;
static int      trigCount;
static uint32_t trigAt_ms[4000];
static long     echoWidth = 1166;           /* us; 0 = sin eco */
static long     riseAt = -1, fallAt = -1;   /* instantes (us) de los flancos programados */
static long     droppedEdges;               /* flancos perdidos por no coincidir con la polaridad */
static long     wrapCases;                  /* medidas en que el contador dio la vuelta durante el eco */

void HAL_GPIO_WritePin(GPIO_TypeDef *p, uint16_t pin, GPIO_PinState s)
{
    if ((p != HC_TRIG_GPIO_Port) || (pin != HC_TRIG_Pin)) return;
    if (s == GPIO_PIN_SET) {
        trigHigh = 1;
        trigRise_us = clk_us;
    } else if (trigHigh) {
        trigHigh = 0;
        trigWidthLast = clk_us - trigRise_us;
        if (trigCount < 4000) trigAt_ms[trigCount] = now_ms;
        trigCount++;
        if (echoWidth > 0) {
            riseAt = clk_us + 460;
            fallAt = riseAt + echoWidth;
            if (((riseAt & 0xFFFF) + echoWidth) > 0xFFFF) wrapCases++;
        } else {
            riseAt = fallAt = -1;
        }
    }
}

static void deliver(long upto)
{
    if ((riseAt >= 0) && (riseAt <= upto)) {
        if (polarity == TIM_INPUTCHANNELPOLARITY_RISING) Hcsr04_OnCapture((uint16_t)(riseAt & 0xFFFF));
        else droppedEdges++;
        riseAt = -1;
    }
    if ((fallAt >= 0) && (fallAt <= upto)) {
        if (polarity == TIM_INPUTCHANNELPOLARITY_FALLING) Hcsr04_OnCapture((uint16_t)(fallAt & 0xFFFF));
        else droppedEdges++;
        fallAt = -1;
    }
}

static void step(void)
{
    now_ms++;
    stepBase += 1000;
    if (clk_us < stepBase) clk_us = stepBase;
    Hcsr04_Service(now_ms);
    deliver(stepBase + 999);
}

/* Avanza hasta que haya un resultado nuevo (maximo 'limit' ms). */
static HcResult measure(uint32_t *us, int *elapsed, int limit)
{
    HcResult r = HC_NONE;
    int n = 0;

    *us = 0;
    while ((n < limit) && (r == HC_NONE)) {
        step();
        n++;
        r = Hcsr04_Poll(us);
    }
    if (elapsed) *elapsed = n;
    return r;
}

static void start(uint32_t t0)
{
    now_ms = t0;
    stepBase = (long)t0 * 1000;
    clk_us = stepBase;
    riseAt = fallAt = -1;
    trigHigh = 0;
    Hcsr04_Init();
}

int main(void)
{
    uint32_t us;
    int      ms;
    HcResult r;

    /* ---- arranque ---- */
    start(100000);
    CHECK(icStarts == 1);
    CHECK(polarity == TIM_INPUTCHANNELPOLARITY_RISING);
    CHECK(trigCount == 0);

    /* ---- una medida normal: 1166 us = 20 cm ---- */
    echoWidth = 1166;
    r = measure(&us, &ms, 50);
    printf("primera medida: resultado %d, ancho %u us, %d ms\n", (int)r, (unsigned)us, ms);
    CHECK(r == HC_ECHO);
    CHECK(us == 1166U);
    CHECK(ms <= 3);
    CHECK(trigCount == 1);
    printf("ancho del pulso de TRIG: %ld us\n", trigWidthLast);
    CHECK(trigWidthLast >= 10);
    CHECK(trigWidthLast <= 16);
    CHECK(Hcsr04_Poll(&us) == HC_NONE);                 /* el resultado se entrega una sola vez */

    /* ---- muchos anchos al azar, con y sin vuelta del contador de 16 bits ---- */
    srand(12345);
    {
        int bad = 0;
        for (int i = 0; i < 400; i++) {
            long w = (long)HC_MIN_ECHO_US + (rand() % (long)(HC_MAX_ECHO_US - HC_MIN_ECHO_US + 1U));
            echoWidth = w;
            r = measure(&us, &ms, 100);
            if ((r != HC_ECHO) || (us != (uint32_t)w)) {
                if (bad < 5) printf("  falla en ancho %ld: resultado %d, %u us\n", w, (int)r, (unsigned)us);
                bad++;
            }
        }
        printf("400 anchos al azar: %d errores; medidas con vuelta del contador: %ld\n", bad, wrapCases);
        CHECK(bad == 0);
        CHECK(wrapCases > 50);
    }

    /* ---- limites del ancho valido ---- */
    {
        struct { long w; HcResult exp; } t[] = {
            { 50, HC_NOECHO }, { 99, HC_NOECHO }, { 100, HC_ECHO },
            { 24000, HC_ECHO }, { 24001, HC_NOECHO }, { 29000, HC_NOECHO }
        };
        for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) {
            echoWidth = t[i].w;
            r = measure(&us, &ms, 100);
            printf("ancho %ld us -> %s\n", t[i].w, r == HC_ECHO ? "ECHO" : "NOECHO");
            CHECK(r == t[i].exp);
            if (r == HC_ECHO) CHECK(us == (uint32_t)t[i].w);
        }
    }

    /* ---- sin eco: tiempo limite de 30 ms ---- */
    echoWidth = 0;
    r = measure(&us, &ms, 100);
    ms = (int)(now_ms - trigAt_ms[trigCount - 1]);      /* desde el disparo, sin la espera de la cadencia */
    printf("sin eco: resultado %d a los %d ms del disparo\n", (int)r, ms);
    CHECK(r == HC_NOECHO);
    CHECK(ms >= (int)HC_TIMEOUT_MS);
    CHECK(ms <= (int)HC_TIMEOUT_MS + 2);

    /* ---- eco tardio (38 ms): sin eco al limite; el flanco que llega despues se pierde ---- */
    echoWidth = 38000;
    droppedEdges = 0;
    r = measure(&us, &ms, 100);
    ms = (int)(now_ms - trigAt_ms[trigCount - 1]);
    printf("eco de 38 ms: resultado %d a los %d ms del disparo\n", (int)r, ms);
    CHECK(r == HC_NOECHO);
    CHECK(ms >= (int)HC_TIMEOUT_MS);
    CHECK(ms <= (int)HC_TIMEOUT_MS + 2);
    for (int i = 0; i < 20; i++) step();                /* llega el flanco de bajada tardio */
    CHECK(droppedEdges == 1);
    CHECK(Hcsr04_Poll(&us) == HC_NONE);
    echoWidth = 1166;
    r = measure(&us, &ms, 100);                         /* la medida siguiente sale limpia */
    CHECK(r == HC_ECHO);
    CHECK(us == 1166U);

    /* ---- capturas sueltas sin medida en curso se ignoran ---- */
    for (int i = 0; i < 6; i++) Hcsr04_OnCapture((uint16_t)(1000 + i * 77));
    CHECK(Hcsr04_Poll(&us) == HC_NONE);
    echoWidth = 800;
    r = measure(&us, &ms, 100);
    CHECK(r == HC_ECHO);
    CHECK(us == 800U);

    /* ---- cadencia: una medida cada 60 ms, nunca dos disparos mas juntos ---- */
    {
        int first = trigCount;
        int got = 0;

        echoWidth = 1000;
        for (int i = 0; i < 1000; i++) {
            step();
            if (Hcsr04_Poll(&us) == HC_ECHO) got++;
        }
        printf("en 1 s: %d disparos, %d resultados\n", trigCount - first, got);
        CHECK((trigCount - first) >= 16 && (trigCount - first) <= 17);
        CHECK(got >= 16 && got <= 17);
        {
            uint32_t minGap = 0xFFFFFFFFU;
            for (int i = first + 1; i < trigCount; i++) {
                uint32_t g = trigAt_ms[i] - trigAt_ms[i - 1];
                if (g < minGap) minGap = g;
            }
            printf("separacion minima entre disparos: %u ms\n", (unsigned)minGap);
            CHECK(minGap >= HC_PERIOD_MS);
        }
    }

    /* ---- la espera del pulso no se queda colgada si TIM3 no corre ---- */
    {
        long before;

        echoWidth = 1166;
        timerStuck = true;
        for (int i = 0; i < 70; i++) {
            before = counterReads;
            step();
            if ((counterReads - before) > 0) {
                printf("TIM3 detenido: la espera leyo el contador %ld veces y termino\n", counterReads - before);
                CHECK((counterReads - before) <= (long)HC_TRIG_GUARD + 4);
                break;
            }
        }
        timerStuck = false;
        for (int i = 0; i < 100; i++) step();           /* se recupera sola */
        (void)Hcsr04_Poll(&us);                         /* se vacia lo que quedo pendiente */
        r = measure(&us, &ms, 100);
        CHECK(r == HC_ECHO);
        CHECK(us == 1166U);
    }

    /* ---- el contador de milisegundos da la vuelta ---- */
    start(0xFFFFFFF0U);
    echoWidth = 2000;
    for (int i = 0; i < 6; i++) {
        r = measure(&us, &ms, 100);
        CHECK(r == HC_ECHO);
        CHECK(us == 2000U);
    }
    CHECK(now_ms < 1000U);                              /* efectivamente paso por cero */

    printf(fails ? "RESULTADO hcsr04: %d fallas\n" : "RESULTADO hcsr04: todo bien (%d fallas)\n", fails);
    return fails != 0;
}
