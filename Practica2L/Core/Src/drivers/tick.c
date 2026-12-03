/* tick.c - Base de tiempo: contador de milisegundos con TIM6 (TMR-02).
 * TIM6 desborda cada 1 ms (PSC = 83, ARR = 999 con reloj de 84 MHz).
 * La interrupcion solo incrementa el contador: el trabajo lo hace main.
 * El callback de desborde tambien atiende a TIM7 (ritmo del motor, ver stepper.c). */
#include "tick.h"
#include "tim.h"
#include "stepper.h"

/* Solo escribe la ISR de TIM6; main solo lee. */
static volatile uint32_t s_ms;

void Tick_Init(void)
{
    s_ms = 0U;

    /* La inicializacion del temporizador genera un evento de actualizacion que deja la
     * bandera UIF levantada. Se limpia antes de habilitar la interrupcion para que no se
     * cuente un milisegundo falso al arrancar. */
    __HAL_TIM_CLEAR_FLAG(&htim6, TIM_FLAG_UPDATE);
    (void)HAL_TIM_Base_Start_IT(&htim6);
}

uint32_t Tick_Ms(void)
{
    return s_ms;
}

/* Callback del HAL para todos los temporizadores con interrupcion de desborde. Solo hay uno
 * en el programa, asi que aqui se reparte: TIM6 (1 ms, TIM6_DAC_IRQHandler) cuenta el tiempo
 * y TIM7 (2,5 ms, TIM7_IRQHandler) marca el ritmo del motor. SysTick queda para el HAL. */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == TIM6) {
        s_ms++;
    } else if (htim->Instance == TIM7) {
        Stepper_OnTick();
    } else {
        /* otros temporizadores no usan este callback */
    }
}
