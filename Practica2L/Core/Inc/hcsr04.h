/* hcsr04.h - Sensor de distancia HC-SR04: disparo por GPIO y medida del eco con TIM3 canal 1.
 *
 * TIM3 cuenta a 1 MHz (1 us por cuenta), de 16 bits. El pin de ECHO (PA6) esta en captura de
 * entrada: la interrupcion solo guarda la hora del flanco de subida y del de bajada. Todo lo
 * demas (disparar, vigilar el tiempo limite, validar el ancho) lo hace Hcsr04_Service desde main.
 *
 * Contextos:
 *   main : Hcsr04_Init, Hcsr04_Service, Hcsr04_Poll
 *   ISR  : Hcsr04_OnCapture (la llama HAL_TIM_IC_CaptureCallback, definida en hcsr04.c) */
#ifndef HCSR04_H
#define HCSR04_H

#include <stdint.h>

typedef enum {
    HC_NONE = 0,    /* todavia no hay resultado nuevo */
    HC_ECHO,        /* eco valido: *echo_us trae el ancho en microsegundos */
    HC_NOECHO       /* sin eco, o fuera de rango (ver HC_MIN_ECHO_US y HC_MAX_ECHO_US) */
} HcResult;

/* Arranca la captura de TIM3 canal 1 y deja TRIG en bajo. Despues de MX_TIM3_Init. */
void Hcsr04_Init(void);

/* Se llama cada 1 ms. Dispara una medida cada HC_PERIOD_MS y vigila el tiempo limite. */
void Hcsr04_Service(uint32_t now_ms);

/* Devuelve el resultado de la ultima medida terminada, una sola vez; despues HC_NONE hasta
 * que termine la siguiente. */
HcResult Hcsr04_Poll(uint32_t *echo_us);

/* Solo para la interrupcion de captura: 'counter' es el valor capturado de TIM3. */
void Hcsr04_OnCapture(uint16_t counter);

#endif /* HCSR04_H */
