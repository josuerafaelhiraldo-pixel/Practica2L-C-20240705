/* Prueba del potenciometro: promedio de 16 muestras, conversion a cm, zona muerta, extremos. */
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include "pot.h"
#include "analog.h"
#include "app_config.h"

static int fails;
/* valor ideal con la calibracion: recta entre (LO, MIN) y (HI, MAX), recortada */
static double IDEAL(int r)
{
    double x = (double)r;
    if (x <= POT_RAW_LO) return THR_MIN_CM;
    if (x >= POT_RAW_HI) return THR_MAX_CM;
    return THR_MIN_CM + (x - POT_RAW_LO) * (THR_MAX_CM - THR_MIN_CM) / (double)(POT_RAW_HI - POT_RAW_LO);
}
#define CHECK(c) do { if (!(c)) { printf("FALLA l.%d: %s\n", __LINE__, #c); fails++; } } while (0)

static uint16_t fk_raw;
static bool     fk_running = true;
void     Analog_Init(void) {}
bool     Analog_Running(void) { return fk_running; }
uint16_t Analog_Pot(void) { return fk_raw; }
uint16_t Analog_Ntc(void) { return 0; }

static uint32_t now;
static void run(uint32_t ms) { for (uint32_t i = 0; i < ms; i++) { now++; Pot_Service(now); } }

int main(void)
{
    /* ---- conversion pura ---- */
    printf("0 -> %d cm, 2048 -> %d cm, 4095 -> %d cm\n", (int)Pot_RawToCm(0), (int)Pot_RawToCm(2048), (int)Pot_RawToCm(4095));
    CHECK(Pot_RawToCm(0) == THR_MIN_CM);
    CHECK(Pot_RawToCm(POT_RAW_LO) == THR_MIN_CM);
    CHECK(Pot_RawToCm(POT_RAW_LO + 1U) >= THR_MIN_CM);
    CHECK(Pot_RawToCm(POT_RAW_HI) == THR_MAX_CM);
    CHECK(Pot_RawToCm(POT_RAW_HI - 1U) <= THR_MAX_CM);
    CHECK(Pot_RawToCm(4095) == THR_MAX_CM);
    /* lo que mide el montaje real: abajo ~6, arriba ~3910 (con ruido hasta 3899..3919) */
    CHECK(Pot_RawToCm(8) == THR_MIN_CM);
    CHECK(Pot_RawToCm(3899) == THR_MAX_CM);
    CHECK(Pot_RawToCm(3919) == THR_MAX_CM);
    CHECK(Pot_RawToCm(9999) == THR_MAX_CM);                     /* se recorta */
    {
        int32_t prev = -1;
        for (uint32_t r = 0; r <= 4095; r++) {
            int32_t c = Pot_RawToCm((uint16_t)r);
            CHECK(c >= THR_MIN_CM && c <= THR_MAX_CM);
            CHECK(c >= prev);                                   /* nunca baja al subir el voltaje */
            prev = c;
            /* error contra el valor ideal: medio cm como mucho */
            double ideal = IDEAL(r);
            CHECK((double)c - ideal <= 0.5001 && ideal - (double)c <= 0.5001);
        }
    }

    /* ---- arranque: hasta llenar la ventana vale el respaldo ---- */
    fk_raw = 2048;
    Pot_Init();
    CHECK(Pot_ThresholdCm() == APP_THR_DEFAULT_CM);
    now = 1000;
    Pot_Service(now);                                           /* primera llamada: toma la primera muestra */
    run((POT_WINDOW - 2U) * POT_SAMPLE_MS);
    CHECK(Pot_ThresholdCm() == APP_THR_DEFAULT_CM);             /* faltan muestras */
    run(3U * POT_SAMPLE_MS);
    printf("ventana llena: pot=%u thr=%d cm\n", (unsigned)Pot_RawMean(), (int)Pot_ThresholdCm());
    CHECK(Pot_RawMean() == 2048);
    CHECK(Pot_ThresholdCm() == Pot_RawToCm(2048));

    /* ---- una muestra cada POT_SAMPLE_MS, no mas ---- */
    {
        Pot_Init(); now = 5000; fk_raw = 1000;
        Pot_Service(now);
        run(POT_WINDOW * POT_SAMPLE_MS);
        CHECK(Pot_RawMean() == 1000);
        fk_raw = 3000;
        run(POT_SAMPLE_MS - 1U);                                /* todavia no toca otra muestra */
        CHECK(Pot_RawMean() == 1000);
        run(1U);
        CHECK(Pot_RawMean() == (uint16_t)((15U * 1000U + 3000U + 8U) / 16U));   /* una muestra nueva entre 16 */
        /* promedio: una sola muestra distinta mueve el promedio 1/16 de la diferencia */
        printf("una muestra de 3000 entre 15 de 1000: promedio = %u\n", (unsigned)Pot_RawMean());
    }

    /* ---- zona muerta: el ruido no cambia el umbral ---- */
    fk_raw = 2000;
    Pot_Init(); now = 0; Pot_Service(now); run(POT_WINDOW * POT_SAMPLE_MS + 50);
    {
        int32_t t0 = Pot_ThresholdCm();
        int changes = 0;
        srand(3);
        for (int i = 0; i < 20000; i++) {
            fk_raw = (uint16_t)(2000 + (rand() % 11) - 5);      /* +-5 cuentas de ruido */
            int32_t before = Pot_ThresholdCm();
            run(1);
            if (Pot_ThresholdCm() != before) changes++;
        }
        printf("20000 ms con ruido de +-5 cuentas: umbral %d cm, cambios = %d\n", (int)t0, changes);
        CHECK(changes == 0);
        CHECK(Pot_ThresholdCm() == t0);
    }
    /* un movimiento real si cambia el umbral */
    fk_raw = 2040;
    run(POT_WINDOW * POT_SAMPLE_MS + 20);
    CHECK(Pot_ThresholdCm() == Pot_RawToCm(2040));

    /* ---- extremos del recorrido ---- */
    fk_raw = 0;
    run(POT_WINDOW * POT_SAMPLE_MS + 20);
    CHECK(Pot_ThresholdCm() == THR_MIN_CM);
    fk_raw = 4095;
    run(POT_WINDOW * POT_SAMPLE_MS + 20);
    CHECK(Pot_ThresholdCm() == THR_MAX_CM);
    fk_raw = 4090;                                              /* casi en el tope: el extremo siempre cuenta */
    run(POT_WINDOW * POT_SAMPLE_MS + 20);
    CHECK(Pot_ThresholdCm() == THR_MAX_CM);
    fk_raw = 3910;                                              /* tope real del montaje: da 200 cm */
    run(POT_WINDOW * POT_SAMPLE_MS + 20);
    CHECK(Pot_ThresholdCm() == THR_MAX_CM);
    fk_raw = 6;
    run(POT_WINDOW * POT_SAMPLE_MS + 20);
    CHECK(Pot_ThresholdCm() == THR_MIN_CM);
    printf("extremos: 0 -> %d cm, 4095 -> %d cm\n", (int)THR_MIN_CM, (int)THR_MAX_CM);

    /* ---- barrido lento de todo el recorrido: el umbral sigue al potenciometro a menos de 1 cm ---- */
    {
        int32_t prev = 0; int worst = 0;
        for (int r = 0; r <= 4095; r += 7) {
            fk_raw = (uint16_t)r;
            run(POT_WINDOW * POT_SAMPLE_MS + 20);
            int32_t c = Pot_ThresholdCm();
            double ideal = IDEAL(r);
            int err = (int)((double)c > ideal ? (double)c - ideal + 0.999 : ideal - (double)c + 0.999);
            if (err > worst) worst = err;
            CHECK(c >= prev);
            prev = c;
        }
        printf("barrido completo: error maximo del umbral < %d cm\n", worst);
        CHECK(worst <= 2);                               /* zona muerta 0,6 cm + redondeo 0,5 cm */
    }

    /* ---- vuelta del contador de ms ---- */
    Pot_Init(); fk_raw = 3000; now = 0xFFFFFF00U; Pot_Service(now);
    run(POT_WINDOW * POT_SAMPLE_MS + 400);                      /* pasa por cero */
    CHECK(Pot_RawMean() == 3000);
    CHECK(Pot_ThresholdCm() == Pot_RawToCm(3000));

    printf(fails ? "RESULTADO pot: %d fallas\n" : "RESULTADO pot: todo bien (%d fallas)\n", fails);
    return fails != 0;
}
