/* dacout.c - DAC1 canal 1 disparado por TIM2 con DMA circular. Ver dacout.h. */
#include "dacout.h"
#include "app_config.h"
#include "main.h"
#include "dac.h"            /* hdac (lo genera CubeMX) */
#include "tim.h"            /* htim2 (lo genera CubeMX) */

#define TONE_ARR    ((uint32_t)((DAC_TIM_HZ / (2UL * ALARM_TONE_HZ)) - 1UL))

/* Lo lee el DMA; main lo escribe. Alineado a 4 bytes para el DMA. */
static volatile uint16_t s_tbl[2] __attribute__((aligned(4)));
static bool              s_running;
static bool              s_tone;
static uint16_t          s_volt;        /* codigo de la ultima distancia */

uint16_t Dac_CodeForTenths(int32_t distTenths)
{
    uint32_t mv;

    if (distTenths < 0) {
        return 0U;
    }
    /* una decima de cm = 1 mV: 300,0 cm = 3000 mV */
    mv = (uint32_t)distTenths;
    if (mv > DAC_MAX_MV) {
        mv = DAC_MAX_MV;
    }
    return (uint16_t)(((mv * DAC_FULL_CODE) + (DAC_VREF_MV / 2U)) / DAC_VREF_MV);
}

static void apply_voltage(void)
{
    s_tbl[0] = s_volt;
    s_tbl[1] = s_volt;
    __HAL_TIM_SET_AUTORELOAD(&htim2, DAC_VOLT_ARR);
}

void Dac_Init(void)
{
    s_tone = false;
    s_volt = 0U;
    s_tbl[0] = 0U;
    s_tbl[1] = 0U;
    __HAL_TIM_SET_AUTORELOAD(&htim2, DAC_VOLT_ARR);
    s_running = (HAL_DAC_Start_DMA(&hdac, DAC_CHANNEL_1, (uint32_t *)s_tbl, 2U, DAC_ALIGN_12B_R) == HAL_OK);
    if (s_running) {
        s_running = (HAL_TIM_Base_Start(&htim2) == HAL_OK);
    }
}

bool Dac_Running(void)
{
    return s_running;
}

void Dac_SetDistanceTenths(int32_t distTenths)
{
    s_volt = Dac_CodeForTenths(distTenths);
    if (!s_tone) {
        s_tbl[0] = s_volt;
        s_tbl[1] = s_volt;
    }
}

void Dac_ToneOn(void)
{
    if (s_tone) {
        return;
    }
    s_tone = true;
    s_tbl[0] = Dac_CodeForTenths((int32_t)DAC_MAX_MV);      /* alto: 3,0 V */
    s_tbl[1] = 0U;                                          /* bajo: 0 V */
    __HAL_TIM_SET_AUTORELOAD(&htim2, TONE_ARR);
}

void Dac_ToneOff(void)
{
    if (!s_tone) {
        return;
    }
    s_tone = false;
    apply_voltage();
}

bool Dac_ToneIsOn(void)
{
    return s_tone;
}
