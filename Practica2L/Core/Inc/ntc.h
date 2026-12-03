/* ntc.h - Temperatura con un NTC de 10 k (reemplaza al sensor digital P3T1755).
 *
 * Divisor: 3V3 - R fija de 10 k - A1 (PA1) - NTC - GND. La lectura del ADC es proporcional a
 * R_ntc / (R_ntc + R_fija), se convierte a temperatura con la ecuacion Beta:
 *     1/T = 1/T0 + ln(R / R0) / B          (T en kelvin, T0 = 298,15 K)
 * Se promedian NTC_WINDOW muestras (una cada NTC_SAMPLE_MS) para quitar el ruido del ADC.
 *
 * Si la lectura queda fuera de la ventana valida (NTC desconectado o en corto) durante
 * NTC_FAULT_SAMPLES evaluaciones seguidas, se declara falla: la temperatura pasa a ser el valor
 * de respaldo APP_TEMP_DEFAULT_TENTHS (20,0 C) y se genera un evento para avisar por la UART.
 * Cuando la lectura vuelve a ser valida NTC_OK_SAMPLES veces seguidas, se declara recuperado. */
#ifndef NTC_H
#define NTC_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    NTC_EVT_NONE = 0,
    NTC_EVT_FAULT,          /* acaba de fallar: se usa el valor de respaldo */
    NTC_EVT_RECOVERED       /* volvio a leer bien */
} NtcEvent;

void Ntc_Init(void);

/* Se llama cada 1 ms. Toma una muestra cada NTC_SAMPLE_MS. */
void Ntc_Service(uint32_t now_ms);

/* Temperatura en decimas de grado C: la medida, o el respaldo si el NTC esta en falla. */
int32_t Ntc_TempTenths(void);

bool Ntc_IsFault(void);

/* Devuelve un evento nuevo una sola vez; despues NTC_EVT_NONE. */
NtcEvent Ntc_PollEvent(void);

/* Promedio actual del ADC (0 a 4095): sirve para calibrar y depurar. */
uint16_t Ntc_RawMean(void);

/* Conversion pura. Devuelve false si 'raw' esta fuera de [NTC_RAW_MIN, NTC_RAW_MAX]. */
bool Ntc_RawToTenths(uint16_t raw, int32_t *tenths);

#endif /* NTC_H */
