/* analog.h - Lecturas del ADC1 por DMA (potenciometro y NTC).
 *
 * ADC1 convierte sin parar los canales de la lista (escaneo) y el DMA en modo circular deja
 * el ultimo resultado de cada canal en un arreglo. Ninguna interrupcion llega al programa:
 * main solo lee el arreglo cuando lo necesita.
 *
 * Orden de los canales en CubeMX (Rank): 1 = IN0 (PA0, potenciometro), 2 = IN1 (PA1, NTC). */
#ifndef ANALOG_H
#define ANALOG_H

#include <stdint.h>
#include <stdbool.h>

/* Arranca ADC1 con DMA circular. Se llama una vez, despues de MX_DMA_Init y MX_ADC1_Init. */
void Analog_Init(void);

/* Falso si el HAL no pudo arrancar el ADC con DMA. */
bool Analog_Running(void);

/* Ultima conversion de 12 bits (0 a 4095). */
uint16_t Analog_Pot(void);
uint16_t Analog_Ntc(void);

#endif /* ANALOG_H */
