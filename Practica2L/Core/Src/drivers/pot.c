/* pot.c - Umbral de alarma por potenciometro: promedio de muestras y zona muerta. */
#include "pot.h"
#include "app_config.h"
#include "analog.h"

#include <stdbool.h>

static uint16_t s_win[POT_WINDOW];
static uint32_t s_sum;
static uint8_t  s_idx;
static uint8_t  s_filled;
static uint32_t s_last;         /* ms de la ultima muestra */
static bool     s_started;
static uint16_t s_mean;
static uint16_t s_markRaw;      /* promedio con el que se calculo el umbral actual */
static bool     s_haveThr;
static int32_t  s_thr;

void Pot_Init(void)
{
    uint8_t i;

    for (i = 0U; i < POT_WINDOW; i++) {
        s_win[i] = 0U;
    }
    s_sum = 0U;
    s_idx = 0U;
    s_filled = 0U;
    s_started = false;
    s_mean = 0U;
    s_markRaw = 0U;
    s_haveThr = false;
    s_thr = APP_THR_DEFAULT_CM;
}

int32_t Pot_RawToCm(uint16_t raw)
{
    int32_t span = THR_MAX_CM - THR_MIN_CM;
    int32_t run = (int32_t)POT_RAW_HI - (int32_t)POT_RAW_LO;

    if (raw <= POT_RAW_LO) {
        return THR_MIN_CM;
    }
    if (raw >= POT_RAW_HI) {
        return THR_MAX_CM;
    }
    return THR_MIN_CM + ((((int32_t)raw - (int32_t)POT_RAW_LO) * span + (run / 2)) / run);
}

static void update_threshold(void)
{
    uint16_t m = s_mean;
    int32_t  d = (int32_t)m - (int32_t)s_markRaw;
    bool     extreme = (m <= POT_RAW_LO) || (m >= POT_RAW_HI);

    if (d < 0) {
        d = -d;
    }
    if ((!s_haveThr) || (d >= (int32_t)POT_DEADBAND) || extreme) {
        s_thr = Pot_RawToCm(m);
        s_markRaw = m;
        s_haveThr = true;
    }
}

void Pot_Service(uint32_t now_ms)
{
    uint16_t raw;

    if (!s_started) {
        s_started = true;
        s_last = now_ms;
    } else if ((uint32_t)(now_ms - s_last) < POT_SAMPLE_MS) {
        return;
    } else {
        s_last += POT_SAMPLE_MS;
    }

    raw = Analog_Pot();
    s_sum -= s_win[s_idx];
    s_win[s_idx] = raw;
    s_sum += raw;
    s_idx = (uint8_t)((s_idx + 1U) % POT_WINDOW);
    if (s_filled < POT_WINDOW) {
        s_filled++;
    }
    if (s_filled == POT_WINDOW) {
        s_mean = (uint16_t)((s_sum + (POT_WINDOW / 2U)) / POT_WINDOW);
        update_threshold();
    }
}

int32_t Pot_ThresholdCm(void)
{
    return s_thr;
}

uint16_t Pot_RawMean(void)
{
    return s_mean;
}
