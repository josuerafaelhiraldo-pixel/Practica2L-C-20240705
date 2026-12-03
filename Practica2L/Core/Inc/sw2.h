/* sw2.h - SW2: boton B1 de la placa (PC13) por interrupcion externa (GPIO-04).
 *
 * El boton tiene resistencia de subida: en reposo da 1 y al pulsarlo baja a 0. La interrupcion
 * (flanco de bajada) solo cuenta el evento; main lo lee con Sw2_Poll en cada vuelta, asi el motor
 * se detiene en menos de una vuelta del bucle principal (menos de 1 ms).
 *
 * Contextos:
 *   main : Sw2_Init, Sw2_Poll
 *   ISR  : Sw2_OnExti (la llama HAL_GPIO_EXTI_Callback, definida en sw2.c) */
#ifndef SW2_H
#define SW2_H

#include <stdint.h>
#include <stdbool.h>

/* Descarta lo ocurrido hasta ahora. Se llama una vez, al arrancar. */
void Sw2_Init(void);

/* Solo para la interrupcion. */
void Sw2_OnExti(void);

/* Verdadero una vez por pulsacion. Los flancos que llegan dentro de SW2_DEBOUNCE_MS del ultimo
 * aceptado (rebotes del boton) se ignoran. */
bool Sw2_Poll(uint32_t now_ms);

#endif /* SW2_H */
