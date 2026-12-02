/* keypad.h - Teclado matricial 4x4 con antirrebote (GPIO-01).
 *
 * Las 4 filas son salidas (reposo en alto) y las 4 columnas son entradas con pull-up.
 * Keypad_Service() se llama cada 1 ms desde main: en cada llamada lee la fila que lleva 1 ms
 * en bajo y pasa a la siguiente. No espera ni usa interrupciones.
 * Una tecla se acepta cuando el barrido completo da lo mismo KP_STABLE_SCANS veces seguidas
 * (24 ms); se entrega una sola vez al pulsarla, sin repeticion mientras se mantiene. */
#ifndef KEYPAD_H
#define KEYPAD_H

#include <stdint.h>
#include <stdbool.h>

void     Keypad_Init(void);          /* despues de MX_GPIO_Init(): filas en alto */
void     Keypad_Service(void);       /* cada 1 ms */
bool     Keypad_GetKey(char *key);   /* siguiente tecla pulsada; false si no hay */
uint16_t Keypad_Mask(void);          /* teclas estables ahora (un bit por tecla); para pruebas */
uint32_t Keypad_Dropped(void);       /* teclas perdidas porque la cola estaba llena */

#endif /* KEYPAD_H */
