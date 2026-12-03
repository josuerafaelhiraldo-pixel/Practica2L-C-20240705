/* Prueba del DAC: conversion de distancia a codigo, tabla del DMA, voltaje y tono. */
#include <stdio.h>
#include <stdbool.h>
#include "dacout.h"
#include "app_config.h"
#include "main.h"
#include "dac.h"
#include "tim.h"

GPIO_TypeDef sim_GPIOA, sim_GPIOB, sim_GPIOC;
TIM_TypeDef sim_TIM2;
TIM_HandleTypeDef htim2, htim3, htim7;
DAC_HandleTypeDef hdac;
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FALLA l.%d: %s\n", __LINE__, #c); fails++; } } while (0)

static volatile uint16_t *tbl;          /* tabla que el "DMA" lee */
static uint32_t tblLen, arr, dmaStarts, timStarts;
static HAL_StatusTypeDef dmaResult = HAL_OK, timResult = HAL_OK;

void sim_tim_arr(uint32_t a) { arr = a; }
HAL_StatusTypeDef HAL_DAC_Start_DMA(DAC_HandleTypeDef *h, uint32_t ch, uint32_t *p, uint32_t len, uint32_t align)
{
    (void)h;
    CHECK(ch == DAC_CHANNEL_1);
    CHECK(align == DAC_ALIGN_12B_R);
    CHECK(((uintptr_t)p % 4U) == 0U);                           /* alineada para el DMA */
    tbl = (volatile uint16_t *)p; tblLen = len; dmaStarts++;
    return dmaResult;
}
HAL_StatusTypeDef HAL_TIM_Base_Start(TIM_HandleTypeDef *h) { (void)h; timStarts++; return timResult; }

int main(void)
{
    /* ---- conversion: 10 mV por cm ---- */
    printf("0 cm -> %u, 100 cm -> %u, 150 cm -> %u, 300 cm -> %u, 400 cm -> %u\n",
           (unsigned)Dac_CodeForTenths(0), (unsigned)Dac_CodeForTenths(1000), (unsigned)Dac_CodeForTenths(1500),
           (unsigned)Dac_CodeForTenths(3000), (unsigned)Dac_CodeForTenths(4000));
    CHECK(Dac_CodeForTenths(0) == 0);
    CHECK(Dac_CodeForTenths(3000) == 3723);                     /* 3,0 V de 3,3 V: 3000 / 3300 * 4095 */
    CHECK(Dac_CodeForTenths(4000) == 3723);                     /* mas lejos de 300 cm no pasa de 3,0 V */
    CHECK(Dac_CodeForTenths(100000) == 3723);
    CHECK(Dac_CodeForTenths(-1) == 0);                          /* sin eco: 0 V */
    CHECK(Dac_CodeForTenths(-5000) == 0);
    {
        uint16_t prev = 0;
        for (int32_t t = 0; t <= 3000; t++) {
            uint16_t c = Dac_CodeForTenths(t);
            double ideal = (double)t / 3300.0 * 4095.0;         /* t decimas de cm = t mV */
            CHECK(c >= prev);
            CHECK((double)c - ideal <= 0.5001 && ideal - (double)c <= 0.5001);   /* error de media cuenta */
            prev = c;
        }
        printf("0 a 300,0 cm: monotona y con error maximo de media cuenta (%.2f mV)\n", 0.5 * 3300.0 / 4095.0);
    }

    /* ---- arranque ---- */
    Dac_Init();
    CHECK(dmaStarts == 1 && timStarts == 1);
    CHECK(tblLen == 2U);
    CHECK(Dac_Running());
    CHECK(tbl[0] == 0 && tbl[1] == 0);
    CHECK(arr == DAC_VOLT_ARR);
    CHECK(!Dac_ToneIsOn());

    /* ---- voltaje ---- */
    Dac_SetDistanceTenths(1000);                                /* 100 cm = 1,0 V */
    CHECK(tbl[0] == Dac_CodeForTenths(1000) && tbl[1] == tbl[0]);
    printf("100 cm -> codigo %u = %.3f V\n", (unsigned)tbl[0], (double)tbl[0] * 3.3 / 4095.0);
    Dac_SetDistanceTenths(-1);
    CHECK(tbl[0] == 0 && tbl[1] == 0);
    Dac_SetDistanceTenths(2000);
    CHECK(arr == DAC_VOLT_ARR);

    /* ---- tono: alto y bajo, a la frecuencia pedida ---- */
    Dac_ToneOn();
    CHECK(Dac_ToneIsOn());
    CHECK(tbl[0] == 3723 && tbl[1] == 0);
    CHECK(arr == (uint32_t)(DAC_TIM_HZ / (2UL * ALARM_TONE_HZ) - 1UL));
    {
        double f = (double)DAC_TIM_HZ / ((double)(arr + 1U) * 2.0);
        printf("tono: ARR = %u, frecuencia = %.1f Hz, alto = %u (%.2f V), bajo = %u\n", (unsigned)arr, f,
               (unsigned)tbl[0], (double)tbl[0] * 3.3 / 4095.0, (unsigned)tbl[1]);
        CHECK(f > ALARM_TONE_HZ - 0.5 && f < ALARM_TONE_HZ + 0.5);
    }
    Dac_ToneOn();                                               /* repetir no cambia nada */
    CHECK(tbl[0] == 3723 && tbl[1] == 0);

    /* mientras suena, una distancia nueva se guarda pero no pisa el tono */
    Dac_SetDistanceTenths(500);
    CHECK(tbl[0] == 3723 && tbl[1] == 0);
    CHECK(arr == (uint32_t)(DAC_TIM_HZ / (2UL * ALARM_TONE_HZ) - 1UL));

    /* al apagar el tono vuelve el voltaje de la ultima distancia */
    Dac_ToneOff();
    CHECK(!Dac_ToneIsOn());
    CHECK(tbl[0] == Dac_CodeForTenths(500) && tbl[1] == tbl[0]);
    CHECK(arr == DAC_VOLT_ARR);
    Dac_ToneOff();                                              /* repetir tampoco */
    CHECK(tbl[0] == Dac_CodeForTenths(500));

    /* sin eco mientras suena el tono: al terminar queda en 0 V */
    Dac_ToneOn(); Dac_SetDistanceTenths(-1); Dac_ToneOff();
    CHECK(tbl[0] == 0 && tbl[1] == 0);

    /* ---- fallas del HAL ---- */
    dmaResult = HAL_ERROR;
    Dac_Init();
    CHECK(!Dac_Running());
    dmaResult = HAL_OK; timResult = HAL_ERROR;
    Dac_Init();
    CHECK(!Dac_Running());
    timResult = HAL_OK;
    Dac_Init();
    CHECK(Dac_Running());

    printf(fails ? "RESULTADO dac: %d fallas\n" : "RESULTADO dac: todo bien (%d fallas)\n", fails);
    return fails != 0;
}
