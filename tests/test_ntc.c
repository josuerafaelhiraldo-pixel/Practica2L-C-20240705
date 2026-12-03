/* test_ntc.c - Prueba en el PC de la conversion del NTC y de la vigilancia de falla.
 * El ADC se simula: 'fakeRaw' es lo que el DMA dejaria en el arreglo. */
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <math.h>
#include "ntc.h"
#include "analog.h"
#include "app_config.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FALLA l.%d: %s\n", __LINE__, #c); fails++; } } while (0)

static uint16_t fakeRaw;
static bool     fakeRunning = true;
void     Analog_Init(void) {}
bool     Analog_Running(void) { return fakeRunning; }
uint16_t Analog_Pot(void) { return 0; }
uint16_t Analog_Ntc(void) { return fakeRaw; }

static uint32_t now;
static void run(uint32_t ms) { for (uint32_t i = 0; i < ms; i++) { now++; Ntc_Service(now); } }

/* Lectura del ADC que da el NTC ideal a la temperatura tc (referencia con doble precision). */
static uint16_t raw_for(double tc)
{
    double T = tc + 273.15;
    double R = (double)NTC_R0_OHM * exp((double)NTC_BETA * (1.0 / T - 1.0 / 298.15));
    return (uint16_t)lround(4095.0 * R / (R + (double)NTC_R_FIXED_OHM));
}

int main(void)
{
    int32_t t;
    int     worst = 0;

    /* ---- conversion pura ---- */
    for (int tc = -10; tc <= 100; tc++) {
        uint16_t raw = raw_for(tc);
        int d;
        CHECK(Ntc_RawToTenths(raw, &t));
        d = abs((int)t - (tc * 10));
        if (d > worst) worst = d;
        if (d > 2) printf("  %d C: raw %u -> %d decimas\n", tc, (unsigned)raw, (int)t);
        CHECK(d <= 2);
    }
    printf("conversion de -10 a 100 C: error maximo %d decimas de grado\n", worst);
    CHECK(Ntc_RawToTenths(2048, &t));
    printf("raw 2048 -> %d decimas (25,0 C esperado)\n", (int)t);
    CHECK(abs((int)t - 250) <= 1);
    CHECK(!Ntc_RawToTenths(0, &t));
    CHECK(!Ntc_RawToTenths(NTC_RAW_MIN - 1U, &t));
    CHECK(Ntc_RawToTenths(NTC_RAW_MIN, &t));
    CHECK(Ntc_RawToTenths(NTC_RAW_MAX, &t));
    CHECK(!Ntc_RawToTenths(NTC_RAW_MAX + 1U, &t));
    CHECK(!Ntc_RawToTenths(4095, &t));
    /* mas caliente = menos raw */
    {
        int32_t a, b;
        CHECK(Ntc_RawToTenths(1500, &a) && Ntc_RawToTenths(2500, &b));
        CHECK(a > b);
    }

    /* ---- servicio: ventana, respaldo y falla (arranca cerca de la vuelta del contador) ---- */
    now = 0xFFFFFF00U;
    fakeRaw = raw_for(25.0);
    Ntc_Init();
    CHECK(Ntc_TempTenths() == APP_TEMP_DEFAULT_TENTHS);
    CHECK(!Ntc_IsFault());
    run(200);
    CHECK(Ntc_TempTenths() == APP_TEMP_DEFAULT_TENTHS);                 /* la ventana aun se llena */
    CHECK(Ntc_PollEvent() == NTC_EVT_NONE);
    run(400);
    printf("a los 600 ms con 25 C: %d decimas, promedio %u\n", (int)Ntc_TempTenths(), (unsigned)Ntc_RawMean());
    CHECK(abs((int)Ntc_TempTenths() - 250) <= 2);
    CHECK(!Ntc_IsFault());
    CHECK(Ntc_PollEvent() == NTC_EVT_NONE);

    /* sigue los cambios de temperatura */
    fakeRaw = raw_for(40.0);
    run(600);
    printf("a 40 C: %d decimas\n", (int)Ntc_TempTenths());
    CHECK(abs((int)Ntc_TempTenths() - 400) <= 2);

    /* un solo dato malo no es falla */
    fakeRaw = 0; run(NTC_SAMPLE_MS);
    fakeRaw = raw_for(40.0); run(800);
    CHECK(!Ntc_IsFault());
    CHECK(Ntc_PollEvent() == NTC_EVT_NONE);
    CHECK(abs((int)Ntc_TempTenths() - 400) <= 2);

    /* NTC desconectado: el divisor queda en 4095 */
    fakeRaw = 4095;
    {
        uint32_t t0 = now;
        int events = 0, faultAt = -1;
        for (int i = 0; i < 1500; i++) {
            run(1);
            NtcEvent e = Ntc_PollEvent();
            if (e == NTC_EVT_FAULT) { events++; faultAt = (int)(now - t0); }
            else CHECK(e == NTC_EVT_NONE);
        }
        printf("NTC desconectado: falla declarada a los %d ms, %d evento(s), temperatura %d\n",
               faultAt, events, (int)Ntc_TempTenths());
        CHECK(events == 1);
        CHECK(Ntc_IsFault());
        CHECK(Ntc_TempTenths() == APP_TEMP_DEFAULT_TENTHS);
        CHECK(faultAt > 0 && faultAt < 1000);
    }

    /* se vuelve a conectar */
    fakeRaw = raw_for(30.0);
    {
        uint32_t t0 = now;
        int events = 0, recAt = -1;
        for (int i = 0; i < 1500; i++) {
            run(1);
            NtcEvent e = Ntc_PollEvent();
            if (e == NTC_EVT_RECOVERED) { events++; recAt = (int)(now - t0); }
            else CHECK(e == NTC_EVT_NONE);
        }
        printf("NTC reconectado: recuperado a los %d ms, %d evento(s), temperatura %d\n",
               recAt, events, (int)Ntc_TempTenths());
        CHECK(events == 1);
        CHECK(!Ntc_IsFault());
        CHECK(abs((int)Ntc_TempTenths() - 300) <= 2);
    }

    /* NTC en corto */
    fakeRaw = 20;
    run(1500);
    CHECK(Ntc_IsFault());
    CHECK(Ntc_PollEvent() == NTC_EVT_FAULT);
    CHECK(Ntc_TempTenths() == APP_TEMP_DEFAULT_TENTHS);

    /* el ADC no arranco */
    Ntc_Init();
    fakeRunning = false;
    fakeRaw = raw_for(25.0);
    run(1500);
    CHECK(Ntc_IsFault());
    CHECK(Ntc_PollEvent() == NTC_EVT_FAULT);
    CHECK(Ntc_TempTenths() == APP_TEMP_DEFAULT_TENTHS);

    printf(fails ? "RESULTADO ntc: %d fallas\n" : "RESULTADO ntc: todo bien (%d fallas)\n", fails);
    return fails != 0;
}
