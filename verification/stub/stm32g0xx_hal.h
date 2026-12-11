/* Stub chi de bien dich thu (khong nop): khai bao phan HAL dung chung ma code
 * nhom goi. Thu vien myI2C that la ST HAL I2C doi ten, nam trong project CubeIDE. */
#ifndef VERIFY_STM32G0XX_HAL_H
#define VERIFY_STM32G0XX_HAL_H
#include <stdint.h>
#include <stddef.h>
#include "stm32g0xx.h"
typedef enum { HAL_OK = 0x00U, HAL_ERROR = 0x01U, HAL_BUSY = 0x02U, HAL_TIMEOUT = 0x03U } HAL_StatusTypeDef;
typedef struct { uint32_t dummy; } UART_HandleTypeDef;
uint32_t HAL_GetTick(void);
void HAL_Delay(uint32_t Delay);
uint32_t HAL_RCC_GetPCLK1Freq(void);
#define RCC_PERIPHCLK_I2C1 0x00000001U
uint32_t HAL_RCCEx_GetPeriphCLKFreq(uint32_t PeriphClk);
void HAL_NVIC_DisableIRQ(IRQn_Type IRQn);
void HAL_NVIC_EnableIRQ(IRQn_Type IRQn);
void HAL_GPIO_TogglePin(GPIO_TypeDef *GPIOx, uint16_t GPIO_Pin);
HAL_StatusTypeDef HAL_UART_Transmit(UART_HandleTypeDef *huart, const uint8_t *pData, uint16_t Size, uint32_t Timeout);
#define LED_GREEN_GPIO_Port GPIOA
#define LED_GREEN_Pin       ((uint16_t)0x0020U)
#endif
