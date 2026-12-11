/* Stub (khong nop): chu ky cac ham cua thu vien myI2C (ST HAL I2C V1.6.3 doi ten)
 * ma code nhom goi. Chu ky giong het ban goc cua ST, chi doi tien to. */
#ifndef MYI2C_H
#define MYI2C_H
#include "stm32g0xx_hal.h"
typedef struct {
  uint32_t Timing, OwnAddress1, AddressingMode, DualAddressMode, OwnAddress2,
           OwnAddress2Masks, GeneralCallMode, NoStretchMode;
} myI2C_InitTypeDef;
typedef struct __myI2C_HandleTypeDef {
  I2C_TypeDef *Instance;
  myI2C_InitTypeDef Init;
  volatile uint32_t ErrorCode;
} myI2C_HandleTypeDef;
#define I2C_ADDRESSINGMODE_7BIT   (0x00000001U)
#define I2C_DUALADDRESS_DISABLE   (0x00000000U)
#define I2C_OA2_NOMASK            ((uint8_t)0x00U)
#define I2C_GENERALCALL_DISABLE   (0x00000000U)
#define I2C_NOSTRETCH_DISABLE     (0x00000000U)
#define I2C_ANALOGFILTER_ENABLE   (0x00000000U)
#define I2C_MEMADD_SIZE_8BIT      (0x00000001U)
#define I2C_FLAG_BERR  I2C_ISR_BERR
#define I2C_FLAG_ARLO  I2C_ISR_ARLO
#define I2C_FLAG_OVR   I2C_ISR_OVR
#define MYI2C_ERROR_NONE          (0x00000000U)
#define MYI2C_ERROR_BERR          (0x00000001U)
#define MYI2C_ERROR_ARLO          (0x00000002U)
#define MYI2C_ERROR_AF            (0x00000004U)
#define MYI2C_ERROR_OVR           (0x00000008U)
#define MYI2C_ERROR_TIMEOUT       (0x00000020U)
#define MYI2C_ERROR_INVALID_PARAM (0x00000200U)
HAL_StatusTypeDef myI2C_Init(myI2C_HandleTypeDef *hi2c);
HAL_StatusTypeDef myI2C_DeInit(myI2C_HandleTypeDef *hi2c);
HAL_StatusTypeDef myI2CEx_ConfigAnalogFilter(myI2C_HandleTypeDef *hi2c, uint32_t AnalogFilter);
HAL_StatusTypeDef myI2CEx_ConfigDigitalFilter(myI2C_HandleTypeDef *hi2c, uint32_t DigitalFilter);
HAL_StatusTypeDef myI2C_Master_Transmit(myI2C_HandleTypeDef *hi2c, uint16_t DevAddress, uint8_t *pData, uint16_t Size, uint32_t Timeout);
HAL_StatusTypeDef myI2C_Mem_Write(myI2C_HandleTypeDef *hi2c, uint16_t DevAddress, uint16_t MemAddress, uint16_t MemAddSize, uint8_t *pData, uint16_t Size, uint32_t Timeout);
HAL_StatusTypeDef myI2C_Mem_Read(myI2C_HandleTypeDef *hi2c, uint16_t DevAddress, uint16_t MemAddress, uint16_t MemAddSize, uint8_t *pData, uint16_t Size, uint32_t Timeout);
HAL_StatusTypeDef myI2C_Mem_Read_IT(myI2C_HandleTypeDef *hi2c, uint16_t DevAddress, uint16_t MemAddress, uint16_t MemAddSize, uint8_t *pData, uint16_t Size);
HAL_StatusTypeDef myI2C_IsDeviceReady(myI2C_HandleTypeDef *hi2c, uint16_t DevAddress, uint32_t Trials, uint32_t Timeout);
uint32_t myI2C_GetError(const myI2C_HandleTypeDef *hi2c);
void myI2C_EV_IRQHandler(myI2C_HandleTypeDef *hi2c);
void myI2C_ER_IRQHandler(myI2C_HandleTypeDef *hi2c);
void myI2C_MemRxCpltCallback(myI2C_HandleTypeDef *hi2c);
void myI2C_ErrorCallback(myI2C_HandleTypeDef *hi2c);
#endif
