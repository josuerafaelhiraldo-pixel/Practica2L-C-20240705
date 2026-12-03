/* stepper.c - Motor 28BYJ-48 por paso completo. Ver stepper.h. */
#include "stepper.h"
#include "app_config.h"
#include "main.h"
#include "tim.h"            /* htim7 (lo genera CubeMX) */

/* Paso completo, dos bobinas a la vez. Bit 0 = IN1, bit 1 = IN2, bit 2 = IN3, bit 3 = IN4. */
static const uint8_t k_phase[4] = { 0x3U, 0x6U, 0xCU, 0x9U };

/* Solo escribe la ISR de TIM7. */
static volatile uint32_t s_tickCount;

/* Solo los usa main. */
static uint32_t s_tickSeen;     /* ticks ya consumidos */
static int32_t  s_pos;          /* posicion en pasos */
static int32_t  s_target;       /* destino en pasos */
static int32_t  s_targetTenths; /* el mismo destino, en las decimas de grado que se pidieron */
static uint8_t  s_phase;        /* fase actual, de 0 a 3 */
static bool     s_energized;    /* hay bobinas con corriente */
static uint8_t  s_idle;         /* ticks seguidos sin moverse */

static void coils(uint8_t mask)
{
    HAL_GPIO_WritePin(MOT_IN1_GPIO_Port, MOT_IN1_Pin, ((mask & 0x1U) != 0U) ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(MOT_IN2_GPIO_Port, MOT_IN2_Pin, ((mask & 0x2U) != 0U) ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(MOT_IN3_GPIO_Port, MOT_IN3_Pin, ((mask & 0x4U) != 0U) ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(MOT_IN4_GPIO_Port, MOT_IN4_Pin, ((mask & 0x8U) != 0U) ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

int32_t Stepper_TenthsToSteps(int32_t angleTenths)
{
    if (angleTenths < 0) {
        angleTenths = 0;
    }
    if (angleTenths > APP_ANG_MAX_TENTHS) {
        angleTenths = APP_ANG_MAX_TENTHS;
    }
    /* redondeo al paso mas cercano */
    return ((angleTenths * (int32_t)STEP_PER_REV) + 1800) / 3600;
}

int32_t Stepper_StepsToTenths(int32_t steps)
{
    if (steps < 0) {
        steps = 0;
    }
    return ((steps * 3600) + ((int32_t)STEP_PER_REV / 2)) / (int32_t)STEP_PER_REV;
}

void Stepper_Init(void)
{
    coils(0U);
    s_energized = false;
    s_idle = 0U;
    s_phase = 0U;
    s_pos = 0;
    s_target = 0;
    s_targetTenths = 0;
    s_tickCount = 0U;
    s_tickSeen = 0U;

    /* Igual que en tick.c: la inicializacion deja levantada la bandera de actualizacion. */
    __HAL_TIM_CLEAR_FLAG(&htim7, TIM_FLAG_UPDATE);
    (void)HAL_TIM_Base_Start_IT(&htim7);
}

void Stepper_OnTick(void)
{
    s_tickCount++;
}

void Stepper_Service(void)
{
    uint32_t cnt = s_tickCount;             /* lectura atomica de 32 bits */
    uint32_t pending = cnt - s_tickSeen;

    if (pending == 0U) {
        return;
    }
    if (pending > STEP_MAX_BACKLOG) {
        s_tickSeen = cnt - 1U;              /* main se atraso: se descartan los ticks viejos, no se hacen rafagas */
    }
    s_tickSeen++;                           /* se consume un tick */

    if (s_pos != s_target) {
        bool up = (s_target > s_pos);

        s_pos += up ? 1 : -1;
        if (up != (STEP_DIR_INVERT != 0)) {
            s_phase = (uint8_t)((s_phase + 1U) & 3U);
        } else {
            s_phase = (uint8_t)((s_phase + 3U) & 3U);
        }
        coils(k_phase[s_phase]);
        s_energized = true;
        s_idle = 0U;
    } else if (s_energized) {
        s_idle++;
        if (s_idle >= STEP_HOLD_TICKS) {
            coils(0U);
            s_energized = false;
        }
    } else {
        /* quieto y apagado */
    }
}

void Stepper_GoToTenths(int32_t angleTenths)
{
    if (angleTenths < 0) {
        angleTenths = 0;
    }
    if (angleTenths > APP_ANG_MAX_TENTHS) {
        angleTenths = APP_ANG_MAX_TENTHS;
    }
    s_targetTenths = angleTenths;
    s_target = Stepper_TenthsToSteps(angleTenths);
}

void Stepper_Stop(void)
{
    s_target = s_pos;
    s_targetTenths = Stepper_StepsToTenths(s_pos);
    coils(0U);
    s_energized = false;
    s_idle = 0U;
}

/* Un paso mide 0,18 grados, mas que una decima: no todos los angulos pedidos caen justo en un paso.
 * Ya llegado, se informa el angulo pedido (el eje esta a menos de media decima de paso); en
 * movimiento, el que corresponde a la cuenta de pasos. */
int32_t Stepper_AngleTenths(void)
{
    if (s_pos == s_target) {
        return s_targetTenths;
    }
    return Stepper_StepsToTenths(s_pos);
}

bool Stepper_Busy(void)
{
    return (s_pos != s_target) || s_energized;
}

bool Stepper_AtTarget(void)
{
    return s_pos == s_target;
}
