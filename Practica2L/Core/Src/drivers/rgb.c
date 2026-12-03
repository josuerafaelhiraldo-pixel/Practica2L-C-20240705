/* rgb.c - LED RGB por GPIO. La polaridad (catodo o anodo comun) se elige en app_config.h. */
#include "rgb.h"
#include "app_config.h"
#include "main.h"

#include <stdbool.h>

static void put(GPIO_TypeDef *port, uint16_t pin, bool on)
{
    /* catodo comun: encendido = nivel alto; anodo comun: encendido = nivel bajo */
    bool high = (on != (RGB_COMMON_ANODE != 0));

    HAL_GPIO_WritePin(port, pin, high ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void Rgb_Set(RgbColor c)
{
    put(LED_R_GPIO_Port, LED_R_Pin, (c == RGB_RED) || (c == RGB_YELLOW));
    put(LED_G_GPIO_Port, LED_G_Pin, (c == RGB_GREEN) || (c == RGB_YELLOW));
    put(LED_B_GPIO_Port, LED_B_Pin, false);
}

void Rgb_Init(void)
{
    Rgb_Set(RGB_OFF);
}
