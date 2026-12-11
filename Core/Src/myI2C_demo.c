/* Code TU VIET cua nhom: bai test Bare-Metal + ham doc kieu ngat co cho.
 * Chi GOI thu vien myI2C (HAL I2C cua ST da doi ten), khong truy cap thanh ghi I2C. */
#include "myI2C_demo.h"
#include "task.h"
#include <string.h>

volatile MyI2C_DemoReport myI2C_demo;
/* 0x20..0x27 cho I2C_A/I2C_B/Task_High, 0x28 = 0xA5 cho I2C_B/Task_Low. */
const uint8_t demo_eeprom_pattern[9] = {0x5AU, 0x12U, 0x34U, 0x56U, 0x78U,
                                        0x9AU, 0xBCU, 0xDEU, 0xA5U};

/* ---------------------------------------------------------------------------
 * Doc bang ngat: thu vien goi callback khi xong -> danh thuc task dang cho
 * ------------------------------------------------------------------------- */
static volatile TaskHandle_t it_waiter;
static volatile uint8_t it_done;
static volatile HAL_StatusTypeDef it_result;

/* Chay trong ngat I2C1. Chi ghi nhan ket qua DAU TIEN cua moi lan doc. */
static void it_finish(myI2C_HandleTypeDef *hi2c, HAL_StatusTypeDef result)
{
    if (hi2c->Instance != I2C1 || it_done != 0U) {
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
 * HAL_I2C_ErrorCallback). */
void myI2C_MemRxCpltCallback(myI2C_HandleTypeDef *hi2c) { it_finish(hi2c, HAL_OK); }
void myI2C_ErrorCallback(myI2C_HandleTypeDef *hi2c)     { it_finish(hi2c, HAL_ERROR); }

HAL_StatusTypeDef Demo_MemRead_IT_Wait(uint16_t mem_addr, uint8_t *buf,
                                       uint16_t len, uint32_t timeout_ms)
{
    if (buf == NULL || len == 0U || timeout_ms == 0U ||
        (uint32_t)mem_addr + len > DEMO_EEPROM_SIZE) {
        return HAL_ERROR;
    }

    const uint8_t use_rtos = (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING) ? 1U : 0U;

    it_result = HAL_ERROR;
    it_done = 0U;
    if (use_rtos != 0U) {
        /* Xoa notification cu de tranh thuc som / timeout gia khi timeout_ms nho. */
        (void)ulTaskNotifyTake(pdTRUE, 0U);
        it_waiter = xTaskGetCurrentTaskHandle();
    } else {
        it_waiter = NULL;
    }

    HAL_StatusTypeDef st = myI2C_Mem_Read_IT(&hi2c1, DEMO_EEPROM_ADDR8, mem_addr,
                                             I2C_MEMADD_SIZE_8BIT, buf, len);
    if (st != HAL_OK) {
        it_waiter = NULL;
        return st;
    }

    /* Dung chung mien dong ho: SysTick (xTaskGetTickCount) khi co FreeRTOS, HAL_GetTick khi Bare-Metal. */
    const uint32_t start = (use_rtos != 0U) ? (uint32_t)xTaskGetTickCount() : HAL_GetTick();
    const uint32_t limit = (use_rtos != 0U) ? (uint32_t)Demo_MsToTicks(timeout_ms) : timeout_ms;
    for (uint32_t elapsed = 0U; it_done == 0U && elapsed < limit;
         elapsed = ((use_rtos != 0U) ? (uint32_t)xTaskGetTickCount() : HAL_GetTick()) - start) {
        if (use_rtos != 0U) {
            /* Task ngu, CPU chay task khac trong luc phan cung truyen bit */
            (void)ulTaskNotifyTake(pdTRUE, (TickType_t)(limit - elapsed));
        }
    }
    it_waiter = NULL;

    if (it_done == 0U) {
        /* Tat ngat I2C1 truoc khi DeInit/Init de tranh dua tranh voi ISR;
         * sau DeInit (I2C1 da nha PB8/PB9) giai phong bus neu slave giu SDA = 0
         * (toi da 9 xung SCL + STOP), roi Init va khoi phuc analog/digital filter. */
        HAL_NVIC_DisableIRQ(I2C1_IRQn);
        (void)myI2C_DeInit(&hi2c1);
        (void)Demo_BusRecover();
        if (myI2C_Init(&hi2c1) == HAL_OK) {
            (void)myI2CEx_ConfigAnalogFilter(&hi2c1, I2C_ANALOGFILTER_ENABLE);
            (void)myI2CEx_ConfigDigitalFilter(&hi2c1, 0U);
        }
        HAL_NVIC_EnableIRQ(I2C1_IRQn);
        if (use_rtos != 0U) {
            (void)ulTaskNotifyTake(pdTRUE, 0U); /* don notification neu ISR kip no truoc khi tat ngat */
        }
        return HAL_TIMEOUT;
    }
    if (use_rtos != 0U) {
        /* Don notification du neu ISR hoan tat truoc khi vao ulTaskNotifyTake. */
        (void)ulTaskNotifyTake(pdTRUE, 0U);
    }
#ifdef __DMB
    __DMB();
#endif
    return it_result;
}

/* ---------------------------------------------------------------------------
 * Giai phong bus: slave bi reset giua byte giu SDA = 0 -> phat xung SCL + STOP
 * ------------------------------------------------------------------------- */
#define DEMO_BUS_DELAY_LOOPS 100U   /* >= 5 us o 64 MHz, cham hon van an toan */
#define DEMO_BUS_MAX_PULSES  9U     /* 8 bit du lieu + 1 bit ACK */

static void bus_half_period(void)
{
    for (volatile uint32_t i = 0U; i < DEMO_BUS_DELAY_LOOPS; ++i) {
    }
}

static GPIO_PinState bus_read(uint16_t pin) { return HAL_GPIO_ReadPin(GPIOB, pin); }
static void bus_write(uint16_t pin, GPIO_PinState st) { HAL_GPIO_WritePin(GPIOB, pin, st); }

HAL_StatusTypeDef Demo_BusRecover(void)
{
    GPIO_InitTypeDef gpio = {0};

    __HAL_RCC_GPIOB_CLK_ENABLE();
    /* Dat ODR = 1 TRUOC khi chuyen sang output de chan khong bi keo xuong luc doi che do. */
    bus_write(DEMO_BUS_SCL_PIN | DEMO_BUS_SDA_PIN, GPIO_PIN_SET);
    gpio.Pin = DEMO_BUS_SCL_PIN | DEMO_BUS_SDA_PIN;
    gpio.Mode = GPIO_MODE_OUTPUT_OD;   /* CHI open-drain: khong bao gio day 1 len bus */
    gpio.Pull = GPIO_NOPULL;           /* dien tro keo len co san tren mach */
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOB, &gpio);
    bus_write(DEMO_BUS_SCL_PIN | DEMO_BUS_SDA_PIN, GPIO_PIN_SET);
    bus_half_period();

    /* Moi vong: toi da 9 xung SCL (dung som khi SDA = 1) roi STOP. Slave-transmitter
     * bi ngat giua byte chuyen bit o canh xuong SCL dau tien cua STOP; neu bit moi = 0
     * thi STOP hong (SDA van 0) -> lap lai vong, toi da DEMO_BUS_RECOVER_ROUNDS vong. */
    for (uint32_t round = 0U; round < DEMO_BUS_RECOVER_ROUNDS; ++round) {
        for (uint32_t i = 0U; i < DEMO_BUS_MAX_PULSES && bus_read(DEMO_BUS_SDA_PIN) == GPIO_PIN_RESET; ++i) {
            bus_write(DEMO_BUS_SCL_PIN, GPIO_PIN_RESET);
            bus_half_period();
            bus_write(DEMO_BUS_SCL_PIN, GPIO_PIN_SET);
            bus_half_period();
            if (bus_read(DEMO_BUS_SCL_PIN) == GPIO_PIN_RESET) {
                return HAL_ERROR;      /* SCL bi giu thap (clock stretching vo han / chap) */
            }
        }

        /* STOP: SDA 0 -> 1 trong luc SCL = 1. */
        bus_write(DEMO_BUS_SCL_PIN, GPIO_PIN_RESET);
        bus_half_period();
        bus_write(DEMO_BUS_SDA_PIN, GPIO_PIN_RESET);
        bus_half_period();
        bus_write(DEMO_BUS_SCL_PIN, GPIO_PIN_SET);
        bus_half_period();
        bus_write(DEMO_BUS_SDA_PIN, GPIO_PIN_SET);
        bus_half_period();

        if (bus_read(DEMO_BUS_SCL_PIN) == GPIO_PIN_RESET) {
            return HAL_ERROR;          /* SCL bi giu thap */
        }
        if (bus_read(DEMO_BUS_SDA_PIN) == GPIO_PIN_SET) {
            return HAL_OK;             /* SCL = SDA = 1 sau STOP: bus da roi */
        }
    }
    return HAL_ERROR;                  /* het so vong ma SDA van 0 (chap / ngan mach) */
}

/* ---------------------------------------------------------------------------
 * Ghi EEPROM theo page + ACK polling
 * ------------------------------------------------------------------------- */

/* AT24C02 tra NACK trong luc ghi noi (tWR <= 5 ms). Thu vien co the bao NACK bang
 * AF hoac TIMEOUT tuy phien ban, nen KHONG dua vao ma NACK: hoi lai voi moi
 * HAL_ERROR tru khi gap loi bus that (BERR/ARLO/OVR); HAL_BUSY va loi bus thi
 * dung ngay de bao ve bus. Het 2*tWR ma van NACK thi tra HAL_TIMEOUT. */
static HAL_StatusTypeDef wait_write_done(void)
{
    const uint8_t use_rtos = (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING) ? 1U : 0U;
    const uint32_t start = HAL_GetTick();
    do {
        HAL_StatusTypeDef st = myI2C_IsDeviceReady(&hi2c1, DEMO_EEPROM_ADDR8, 1U, 2U);
        if (st == HAL_OK) {
            return HAL_OK;
        }
        if (st != HAL_ERROR || (myI2C_GetError(&hi2c1) & DEMO_I2C_BUS_FAULT) != 0U) {
            return st;
        }
        if (use_rtos != 0U) {
            taskYIELD();
        }
    } while ((uint32_t)(HAL_GetTick() - start) <= 2U * DEMO_EEPROM_TWR_MS);
    return HAL_TIMEOUT;
}

HAL_StatusTypeDef Demo_EepromWrite(uint8_t word_addr, const uint8_t *data, uint16_t len)
{
    if (data == NULL || len == 0U || (uint32_t)word_addr + len > DEMO_EEPROM_SIZE) {
        return HAL_ERROR;
    }
    while (len > 0U) {
        const uint16_t n = Demo_EepromChunk(word_addr, len);
        HAL_StatusTypeDef st = myI2C_Mem_Write(&hi2c1, DEMO_EEPROM_ADDR8, word_addr,
                                               I2C_MEMADD_SIZE_8BIT, (uint8_t *)(uintptr_t)data,
                                               n, 20U);
        if (st == HAL_OK) {
            st = wait_write_done();
        }
        if (st != HAL_OK) {
            return st;
        }
        word_addr = (uint8_t)(word_addr + n);   /* chi tran ve 0 o lan cuoi (da kiem tra) */
        data += n;
        len = (uint16_t)(len - n);
    }
    return HAL_OK;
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

HAL_StatusTypeDef Demo_RunBareMetal(void)
{
    uint8_t received[9] = {0};
    uint8_t first = 0U;
    uint8_t dummy = 0U;

    memset((void *)&myI2C_demo, 0, sizeof(myI2C_demo));

    Demo_ScanBus();                                                     /* TC-01 */
    if ((myI2C_demo.probe_status =                                      /* TC-02 */
             myI2C_IsDeviceReady(&hi2c1, DEMO_EEPROM_ADDR8, 3U, 20U)) != HAL_OK) {
        return myI2C_demo.probe_status;
    }
    /* TC-03: 9 byte = 2 lan ghi page (0x20..0x27 trung 1 page, 0x28 page sau). */
    if ((myI2C_demo.write_status = Demo_EepromWrite(0x20U, demo_eeprom_pattern,
                                                    sizeof(demo_eeprom_pattern))) != HAL_OK) {
        return myI2C_demo.write_status;
    }
    /* TC-04: ghi word address -> Repeated START -> doc du 9 byte (kiem ca page 2: 0x28) */
    myI2C_demo.read_status = myI2C_Mem_Read(&hi2c1, DEMO_EEPROM_ADDR8, 0x20U,
                                            I2C_MEMADD_SIZE_8BIT, received,
                                            sizeof(received), 20U);
    memcpy((void *)myI2C_demo.received, received, sizeof(myI2C_demo.received));
    if (myI2C_demo.read_status != HAL_OK) {
        return myI2C_demo.read_status;
    }

    /* TC-05: NACK o dia chi trong dau tien >= 0x50 (lay tu ket qua quet bus) */
    for (uint8_t addr = 0x50U; addr <= 0x77U && myI2C_demo.absent_addr == 0U; ++addr) {
        if (myI2C_demo.ack[addr] == 0U) {
            myI2C_demo.absent_addr = addr;
        }
    }
    if (myI2C_demo.absent_addr == 0U) {
        return HAL_ERROR;
    }
    myI2C_demo.nack_status = myI2C_Master_Transmit(
        &hi2c1, (uint16_t)(myI2C_demo.absent_addr << 1), &dummy, 1U, 20U);
    myI2C_demo.nack_error_code = myI2C_GetError(&hi2c1);

    /* TC-06: bus tu phuc hoi + che do ngat _IT */
    myI2C_demo.after_error_status = Demo_MemRead_IT_Wait(0x20U, &first, 1U, 20U);

    /* TC-07: con tro NULL -> thu vien tu choi, khong phat xung */
    myI2C_demo.invalid_status = myI2C_Mem_Read_IT(&hi2c1, DEMO_EEPROM_ADDR8, 0x20U,
                                                  I2C_MEMADD_SIZE_8BIT, NULL, 1U);
    myI2C_demo.invalid_error_code = myI2C_GetError(&hi2c1);

    myI2C_demo.pass = (memcmp(demo_eeprom_pattern, received, sizeof(received)) == 0 &&
                       myI2C_demo.nack_status == HAL_ERROR &&
                       (myI2C_demo.nack_error_code & MYI2C_ERROR_AF) != 0U &&
                       myI2C_demo.after_error_status == HAL_OK &&
                       first == demo_eeprom_pattern[0] &&
                       myI2C_demo.invalid_status == HAL_ERROR &&
                       (myI2C_demo.invalid_error_code & MYI2C_ERROR_INVALID_PARAM) != 0U);
    return (myI2C_demo.pass != 0U) ? HAL_OK : HAL_ERROR;
}
