/* pot.h - Potenciometro en PA0 (ADC1 canal 0): umbral de alarma de 5 a 200 cm (ADC-01).
 *
 * Lee la ultima conversion que el DMA dejo en analog.c, promedia POT_WINDOW muestras tomadas
 * cada POT_SAMPLE_MS y convierte el promedio a centimetros. Sin interrupciones propias. */
#ifndef POT_H
#define POT_H

#include <stdint.h>

void Pot_Init(void);

/* Se llama cada 1 ms. */
void Pot_Service(uint32_t now_ms);

/* Umbral en cm, de THR_MIN_CM a THR_MAX_CM. Hasta que la ventana se llena vale APP_THR_DEFAULT_CM. */
int32_t Pot_ThresholdCm(void);

/* Promedio crudo de 12 bits, para depurar. */
uint16_t Pot_RawMean(void);

/* Conversion pura: de POT_RAW_LO hacia abajo -> THR_MIN_CM, de POT_RAW_HI hacia arriba -> THR_MAX_CM,
 * lineal y redondeada entre los dos. */
int32_t Pot_RawToCm(uint16_t raw);

#endif /* POT_H */
