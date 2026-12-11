/* Code TU VIET cua nhom: bai test Bare-Metal + ham doc kieu ngat co cho.
 * Chi GOI thu vien myI2C (HAL I2C cua ST da doi ten), khong truy cap thanh ghi I2C. */
#include "myI2C_demo.h"
#include "FreeRTOS.h"
#include "task.h"
#include <stddef.h>
#include <string.h>

volatile MyI2C_DemoReport myI2C_demo;

/* ---------------------------------------------------------------------------
 * Doc bang ngat: thu vien goi callback khi xong -> danh thuc task dang cho
 * ------------------------------------------------------------------------- */
static volatile TaskHandle_t it_waiter;
static volatile uint8_t it_done;
static volatile HAL_StatusTypeDef it_result;

static void it_finish(myI2C_HandleTypeDef *hi2c, HAL_StatusTypeDef result)
{
    if (hi2c->Instance != I2C1) {
        return;
    }
    it_result = result;
    it_done = 1U;
    if (it_waiter != NULL) {
        BaseType_t woken = pdFALSE;
        vTaskNotifyGiveFromISR(it_waiter, &woken);
        portYIELD_FROM_ISR(woken);
    }
}

/* Ghi de 2 ham __weak cua thu vien (doi ten tu HAL_I2C_MemRxCpltCallback /
 * HAL_I2C_ErrorCallback). Chay trong ngu canh ngat I2C1_IRQHandler. */
void myI2C_MemRxCpltCallback(myI2C_HandleTypeDef *hi2c)
{
    it_finish(hi2c, HAL_OK);
}

void myI2C_ErrorCallback(myI2C_HandleTypeDef *hi2c)
{
    it_finish(hi2c, HAL_ERROR);
}

HAL_StatusTypeDef Demo_MemRead_IT_Wait(uint16_t mem_addr, uint8_t *buf,
                                       uint16_t len, uint32_t timeout_ms)
{
    uint8_t use_rtos = (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING) ? 1U : 0U;

    it_done = 0U;
    it_result = HAL_ERROR;
    if (use_rtos != 0U) {
        it_waiter = xTaskGetCurrentTaskHandle();
        (void)ulTaskNotifyTake(pdTRUE, 0U);          /* xoa notification cu */
    } else {
        it_waiter = NULL;
    }

    HAL_StatusTypeDef st = myI2C_Mem_Read_IT(&hi2c1, DEMO_EEPROM_ADDR8, mem_addr,
                                             I2C_MEMADD_SIZE_8BIT, buf, len);
    if (st != HAL_OK) {
        it_waiter = NULL;
        return st;
    }

    uint32_t start = HAL_GetTick();
    while (it_done == 0U) {
        uint32_t elapsed = HAL_GetTick() - start;
        if (elapsed >= timeout_ms) {
            break;
        }
        if (use_rtos != 0U) {
            /* Task ngu, CPU chay task khac trong luc phan cung truyen bit */
            (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(timeout_ms - elapsed));
        }
    }
    it_waiter = NULL;

    if (it_done == 0U) {
        /* Het thoi gian: khoi tao lai ngoai vi de giao dich sau chay duoc */
        (void)myI2C_DeInit(&hi2c1);
        (void)myI2C_Init(&hi2c1);
        return HAL_TIMEOUT;
    }
    return it_result;
}

/* ---------------------------------------------------------------------------
 * Bai test Bare-Metal (chay truoc scheduler)
 * ------------------------------------------------------------------------- */
void Demo_ScanBus(void)
{
    for (uint8_t addr = 0x08U; addr <= 0x77U; ++addr) {
        myI2C_demo.ack[addr] =
            (myI2C_IsDeviceReady(&hi2c1, (uint16_t)(addr << 1), 1U, 10U) == HAL_OK);
    }
}

static HAL_StatusTypeDef write_byte(uint8_t word_addr, uint8_t value)
{
    HAL_StatusTypeDef result = myI2C_Mem_Write(&hi2c1, DEMO_EEPROM_ADDR8, word_addr,
                                               I2C_MEMADD_SIZE_8BIT, &value, 1U, 20U);
    if (result != HAL_OK) {
        return result;
    }

    /* ACK polling: AT24C02 dang ghi noi bo (tWR <= 5 ms) thi tra NACK.
     * Hoi lai moi 1 ms, toi da ~10 ms. */
    uint32_t started = HAL_GetTick();
    while ((uint32_t)(HAL_GetTick() - started) < 10U) {
        HAL_Delay(1U);
        if (myI2C_IsDeviceReady(&hi2c1, DEMO_EEPROM_ADDR8, 1U, 2U) == HAL_OK) {
            return HAL_OK;
        }
    }
    return HAL_TIMEOUT;
}

HAL_StatusTypeDef Demo_RunBareMetal(void)
{
    const uint8_t expected[8] = {0x5AU, 0x12U, 0x34U, 0x56U,
                                 0x78U, 0x9AU, 0xBCU, 0xDEU};
    uint8_t received[8] = {0};
    HAL_StatusTypeDef result;

    memset((void *)&myI2C_demo, 0, sizeof(myI2C_demo));

    /* TC-01: quet bus */
    Demo_ScanBus();

    /* TC-02: thiet bi san sang */
    result = myI2C_IsDeviceReady(&hi2c1, DEMO_EEPROM_ADDR8, 3U, 20U);
    myI2C_demo.probe_status = result;
    if (result != HAL_OK) {
        return result;
    }

    /* TC-03: ghi tung byte + ACK polling (khong phu thuoc page 8 byte) */
    for (uint8_t i = 0U; i < sizeof(expected); ++i) {
        result = write_byte((uint8_t)(0x20U + i), expected[i]);
        myI2C_demo.write_status = result;
        if (result != HAL_OK) {
            return result;
        }
    }
    result = write_byte(0x28U, 0xA5U);
    myI2C_demo.write_status = result;
    if (result != HAL_OK) {
        return result;
    }

    /* TC-04: doc 8 byte lien tiep (ghi word address -> Repeated START -> doc) */
    result = myI2C_Mem_Read(&hi2c1, DEMO_EEPROM_ADDR8, 0x20U, I2C_MEMADD_SIZE_8BIT,
                            received, sizeof(received), 20U);
    myI2C_demo.read_status = result;
    for (uint8_t i = 0U; i < sizeof(received); ++i) {
        myI2C_demo.received[i] = received[i];
    }
    if (result != HAL_OK) {
        return result;
    }

    /* TC-05: NACK o dia chi trong (lay tu ket qua quet bus) */
    for (uint8_t addr = 0x50U; addr <= 0x77U; ++addr) {
        if (myI2C_demo.ack[addr] == 0U) {
            myI2C_demo.absent_addr = addr;
            break;
        }
    }
    if (myI2C_demo.absent_addr == 0U) {
        return HAL_ERROR;
    }
    uint8_t dummy = 0U;
    myI2C_demo.nack_status = myI2C_Master_Transmit(&hi2c1,
                                (uint16_t)(myI2C_demo.absent_addr << 1), &dummy, 1U, 20U);
    myI2C_demo.nack_error_code = myI2C_GetError(&hi2c1);

    /* TC-06: bus tu phuc hoi + che do ngat _IT */
    uint8_t first = 0U;
    myI2C_demo.after_error_status = Demo_MemRead_IT_Wait(0x20U, &first, 1U, 20U);

    /* TC-07: tham so sai (con tro NULL) -> thu vien tu choi, khong phat xung */
    myI2C_demo.invalid_status = myI2C_Mem_Read_IT(&hi2c1, DEMO_EEPROM_ADDR8, 0x20U,
                                                  I2C_MEMADD_SIZE_8BIT, NULL, 1U);
    myI2C_demo.invalid_error_code = myI2C_GetError(&hi2c1);

    myI2C_demo.pass = (memcmp(expected, received, sizeof(expected)) == 0 &&
                       myI2C_demo.nack_status == HAL_ERROR &&
                       (myI2C_demo.nack_error_code & MYI2C_ERROR_AF) != 0U &&
                       myI2C_demo.after_error_status == HAL_OK &&
                       first == expected[0] &&
                       myI2C_demo.invalid_status == HAL_ERROR &&
                       (myI2C_demo.invalid_error_code & MYI2C_ERROR_INVALID_PARAM) != 0U);
    return myI2C_demo.after_error_status;
}
