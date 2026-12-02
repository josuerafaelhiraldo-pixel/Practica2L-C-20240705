/* sonic.h - Velocidad del sonido y distancia a partir del eco del HC-SR04.
 * Funciones puras (enteros): se prueban en el PC.
 *
 *   v = 331.3 + 0.606 * T            [m/s, T en grados C]
 *   d = t * (331.3 + 0.606 * T) / 20000   [cm, t en us]   (el eco va y vuelve: se divide entre 2)
 */
#ifndef SONIC_H
#define SONIC_H

#include <stdint.h>

/* Velocidad del sonido en decimas de m/s. tempTenths en decimas de grado C (200 = 20,0 C). */
int32_t Sonic_SpeedDms(int32_t tempTenths);

/* Distancia en decimas de cm para un eco de echo_us microsegundos. Redondea al mas cercano. */
int32_t Sonic_DistTenths(uint32_t echo_us, int32_t tempTenths);

#endif /* SONIC_H */
