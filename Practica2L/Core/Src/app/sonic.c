/* sonic.c - Velocidad del sonido y distancia a partir del eco del HC-SR04. */
#include "sonic.h"

int32_t Sonic_SpeedDms(int32_t tempTenths)
{
    /* 331.3 m/s -> 3313 decimas; 0.606 m/s por grado = 6.06 decimas por grado = 0.606 por decima de grado */
    int32_t corr = 606 * tempTenths;

    corr += (corr >= 0) ? 500 : -500;       /* redondeo al mas cercano */
    return 3313 + (corr / 1000);
}

int32_t Sonic_DistTenths(uint32_t echo_us, int32_t tempTenths)
{
    /* d[cm] = t * v / 20000 con v en m/s; en decimas de cm y con v en decimas de m/s:
     * d10 = t * v10 / 20000. Con t <= 30000 us y v10 <= 3600 el producto cabe en 32 bits. */
    uint32_t v10 = (uint32_t)Sonic_SpeedDms(tempTenths);
    uint32_t num = (echo_us * v10) + 10000U;

    return (int32_t)(num / 20000U);
}
