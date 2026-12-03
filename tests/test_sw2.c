/* Prueba de SW2: un solo aviso por pulsacion, rebotes ignorados, vuelta del contador de ms. */
#include <stdio.h>
#include <stdbool.h>
#include "sw2.h"
#include "app_config.h"
#include "main.h"

GPIO_TypeDef sim_GPIOA, sim_GPIOB, sim_GPIOC;
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin);
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FALLA l.%d: %s\n", __LINE__, #c); fails++; } } while (0)

int main(void)
{
    Sw2_Init();
    CHECK(!Sw2_Poll(0));

    HAL_GPIO_EXTI_Callback(B1_Pin);
    CHECK(Sw2_Poll(100));                    /* la pulsacion se avisa */
    CHECK(!Sw2_Poll(101));                   /* una sola vez */

    /* rebote: varios flancos juntos dentro de la ventana */
    for (int i = 0; i < 6; i++) HAL_GPIO_EXTI_Callback(B1_Pin);
    CHECK(!Sw2_Poll(120));
    HAL_GPIO_EXTI_Callback(B1_Pin);
    CHECK(!Sw2_Poll(100 + SW2_DEBOUNCE_MS - 1U));          /* justo antes del limite */
    HAL_GPIO_EXTI_Callback(B1_Pin);
    CHECK(Sw2_Poll(100 + SW2_DEBOUNCE_MS));                /* en el limite ya cuenta */

    /* otro pin no es SW2 */
    HAL_GPIO_EXTI_Callback(GPIO_PIN_6);
    CHECK(!Sw2_Poll(1000));

    /* vuelta del contador de milisegundos */
    HAL_GPIO_EXTI_Callback(B1_Pin);
    CHECK(Sw2_Poll(0xFFFFFFF0U));
    HAL_GPIO_EXTI_Callback(B1_Pin);
    CHECK(!Sw2_Poll(0x00000010U));           /* 32 ms despues, pasando por cero: dentro de la ventana */
    HAL_GPIO_EXTI_Callback(B1_Pin);
    CHECK(Sw2_Poll(0x00000040U));            /* 80 ms despues: cuenta */

    /* lo ocurrido antes de Sw2_Init se descarta */
    HAL_GPIO_EXTI_Callback(B1_Pin);
    Sw2_Init();
    CHECK(!Sw2_Poll(5000));
    HAL_GPIO_EXTI_Callback(B1_Pin);
    CHECK(Sw2_Poll(5001));                   /* despues de Init el primer aviso no tiene ventana previa */

    printf(fails ? "RESULTADO sw2: %d fallas\n" : "RESULTADO sw2: todo bien (%d fallas)\n", fails);
    return fails != 0;
}
