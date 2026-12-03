/* Prueba del LED RGB: cada color enciende los pines correctos para la polaridad elegida. */
#include <stdio.h>
#include <stdbool.h>
#include "rgb.h"
#include "app_config.h"
#include "main.h"

GPIO_TypeDef sim_GPIOA, sim_GPIOB, sim_GPIOC;
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FALLA l.%d: %s\n", __LINE__, #c); fails++; } } while (0)
static int lvl[3] = { -1, -1, -1 };    /* R, G, B */

void HAL_GPIO_WritePin(GPIO_TypeDef *p, uint16_t pin, GPIO_PinState s)
{
    int v = (s == GPIO_PIN_SET);
    if (p == LED_R_GPIO_Port && pin == LED_R_Pin) lvl[0] = v;
    else if (p == LED_G_GPIO_Port && pin == LED_G_Pin) lvl[1] = v;
    else if (p == LED_B_GPIO_Port && pin == LED_B_Pin) lvl[2] = v;
    else { printf("FALLA: pin ajeno\n"); fails++; }
}
GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *p, uint16_t pin) { (void)p; (void)pin; return GPIO_PIN_SET; }

/* encendido = nivel alto en catodo comun, nivel bajo en anodo comun */
#define ON   (RGB_COMMON_ANODE ? 0 : 1)
#define OFF  (RGB_COMMON_ANODE ? 1 : 0)

static bool is(int r, int g, int b) { return lvl[0] == r && lvl[1] == g && lvl[2] == b; }

int main(void)
{
    printf("polaridad: %s\n", RGB_COMMON_ANODE ? "anodo comun" : "catodo comun");
    Rgb_Init();
    CHECK(is(OFF, OFF, OFF));
    Rgb_Set(RGB_GREEN);  CHECK(is(OFF, ON, OFF));
    Rgb_Set(RGB_YELLOW); CHECK(is(ON, ON, OFF));
    Rgb_Set(RGB_RED);    CHECK(is(ON, OFF, OFF));
    Rgb_Set(RGB_OFF);    CHECK(is(OFF, OFF, OFF));
    Rgb_Set(RGB_RED);    Rgb_Set(RGB_GREEN); CHECK(is(OFF, ON, OFF));          /* el cambio apaga lo que sobra */
    printf(fails ? "RESULTADO rgb: %d fallas\n" : "RESULTADO rgb: todo bien (%d fallas)\n", fails);
    return fails != 0;
}
