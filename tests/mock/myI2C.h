/* Mock thu vien myI2C: chu ky giong ST HAL doi ten; hanh vi do tests/sim.c mo phong. */
#ifndef MYI2C_H
#define MYI2C_H
#include "main.h"
typedef struct { I2C_TypeDef *Instance; uint32_t ErrorCode; } myI2C_HandleTypeDef;
#define I2C_MEMADD_SIZE_8BIT      1U
#define I2C_ANALOGFILTER_ENABLE   0U
#define MYI2C_ERROR_BERR          0x01U
#define MYI2C_ERROR_ARLO          0x02U
#define MYI2C_ERROR_AF            0x04U
#define MYI2C_ERROR_OVR           0x08U
#define MYI2C_ERROR_TIMEOUT       0x20U
#define MYI2C_ERROR_INVALID_PARAM 0x200U
HAL_StatusTypeDef myI2C_Init(myI2C_HandleTypeDef *h);
HAL_StatusTypeDef myI2C_DeInit(myI2C_HandleTypeDef *h);
HAL_StatusTypeDef myI2CEx_ConfigAnalogFilter(myI2C_HandleTypeDef *h, uint32_t f);
HAL_StatusTypeDef myI2CEx_ConfigDigitalFilter(myI2C_HandleTypeDef *h, uint32_t f);
HAL_StatusTypeDef myI2C_Master_Transmit(myI2C_HandleTypeDef *h, uint16_t a, uint8_t *p, uint16_t n, uint32_t t);
HAL_StatusTypeDef myI2C_Mem_Write(myI2C_HandleTypeDef *h, uint16_t a, uint16_t m, uint16_t ms, uint8_t *p, uint16_t n, uint32_t t);
HAL_StatusTypeDef myI2C_Mem_Read(myI2C_HandleTypeDef *h, uint16_t a, uint16_t m, uint16_t ms, uint8_t *p, uint16_t n, uint32_t t);
HAL_StatusTypeDef myI2C_Mem_Read_IT(myI2C_HandleTypeDef *h, uint16_t a, uint16_t m, uint16_t ms, uint8_t *p, uint16_t n);
HAL_StatusTypeDef myI2C_IsDeviceReady(myI2C_HandleTypeDef *h, uint16_t a, uint32_t trials, uint32_t t);
uint32_t myI2C_GetError(const myI2C_HandleTypeDef *h);
void myI2C_MemRxCpltCallback(myI2C_HandleTypeDef *h);
void myI2C_ErrorCallback(myI2C_HandleTypeDef *h);
#endif
