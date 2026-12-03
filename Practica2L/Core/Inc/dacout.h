/* dacout.h - Salida analogica por DAC1 canal 1 (PA4): voltaje proporcional a la distancia y
 * tono de alarma (DAC-01).
 *
 * TIM2 dispara al DAC y el DMA, en modo circular, le pasa una tabla de 2 muestras: todo ocurre
 * en hardware, sin interrupciones del programa. Para un voltaje las dos muestras valen lo mismo;
 * para un tono son alto y bajo y TIM2 corre al doble de la frecuencia. Un tono reemplaza al voltaje
 * mientras suena; al terminar, vuelve el voltaje de la ultima distancia. */
#ifndef DACOUT_H
#define DACOUT_H

#include <stdint.h>
#include <stdbool.h>

/* Arranca TIM2 y el DAC con DMA. Despues de MX_DMA_Init, MX_DAC_Init y MX_TIM2_Init. */
void Dac_Init(void);

/* Falso si el HAL no pudo arrancar el DAC con DMA. */
bool Dac_Running(void);

/* Distancia en decimas de cm. Un valor negativo (sin eco) deja la salida en 0 V.
 * 10 mV por cm, hasta 3,0 V a 300 cm. Si hay un tono sonando, se guarda y se aplica cuando termine. */
void Dac_SetDistanceTenths(int32_t distTenths);

void Dac_ToneOn(void);
void Dac_ToneOff(void);
bool Dac_ToneIsOn(void);

/* Conversion pura: codigo de 12 bits para esa distancia. */
uint16_t Dac_CodeForTenths(int32_t distTenths);

#endif /* DACOUT_H */
