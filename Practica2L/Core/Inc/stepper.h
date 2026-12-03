/* stepper.h - Motor paso a paso 28BYJ-48 con ULN2003 (GPIO-03, TMR-02, GPIO-04).
 *
 * TIM7 interrumpe cada 2,5 ms. La interrupcion solo cuenta el tick. Stepper_Service, desde main,
 * consume los ticks y da como maximo un paso por tick: asi el motor gira a 400 pasos por segundo
 * y las interrupciones quedan cortas. Con el motor quieto y despues de STEP_HOLD_TICKS ticks, las
 * cuatro bobinas se apagan (GPIO-03).
 *
 * Posicion: se cuenta en pasos desde el arranque. Al encender, donde este el eje es 0 grados.
 * El angulo valido va de 0 a 180 grados.
 *
 * Contextos:
 *   main : todas las funciones menos Stepper_OnTick
 *   ISR  : Stepper_OnTick (la llama HAL_TIM_PeriodElapsedCallback, en tick.c, para TIM7) */
#ifndef STEPPER_H
#define STEPPER_H

#include <stdint.h>
#include <stdbool.h>

/* Apaga las bobinas, pone posicion y destino en 0 y arranca TIM7 con interrupcion.
 * Despues de MX_TIM7_Init. */
void Stepper_Init(void);

/* Solo para la interrupcion de TIM7. */
void Stepper_OnTick(void);

/* Se llama en cada vuelta del bucle principal. */
void Stepper_Service(void);

/* Pide ir a un angulo en decimas de grado. Fuera de 0 a 1800 se recorta. */
void Stepper_GoToTenths(int32_t angleTenths);

/* Detiene el motor en el acto: el destino pasa a ser la posicion actual y las bobinas se apagan. */
void Stepper_Stop(void);

/* Angulo actual en decimas de grado: el de la cuenta de pasos mientras gira y, ya en el destino,
 * el angulo pedido (el eje queda a menos de 0,09 grados de el). */
int32_t Stepper_AngleTenths(void);

/* Verdadero mientras gira o tiene las bobinas puestas. */
bool Stepper_Busy(void);

/* Verdadero cuando el eje ya esta en el destino (aunque las bobinas sigan un instante con corriente). */
bool Stepper_AtTarget(void);

/* Conversiones puras, para probarlas en el PC. */
int32_t Stepper_TenthsToSteps(int32_t angleTenths);
int32_t Stepper_StepsToTenths(int32_t steps);

#endif /* STEPPER_H */
