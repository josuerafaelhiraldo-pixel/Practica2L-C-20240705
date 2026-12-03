/* hcsr04.c - Sensor de distancia HC-SR04 (TIM3 canal 1 en captura, TRIG por GPIO).
 *
 * Una medida:
 *   1. Service pone TRIG en alto HC_TRIG_US microsegundos (espera corta, mucho menos de 1 ms).
 *   2. El sensor sube ECHO cuando termina de emitir y lo baja cuando regresa el sonido. El ancho
 *      del pulso es el viaje de ida y vuelta.
 *   3. La interrupcion de captura guarda la hora de cada flanco (Hcsr04_OnCapture). Despues del
 *      flanco de subida cambia el flanco que dispara la captura a bajada.
 *   4. Service ve que termino, valida el ancho y deja el resultado para Hcsr04_Poll. Si no llega
 *      el flanco de bajada en HC_TIMEOUT_MS, el resultado es "sin eco".
 * El contador de 16 bits da la vuelta cada 65,5 ms; la resta sin signo de 16 bits da el ancho
 * correcto aunque eso pase en medio del pulso. */
#include "hcsr04.h"
#include "app_config.h"
#include "tick.h"
#include "main.h"
#include "tim.h"

#include <stdbool.h>

/* Estado de la captura: lo escribe la ISR (y main al armar, cuando la ISR no escribe). */
typedef enum {
    CAP_IDLE = 0,       /* ignora capturas */
    CAP_WAIT_RISE,
    CAP_WAIT_FALL,
    CAP_DONE
} CapState;

static volatile CapState s_cap;
static volatile uint16_t s_tRise;       /* cuenta de TIM3 en el flanco de subida */
static volatile uint16_t s_width;       /* ancho del eco en us (valido con CAP_DONE) */

/* Estado de main. */
static bool      s_busy;                /* hay una medida en curso */
static uint32_t  s_lastTrig;            /* ms del ultimo disparo */
static HcResult  s_result;
static uint32_t  s_resultUs;

static void set_polarity(uint32_t polarity)
{
    __HAL_TIM_SET_CAPTUREPOLARITY(&htim3, TIM_CHANNEL_1, polarity);
}

/* Pulso de TRIG de HC_TRIG_US microsegundos, medido con el propio contador de TIM3. Si el
 * temporizador no corriera, HC_TRIG_GUARD corta la espera: nunca se bloquea el programa. */
static void trig_pulse(void)
{
    uint16_t t0 = (uint16_t)__HAL_TIM_GET_COUNTER(&htim3);
    uint32_t guard = HC_TRIG_GUARD;

    HAL_GPIO_WritePin(HC_TRIG_GPIO_Port, HC_TRIG_Pin, GPIO_PIN_SET);
    while ((guard > 0U) && ((uint16_t)((uint16_t)__HAL_TIM_GET_COUNTER(&htim3) - t0) < HC_TRIG_US)) {
        guard--;
    }
    HAL_GPIO_WritePin(HC_TRIG_GPIO_Port, HC_TRIG_Pin, GPIO_PIN_RESET);
}

static void finish(HcResult r, uint32_t us)
{
    s_cap = CAP_IDLE;
    set_polarity(TIM_INPUTCHANNELPOLARITY_RISING);
    s_result = r;
    s_resultUs = us;
    s_busy = false;
}

void Hcsr04_Init(void)
{
    HAL_GPIO_WritePin(HC_TRIG_GPIO_Port, HC_TRIG_Pin, GPIO_PIN_RESET);
    s_cap = CAP_IDLE;
    s_busy = false;
    s_result = HC_NONE;
    s_resultUs = 0U;
    s_lastTrig = Tick_Ms() - HC_PERIOD_MS;      /* la primera medida sale en la primera llamada */
    set_polarity(TIM_INPUTCHANNELPOLARITY_RISING);
    (void)HAL_TIM_IC_Start_IT(&htim3, TIM_CHANNEL_1);
}

void Hcsr04_Service(uint32_t now_ms)
{
    if (!s_busy) {
        if ((uint32_t)(now_ms - s_lastTrig) >= HC_PERIOD_MS) {
            s_lastTrig = now_ms;
            set_polarity(TIM_INPUTCHANNELPOLARITY_RISING);
            __HAL_TIM_CLEAR_FLAG(&htim3, TIM_FLAG_CC1);     /* descarta una captura vieja */
            s_cap = CAP_WAIT_RISE;
            s_busy = true;
            trig_pulse();
        }
        return;
    }

    if (s_cap == CAP_DONE) {
        uint32_t w = s_width;

        if ((w >= HC_MIN_ECHO_US) && (w <= HC_MAX_ECHO_US)) {
            finish(HC_ECHO, w);
        } else {
            finish(HC_NOECHO, 0U);
        }
    } else if ((uint32_t)(now_ms - s_lastTrig) >= HC_TIMEOUT_MS) {
        finish(HC_NOECHO, 0U);
    } else {
        /* sigue esperando el eco */
    }
}

HcResult Hcsr04_Poll(uint32_t *echo_us)
{
    HcResult r = s_result;

    if (r != HC_NONE) {
        *echo_us = s_resultUs;
        s_result = HC_NONE;
    }
    return r;
}

/* ---- Contexto de interrupcion ---- */

void Hcsr04_OnCapture(uint16_t counter)
{
    if (s_cap == CAP_WAIT_RISE) {
        s_tRise = counter;
        s_cap = CAP_WAIT_FALL;
        set_polarity(TIM_INPUTCHANNELPOLARITY_FALLING);
    } else if (s_cap == CAP_WAIT_FALL) {
        s_width = (uint16_t)(counter - s_tRise);
        s_cap = CAP_DONE;
    } else {
        /* sin medida en curso: se ignora el flanco */
    }
}

/* Callback del HAL, llamado desde TIM3_IRQHandler (stm32f4xx_it.c). */
void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *htim)
{
    if ((htim->Instance == TIM3) && (htim->Channel == HAL_TIM_ACTIVE_CHANNEL_1)) {
        Hcsr04_OnCapture((uint16_t)HAL_TIM_ReadCapturedValue(htim, TIM_CHANNEL_1));
    }
}
