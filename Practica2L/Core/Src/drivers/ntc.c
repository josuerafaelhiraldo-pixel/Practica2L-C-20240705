/* ntc.c - Temperatura con un NTC de 10 k: promedio de muestras, ecuacion Beta y vigilancia de falla. */
#include "ntc.h"
#include "app_config.h"
#include "analog.h"

#include <math.h>

static uint16_t  s_win[NTC_WINDOW];     /* ultimas muestras del ADC */
static uint32_t  s_sum;                 /* suma de lo que hay en s_win */
static uint8_t   s_idx;                 /* donde se escribe la siguiente */
static uint8_t   s_filled;              /* cuantas muestras validas hay (hasta NTC_WINDOW) */
static uint32_t  s_last;                /* ms de la ultima muestra */
static bool      s_started;
static uint16_t  s_mean;
static int32_t   s_temp;
static bool      s_fault;
static uint8_t   s_bad;                 /* evaluaciones malas seguidas */
static uint8_t   s_good;                /* evaluaciones buenas seguidas (solo en falla) */
static NtcEvent  s_event;

void Ntc_Init(void)
{
    uint8_t i;

    for (i = 0U; i < NTC_WINDOW; i++) {
        s_win[i] = 0U;
    }
    s_sum = 0U;
    s_idx = 0U;
    s_filled = 0U;
    s_started = false;
    s_mean = 0U;
    s_temp = APP_TEMP_DEFAULT_TENTHS;
    s_fault = false;
    s_bad = 0U;
    s_good = 0U;
    s_event = NTC_EVT_NONE;
}

bool Ntc_RawToTenths(uint16_t raw, int32_t *tenths)
{
    float r;
    float invT;
    float tc;

    if ((raw < NTC_RAW_MIN) || (raw > NTC_RAW_MAX)) {
        return false;
    }
    r = ((float)NTC_R_FIXED_OHM * (float)raw) / (4095.0f - (float)raw);
    invT = (1.0f / 298.15f) + (logf(r / (float)NTC_R0_OHM) / (float)NTC_BETA);
    tc = (1.0f / invT) - 273.15f;
    *tenths = (int32_t)((tc >= 0.0f) ? ((tc * 10.0f) + 0.5f) : ((tc * 10.0f) - 0.5f));
    return true;
}

/* Una evaluacion del promedio (una por muestra, cuando la ventana ya esta llena). */
static void evaluate(void)
{
    int32_t t = 0;
    bool    ok = Analog_Running() && Ntc_RawToTenths(s_mean, &t);

    if (ok) {
        s_bad = 0U;
        if (!s_fault) {
            s_temp = t;
        } else {
            s_good++;
            if (s_good >= NTC_OK_SAMPLES) {
                s_fault = false;
                s_good = 0U;
                s_temp = t;
                s_event = NTC_EVT_RECOVERED;
            }
        }
    } else {
        s_good = 0U;
        if (!s_fault) {
            s_bad++;
            if (s_bad >= NTC_FAULT_SAMPLES) {
                s_fault = true;
                s_temp = APP_TEMP_DEFAULT_TENTHS;
                s_event = NTC_EVT_FAULT;
            }
        }
    }
}

void Ntc_Service(uint32_t now_ms)
{
    uint16_t raw;

    if (!s_started) {
        s_started = true;
        s_last = now_ms;
        return;
    }
    if ((uint32_t)(now_ms - s_last) < NTC_SAMPLE_MS) {
        return;
    }
    s_last = now_ms;                    /* sin catch-up: una muestra por llamada vencida */

    raw = Analog_Ntc();
    s_sum -= s_win[s_idx];
    s_win[s_idx] = raw;
    s_sum += raw;
    s_idx++;
    if (s_idx >= NTC_WINDOW) {
        s_idx = 0U;
    }
    if (s_filled < NTC_WINDOW) {
        s_filled++;
    }
    if (s_filled < NTC_WINDOW) {
        return;                         /* la ventana todavia se esta llenando: se usa el respaldo */
    }
    s_mean = (uint16_t)((s_sum + (NTC_WINDOW / 2U)) / NTC_WINDOW);
    evaluate();
}

int32_t Ntc_TempTenths(void)
{
    return s_temp;
}

bool Ntc_IsFault(void)
{
    return s_fault;
}

NtcEvent Ntc_PollEvent(void)
{
    NtcEvent e = s_event;

    s_event = NTC_EVT_NONE;
    return e;
}

uint16_t Ntc_RawMean(void)
{
    return s_mean;
}
