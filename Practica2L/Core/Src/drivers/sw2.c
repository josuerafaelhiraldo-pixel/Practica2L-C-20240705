/* sw2.c - SW2 por interrupcion externa. Ver sw2.h. */
#include "sw2.h"
#include "app_config.h"
#include "main.h"

/* Solo escribe la ISR. */
static volatile uint32_t s_events;

/* Solo los usa main. */
static uint32_t s_seen;
static uint32_t s_lastAccepted;
static bool     s_haveAccepted;

void Sw2_Init(void)
{
    s_seen = s_events;
    s_haveAccepted = false;
}

void Sw2_OnExti(void)
{
    s_events++;
}

bool Sw2_Poll(uint32_t now_ms)
{
    uint32_t e = s_events;

    if (e == s_seen) {
        return false;
    }
    s_seen = e;
    if (s_haveAccepted && ((uint32_t)(now_ms - s_lastAccepted) < SW2_DEBOUNCE_MS)) {
        return false;                       /* rebote del mismo toque */
    }
    s_lastAccepted = now_ms;
    s_haveAccepted = true;
    return true;
}

/* Callback del HAL, llamado desde EXTI15_10_IRQHandler (stm32f4xx_it.c). */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    if (GPIO_Pin == B1_Pin) {
        Sw2_OnExti();
    }
}
