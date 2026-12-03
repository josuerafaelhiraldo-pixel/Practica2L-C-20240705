/* rgb.h - LED RGB externo (tres salidas, una resistencia de 330 ohm por color).
 * Verde = normal, amarillo = advertencia, rojo = alarma o falla. */
#ifndef RGB_H
#define RGB_H

typedef enum {
    RGB_OFF = 0,
    RGB_GREEN,
    RGB_YELLOW,     /* rojo + verde */
    RGB_RED
} RgbColor;

/* Apaga el LED. Despues de MX_GPIO_Init. */
void Rgb_Init(void);

void Rgb_Set(RgbColor c);

#endif /* RGB_H */
