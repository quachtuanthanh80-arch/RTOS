#ifndef MYI2C_DEMO_H
#define MYI2C_DEMO_H

/* Code TU VIET cua nhom: bai test Bare-Metal dung thu vien myI2C
 * (thu vien myI2C = HAL I2C cua ST da doi ten, xem DOI_TEN_myI2C.md). */
#include "main.h"
#include "myI2C.h"
#include "FreeRTOS.h"

/* Dia chi 7-bit cua AT24C02 (A0=A1=A2=GND). Thu vien nhan dia chi 8-bit (<< 1). */
#define DEMO_EEPROM_ADDR   0x50U
#define DEMO_EEPROM_ADDR8  ((uint16_t)(DEMO_EEPROM_ADDR << 1))
#define DEMO_EEPROM_SIZE   256U   /* AT24C02: 2 Kbit */
#define DEMO_EEPROM_PAGE   8U     /* page ghi 8 byte */
#define DEMO_EEPROM_TWR_MS 5U     /* thoi gian ghi noi toi da (datasheet) */
/* Ma loi bus that (khong phai NACK): gap la dung hoi lai ngay */
#define DEMO_I2C_BUS_FAULT (MYI2C_ERROR_BERR | MYI2C_ERROR_ARLO | MYI2C_ERROR_OVR)

/* Chan I2C1 tren GPIOB (dung cho Demo_BusRecover): PB8 = SCL, PB9 = SDA. */
#define DEMO_BUS_SCL_PIN   GPIO_PIN_8
#define DEMO_BUS_SDA_PIN   GPIO_PIN_9
/* So vong "toi da 9 xung SCL + STOP" toi da trong Demo_BusRecover. 5 = so vong it nhat
 * du cho moi byte/vi tri bit khi slave-transmitter bi ngat giua byte (P4b: byte 0xAA
 * con 8 bit can 5 vong; 3 vong sai 30/2048 truong hop, 4 vong sai 1). */
#define DEMO_BUS_RECOVER_ROUNDS 5U

/* Toc do bus: 100 = Standard-mode (mac dinh an toan, dung UM10204 va so do bao cao),
 * 400 = Fast-mode (chi bat sau khi do tr+tf tren mach; xem chung minh I3).
 * TIMINGR lay tu bang vi du RM0444 cho I2CCLK = 16 MHz. */
#define DEMO_I2C_TIMING_100 0x30420F13UL /* PRESC=3 SCLDEL=4 SDADEL=2 SCLH=0x0F SCLL=0x13 */
#define DEMO_I2C_TIMING_400 0x10320309UL /* PRESC=1 SCLDEL=3 SDADEL=2 SCLH=0x03 SCLL=0x09 */

#ifndef DEMO_SPEED_400
#define DEMO_I2C_SPEED_KHZ 100U
#else
#define DEMO_I2C_SPEED_KHZ 400U
#endif
#if DEMO_I2C_SPEED_KHZ == 100U
#define DEMO_I2C_TIMING DEMO_I2C_TIMING_100
#elif DEMO_I2C_SPEED_KHZ == 400U
#define DEMO_I2C_TIMING DEMO_I2C_TIMING_400
#else
#error "DEMO_I2C_SPEED_KHZ must be 100 or 400."
#endif

extern myI2C_HandleTypeDef hi2c1;   /* dinh nghia trong main.c */
extern const uint8_t demo_eeprom_pattern[9]; /* 0x20..0x28 dung chung Bare-Metal & RTOS */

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

/* Chay truoc khi bat scheduler. Ghi EEPROM o 0x20..0x28. */
void Demo_ScanBus(void);
HAL_StatusTypeDef Demo_RunBareMetal(void);

/* Ghi len byte tu word_addr, tu chia theo page 8 byte (ghi vuot ranh gioi page
 * thi AT24C02 quay vong ve dau page va ghi de), cho ghi noi xong sau moi page.
 * HAL_ERROR neu data NULL, len 0 hoac vuot qua 256 byte. */
HAL_StatusTypeDef Demo_EepromWrite(uint8_t word_addr, const uint8_t *data, uint16_t len);

/* Doc EEPROM bang ngat (myI2C_Mem_Read_IT) roi CHO den khi xong.
 * HAL_ERROR neu buf NULL, len 0, timeout 0 hoac vung doc vuot 256 byte
 * (khong phat xung I2C trong cac truong hop nay).
 * - FreeRTOS dang chay: task ngu bang Task Notification, callback danh thuc
 *   (task goi KHONG duoc dung Task Notification cho viec khac trong luc doc:
 *   ham tieu thu moi notification den trong khi cho);
 * - truoc khi bat scheduler: cho bang co it_done.
 * Nhieu task goi ham nay phai giu chung 1 Mutex (handle hi2c1 dung chung). */
HAL_StatusTypeDef Demo_MemRead_IT_Wait(uint16_t mem_addr, uint8_t *buf,
                                       uint16_t len, uint32_t timeout_ms);

/* Giai phong bus khi slave bi reset giua byte va giu SDA = 0: cau hinh PB8/PB9
 * open-drain (khong bao gio push-pull, 1 lan HAL_GPIO_Init voi ODR = 1 truoc),
 * roi lap toi da DEMO_BUS_RECOVER_ROUNDS vong: phat toi da 9 xung SCL (dung som
 * khi SDA = 1) + STOP. Slave dang GUI byte chuyen bit o canh xuong SCL cua STOP
 * nen STOP co the hong -> vong ke tiep. CHI goi khi I2C1 KHONG giu chan (sau
 * myI2C_DeInit hoac truoc myI2C_Init); de lai 2 chan o OD output, da nha (muc 1) -
 * myI2C_Init -> MspInit se cau hinh lai AF.
 * HAL_OK ngay khi sau 1 STOP doc SCL = SDA = 1; HAL_ERROR ngay neu SCL bi giu thap,
 * hoac sau DEMO_BUS_RECOVER_ROUNDS vong ma SDA van 0. Moi vong lap deu co gioi han. */
HAL_StatusTypeDef Demo_BusRecover(void);

/* ---- Ham thuan (khong dung phan cung), duoc test tren PC: tests/ ---------- */

/* So byte ghi duoc trong page chua word_addr, khong vuot len. */
static inline uint16_t Demo_EepromChunk(uint8_t word_addr, uint16_t len)
{
    uint16_t room = (uint16_t)(DEMO_EEPROM_PAGE - (word_addr % DEMO_EEPROM_PAGE));
    return (len < room) ? len : room;
}

/* ms -> tick, lam tron len (khong bao gio thuc som), khong tran so, bao hoa
 * duoi portMAX_DELAY (portMAX_DELAY = cho vo han). O 1000 Hz tranh chia 64-bit
 * (Cortex-M0+ khong co bo chia phan cung -> khong keo __aeabi_uldivmod). */
static inline TickType_t Demo_MsToTicks(uint32_t ms)
{
#if configTICK_RATE_HZ == 1000U
    return (ms >= (uint32_t)portMAX_DELAY) ? (TickType_t)(portMAX_DELAY - 1U) : (TickType_t)ms;
#else
    uint64_t t = ((uint64_t)ms * configTICK_RATE_HZ + 999U) / 1000U;
    return (t >= (uint64_t)portMAX_DELAY) ? (TickType_t)(portMAX_DELAY - 1U) : (TickType_t)t;
#endif
}

#endif
