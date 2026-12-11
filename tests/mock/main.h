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
#endif
