/* Mock (chi de test tren PC). */
#ifndef MOCK_MAIN_H
#define MOCK_MAIN_H
#include <stdint.h>
#include <stddef.h>
typedef enum { HAL_OK = 0, HAL_ERROR = 1, HAL_BUSY = 2, HAL_TIMEOUT = 3 } HAL_StatusTypeDef;
typedef struct { uint32_t id; } I2C_TypeDef;
extern I2C_TypeDef mock_i2c1;
#define I2C1 (&mock_i2c1)
typedef enum { I2C1_IRQn = 23 } IRQn_Type;
uint32_t HAL_GetTick(void);
void HAL_Delay(uint32_t ms);
void HAL_NVIC_DisableIRQ(IRQn_Type IRQn);
void HAL_NVIC_EnableIRQ(IRQn_Type IRQn);
void Error_Handler(void);

/* GPIO toi thieu cho Demo_BusRecover (PB8 = SCL, PB9 = SDA). */
typedef struct { uint32_t id; } GPIO_TypeDef;
extern GPIO_TypeDef mock_gpiob;
#define GPIOB (&mock_gpiob)
typedef struct { uint32_t Pin; uint32_t Mode; uint32_t Pull; uint32_t Speed; uint32_t Alternate; } GPIO_InitTypeDef;
typedef enum { GPIO_PIN_RESET = 0, GPIO_PIN_SET = 1 } GPIO_PinState;
#define GPIO_PIN_8           ((uint16_t)0x0100U)
#define GPIO_PIN_9           ((uint16_t)0x0200U)
#define GPIO_MODE_OUTPUT_PP  0x00000001U
#define GPIO_MODE_OUTPUT_OD  0x00000011U
#define GPIO_NOPULL          0x00000000U
#define GPIO_SPEED_FREQ_LOW  0x00000000U
#define __HAL_RCC_GPIOB_CLK_ENABLE() do { } while (0)
void HAL_GPIO_Init(GPIO_TypeDef *GPIOx, GPIO_InitTypeDef *GPIO_Init);
void HAL_GPIO_WritePin(GPIO_TypeDef *GPIOx, uint16_t GPIO_Pin, GPIO_PinState PinState);
GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *GPIOx, uint16_t GPIO_Pin);
#endif
