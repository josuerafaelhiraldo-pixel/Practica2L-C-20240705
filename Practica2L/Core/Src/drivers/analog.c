/* analog.c - ADC1 en escaneo continuo con DMA circular. */
#include "analog.h"
#include "main.h"
#include "adc.h"            /* hadc1 (lo genera CubeMX) */

#define ANALOG_CH   2U      /* IN0 = potenciometro, IN1 = NTC */

/* Lo escribe el DMA; main solo lee. Alineado a 4 bytes para el DMA. */
static volatile uint16_t s_buf[ANALOG_CH] __attribute__((aligned(4)));
static bool              s_running;

void Analog_Init(void)
{
    s_buf[0] = 0U;
    s_buf[1] = 0U;
    s_running = (HAL_ADC_Start_DMA(&hadc1, (uint32_t *)s_buf, ANALOG_CH) == HAL_OK);
}

bool Analog_Running(void)
{
    return s_running;
}

uint16_t Analog_Pot(void)
{
    return s_buf[0];
}

uint16_t Analog_Ntc(void)
{
    return s_buf[1];
}
