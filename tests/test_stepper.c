/* Prueba del motor paso a paso: conversiones, secuencia de fases, apagado en reposo, paro,
 * ticks atrasados y recorridos al azar. Las bobinas y TIM7 estan simulados. */
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include "stepper.h"
#include "app_config.h"
#include "main.h"
#include "tim.h"

GPIO_TypeDef sim_GPIOA, sim_GPIOB, sim_GPIOC;
TIM_TypeDef  sim_TIM7;
TIM_HandleTypeDef htim7;
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FALLA l.%d: %s\n", __LINE__, #c); fails++; } } while (0)

static int coil[4];
static int tim7Starts;
static unsigned writes;

void HAL_GPIO_WritePin(GPIO_TypeDef *p, uint16_t pin, GPIO_PinState s)
{
    int v = (s == GPIO_PIN_SET);
    writes++;
    if (p == MOT_IN1_GPIO_Port && pin == MOT_IN1_Pin) coil[0] = v;
    else if (p == MOT_IN2_GPIO_Port && pin == MOT_IN2_Pin) coil[1] = v;
    else if (p == MOT_IN3_GPIO_Port && pin == MOT_IN3_Pin) coil[2] = v;
    else if (p == MOT_IN4_GPIO_Port && pin == MOT_IN4_Pin) coil[3] = v;
    else { printf("FALLA: escritura a un pin que no es del motor\n"); fails++; }
}
GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *p, uint16_t pin) { (void)p; (void)pin; return GPIO_PIN_SET; }
HAL_StatusTypeDef HAL_TIM_Base_Start_IT(TIM_HandleTypeDef *h) { (void)h; tim7Starts++; return HAL_OK; }

static unsigned mask(void) { return (unsigned)(coil[0] | (coil[1] << 1) | (coil[2] << 2) | (coil[3] << 3)); }

/* un tick de TIM7 seguido de una vuelta del bucle principal */
static void tick(void) { Stepper_OnTick(); Stepper_Service(); }

static int phase_index(unsigned m)
{
    static const unsigned seq[4] = { 0x3, 0x6, 0xC, 0x9 };
    for (int i = 0; i < 4; i++) if (seq[i] == m) return i;
    return -1;
}

static void settle(void)
{
    for (int i = 0; i < 2000 && Stepper_Busy(); i++) tick();
}

int main(void)
{
    /* ---- conversiones ---- */
    printf("STEP_PER_REV = %u, 135 grados = %d pasos, 180 grados = %d pasos, 5 grados = %d pasos\n",
           (unsigned)STEP_PER_REV, (int)Stepper_TenthsToSteps(1350), (int)Stepper_TenthsToSteps(1800),
           (int)Stepper_TenthsToSteps(50));
    CHECK(Stepper_TenthsToSteps(0) == 0);
    CHECK(Stepper_TenthsToSteps(1800) == (int32_t)(STEP_PER_REV / 2U));
    CHECK(Stepper_TenthsToSteps(-50) == 0);                  /* se recorta */
    CHECK(Stepper_TenthsToSteps(5000) == (int32_t)(STEP_PER_REV / 2U));
    CHECK(Stepper_StepsToTenths(0) == 0);
    CHECK(Stepper_StepsToTenths((int32_t)(STEP_PER_REV / 2U)) == 1800);
    for (int32_t st = 0; st <= (int32_t)(STEP_PER_REV / 2U); st++) {
        CHECK(Stepper_TenthsToSteps(Stepper_StepsToTenths(st)) == st);          /* ida y vuelta exacta */
    }
    for (int32_t t = 0; t <= 1800; t++) {
        int32_t back = Stepper_StepsToTenths(Stepper_TenthsToSteps(t));
        CHECK(back - t <= 1 && t - back <= 1);              /* un paso mide 0,18 grados: error de una decima */
    }

    /* ---- arranque ---- */
    Stepper_Init();
    CHECK(tim7Starts == 1);
    CHECK(mask() == 0U);                                    /* GPIO-03: bobinas apagadas */
    CHECK(Stepper_AngleTenths() == 0);
    CHECK(!Stepper_Busy());
    CHECK(Stepper_AtTarget());

    /* ---- sin tick no hay paso ---- */
    Stepper_GoToTenths(900);
    CHECK(!Stepper_AtTarget());                             /* el destino todavia no se alcanzo */
    for (int i = 0; i < 1000; i++) Stepper_Service();
    CHECK(Stepper_AngleTenths() == 0);
    CHECK(mask() == 0U);
    CHECK(Stepper_Busy());                                  /* tiene destino pendiente */

    /* ---- secuencia hacia delante: una fase por tick, siempre dos bobinas ---- */
    {
        int last = -1;
        int steps = 0;
        int32_t goal = Stepper_TenthsToSteps(900);
        while (Stepper_Busy() && steps < goal) {
            unsigned before = mask();
            tick();
            steps++;
            unsigned m = mask();
            int idx = phase_index(m);
            CHECK(idx >= 0);                                /* siempre una de las cuatro combinaciones */
            if (last >= 0) {
#if STEP_DIR_INVERT
                CHECK(idx == ((last + 3) & 3));
#else
                CHECK(idx == ((last + 1) & 3));
#endif
            }
            (void)before;
            last = idx;
        }
        CHECK(steps == goal);
        printf("ida a 90 grados: %d pasos, angulo = %d decimas\n", steps, (int)Stepper_AngleTenths());
        CHECK(Stepper_AngleTenths() == 900);
        CHECK(Stepper_AtTarget());                          /* llego: AtTarget aunque las bobinas sigan con corriente */
        CHECK(Stepper_Busy());
    }

    /* ---- en reposo las bobinas se apagan despues de STEP_HOLD_TICKS ---- */
    CHECK(mask() != 0U);
    for (unsigned i = 0; i < STEP_HOLD_TICKS - 1U; i++) { tick(); CHECK(mask() != 0U); }
    tick();
    CHECK(mask() == 0U);
    CHECK(!Stepper_Busy());
    for (int i = 0; i < 50; i++) tick();
    CHECK(mask() == 0U && Stepper_AngleTenths() == 900);

    /* ---- de vuelta: sentido contrario ---- */
    Stepper_GoToTenths(0);
    {
        int last = -1;
        int steps = 0;
        while (Stepper_AngleTenths() != 0 && steps < 5000) {
            tick();
            steps++;
            int idx = phase_index(mask());
            CHECK(idx >= 0);
            if (last >= 0) {
#if STEP_DIR_INVERT
                CHECK(idx == ((last + 1) & 3));
#else
                CHECK(idx == ((last + 3) & 3));
#endif
            }
            last = idx;
        }
        printf("vuelta a 0 grados: %d pasos\n", steps);
        CHECK(steps == Stepper_TenthsToSteps(900));
    }
    settle();
    CHECK(mask() == 0U && !Stepper_Busy());

    /* ---- paro de emergencia: apaga en el acto y no sigue ---- */
    Stepper_GoToTenths(1800);
    for (int i = 0; i < 100; i++) tick();
    CHECK(Stepper_Busy() && mask() != 0U);
    {
        int32_t at = Stepper_AngleTenths();
        Stepper_Stop();
        CHECK(mask() == 0U);                                /* sin esperar ningun tick */
        CHECK(!Stepper_Busy());
        CHECK(Stepper_AngleTenths() == at);
        for (int i = 0; i < 200; i++) tick();
        CHECK(Stepper_AngleTenths() == at && mask() == 0U);
        printf("paro a los %d decimas: bobinas apagadas, sin mas pasos\n", (int)at);
    }
    Stepper_GoToTenths(0);                                  /* despues del paro se puede volver a mover */
    settle();
    CHECK(Stepper_AngleTenths() == 0);

    /* ---- ticks atrasados: no hay rafagas ---- */
    Stepper_GoToTenths(1800);
    for (int i = 0; i < 100; i++) tick();
    {
        int32_t a0 = Stepper_AngleTenths();
        int32_t s0 = Stepper_TenthsToSteps(a0);
        for (int i = 0; i < 50; i++) Stepper_OnTick();      /* main estuvo ocupado: 50 ticks juntos */
        Stepper_Service();
        CHECK(Stepper_TenthsToSteps(Stepper_AngleTenths()) - s0 == 1);          /* solo un paso */
        Stepper_Service();                                  /* ya no queda nada pendiente */
        CHECK(Stepper_TenthsToSteps(Stepper_AngleTenths()) - s0 == 1);
        Stepper_OnTick(); Stepper_OnTick();                 /* dos pendientes: se aceptan los dos */
        Stepper_Service(); Stepper_Service();
        CHECK(Stepper_TenthsToSteps(Stepper_AngleTenths()) - s0 == 3);
    }
    Stepper_Stop();

    /* ---- recorridos al azar ---- */
    Stepper_Init();
    srand(7);
    {
        long moves = 0;
        int32_t prevSteps = 0;
        for (int n = 0; n < 3000; n++) {
            int32_t t = rand() % 1801;
            Stepper_GoToTenths(t);
            int guard = 0;
            while (Stepper_Busy() && guard++ < 5000) {
                tick();
                int32_t st = Stepper_TenthsToSteps(Stepper_AngleTenths());
                int32_t d = st - prevSteps;
                CHECK(d >= -1 && d <= 1);                   /* nunca mas de un paso por tick */
                CHECK(st >= 0 && st <= (int32_t)(STEP_PER_REV / 2U));
                CHECK(phase_index(mask()) >= 0 || mask() == 0U);
                prevSteps = st;
                moves++;
            }
            CHECK(mask() == 0U);
            CHECK(Stepper_AngleTenths() == t);              /* ya llegado, informa el angulo pedido */
            {
                int32_t trueTenths = Stepper_StepsToTenths(Stepper_TenthsToSteps(t));
                CHECK(trueTenths - t <= 1 && t - trueTenths <= 1);       /* y el eje esta a menos de una decima */
            }
        }
        printf("3000 destinos al azar: %ld ticks, todos con llegada correcta\n", moves);
    }

    printf(fails ? "RESULTADO stepper: %d fallas\n" : "RESULTADO stepper: todo bien (%d fallas)\n", fails);
    return fails != 0;
}
