#ifndef STUB_HAL_H
#define STUB_HAL_H
#include <stdint.h>
typedef struct { int id; } GPIO_TypeDef;
extern GPIO_TypeDef sim_GPIOA, sim_GPIOB, sim_GPIOC;
#define GPIOA (&sim_GPIOA)
#define GPIOB (&sim_GPIOB)
#define GPIOC (&sim_GPIOC)
#define GPIO_PIN_0  ((uint16_t)0x0001)
#define GPIO_PIN_1  ((uint16_t)0x0002)
#define GPIO_PIN_3  ((uint16_t)0x0008)
#define GPIO_PIN_4  ((uint16_t)0x0010)
#define GPIO_PIN_5  ((uint16_t)0x0020)
#define GPIO_PIN_6  ((uint16_t)0x0040)
#define GPIO_PIN_7  ((uint16_t)0x0080)
#define GPIO_PIN_8  ((uint16_t)0x0100)
#define GPIO_PIN_9  ((uint16_t)0x0200)
#define GPIO_PIN_10 ((uint16_t)0x0400)
#define GPIO_PIN_13 ((uint16_t)0x2000)
#define GPIO_PIN_14 ((uint16_t)0x4000)
#define GPIO_PIN_15 ((uint16_t)0x8000)
typedef enum { GPIO_PIN_RESET = 0, GPIO_PIN_SET = 1 } GPIO_PinState;
GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *p, uint16_t pin);
void HAL_GPIO_WritePin(GPIO_TypeDef *p, uint16_t pin, GPIO_PinState s);

typedef enum { HAL_OK = 0, HAL_ERROR, HAL_BUSY, HAL_TIMEOUT } HAL_StatusTypeDef;

/* ---- TIM3 en captura de entrada (HC-SR04) ---- */
typedef struct { int id; } TIM_TypeDef;
extern TIM_TypeDef sim_TIM3;
#define TIM3 (&sim_TIM3)
extern TIM_TypeDef sim_TIM7;
#define TIM7 (&sim_TIM7)
typedef struct { TIM_TypeDef *Instance; uint32_t Channel; } TIM_HandleTypeDef;
#define TIM_CHANNEL_1                    0U
#define HAL_TIM_ACTIVE_CHANNEL_1         1U
#define TIM_INPUTCHANNELPOLARITY_RISING  0U
#define TIM_INPUTCHANNELPOLARITY_FALLING 2U
#define TIM_FLAG_CC1                     2U
#define TIM_FLAG_UPDATE                  1U
HAL_StatusTypeDef HAL_TIM_Base_Start_IT(TIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_TIM_Base_Start(TIM_HandleTypeDef *h);
void sim_tim_arr(uint32_t arr);
#define __HAL_TIM_SET_AUTORELOAD(h, a)  sim_tim_arr(a)
/* ---- DAC1 con DMA ---- */
typedef struct { int dummy; } DAC_HandleTypeDef;
#define DAC_CHANNEL_1    0U
#define DAC_ALIGN_12B_R  0U
HAL_StatusTypeDef HAL_DAC_Start_DMA(DAC_HandleTypeDef *h, uint32_t ch, uint32_t *p, uint32_t len, uint32_t align);
uint32_t sim_tim_counter(void);                 /* cada lectura avanza 1 us de CPU simulado */
void     sim_tim_polarity(uint32_t p);
#define __HAL_TIM_GET_COUNTER(h)                  sim_tim_counter()
#define __HAL_TIM_SET_CAPTUREPOLARITY(h, ch, p)   sim_tim_polarity(p)
#define __HAL_TIM_CLEAR_FLAG(h, f)                ((void)0)
HAL_StatusTypeDef HAL_TIM_IC_Start_IT(TIM_HandleTypeDef *h, uint32_t ch);
uint32_t          HAL_TIM_ReadCapturedValue(TIM_HandleTypeDef *h, uint32_t ch);

/* ---- ADC1 por DMA ---- */
typedef struct { int dummy; } ADC_HandleTypeDef;
HAL_StatusTypeDef HAL_ADC_Start_DMA(ADC_HandleTypeDef *h, uint32_t *p, uint32_t n);
typedef struct { int dummy; } I2C_HandleTypeDef;
HAL_StatusTypeDef HAL_I2C_Master_Transmit_IT(I2C_HandleTypeDef *h, uint16_t addr, uint8_t *p, uint16_t n);
HAL_StatusTypeDef HAL_I2C_DeInit(I2C_HandleTypeDef *h);
#endif
