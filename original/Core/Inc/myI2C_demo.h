#ifndef MYI2C_DEMO_H
#define MYI2C_DEMO_H

/* Code TU VIET cua nhom: bai test Bare-Metal dung thu vien myI2C
 * (thu vien myI2C = HAL I2C cua ST da doi ten, xem DOI_TEN_myI2C.md). */
#include "main.h"
#include "myI2C.h"

/* Dia chi 7-bit cua AT24C02 (A0=A1=A2=GND). Doi lai neu quet bus ra dia chi khac. */
#define DEMO_EEPROM_ADDR   0x50U
/* Thu vien HAL nhan dia chi da dich trai 1 bit (8-bit): 0x50 << 1 = 0xA0 */
#define DEMO_EEPROM_ADDR8  ((uint16_t)(DEMO_EEPROM_ADDR << 1))

extern myI2C_HandleTypeDef hi2c1;   /* dinh nghia trong main.c */

typedef struct {
    uint8_t ack[128];
    uint8_t received[8];
    uint8_t absent_addr;
    uint8_t pass;
    HAL_StatusTypeDef probe_status;
    HAL_StatusTypeDef write_status;
    HAL_StatusTypeDef read_status;
    HAL_StatusTypeDef nack_status;
    uint32_t nack_error_code;          /* hi2c1.ErrorCode sau thu NACK */
    HAL_StatusTypeDef after_error_status;
    HAL_StatusTypeDef invalid_status;
    uint32_t invalid_error_code;       /* hi2c1.ErrorCode sau thu tham so sai */
} MyI2C_DemoReport;

extern volatile MyI2C_DemoReport myI2C_demo;

/* Chay truoc khi bat scheduler. Ghi EEPROM o 0x20..0x27 va 0x28. */
void Demo_ScanBus(void);
HAL_StatusTypeDef Demo_RunBareMetal(void);

/* Doc EEPROM bang ngat (myI2C_Mem_Read_IT) roi CHO den khi xong:
 * - khi FreeRTOS dang chay: task ngu bang Task Notification, callback danh thuc;
 * - truoc khi bat scheduler: cho bang co it_done.
 * Nhieu task goi ham nay phai giu chung 1 Mutex (handle hi2c1 dung chung). */
HAL_StatusTypeDef Demo_MemRead_IT_Wait(uint16_t mem_addr, uint8_t *buf,
                                       uint16_t len, uint32_t timeout_ms);

#endif
