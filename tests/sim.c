/* Mo phong tren PC: thu vien myI2C + EEPROM AT24C02 + FreeRTOS (thoi gian ao, don vi us).
 * Mo hinh AT24C02: page 8 byte (ghi vuot page -> quay ve dau page), trong luc ghi noi
 * (tWR) moi giao dich deu NACK, doc tuan tu quay vong 256 byte. */
#include "sim.h"
#include <string.h>

I2C_TypeDef mock_i2c1;
GPIO_TypeDef mock_gpiob;
myI2C_HandleTypeDef hi2c1 = {&mock_i2c1, 0U};
Sim sim;

#define DEV8 0xA0U

void sim_reset(uint32_t byte_us, uint32_t twr_us)
{
    memset(&sim, 0, sizeof(sim));
    sim.byte_us = byte_us;
    sim.twr_us = twr_us;
    sim.it_delay_us = (uint64_t)byte_us * 4U; /* 1-byte Mem_Read = 4 bus bytes */
    sim.it_kind = HAL_OK;
    sim.ready_err = MYI2C_ERROR_TIMEOUT;
    sim.bus_fault = 0;
    sim.ready_calls = 0U;
    sim.fault_after_writes = 0U;
    sim.stuck_pulses = 0U;
    sim.scl_stuck = 0;
    sim.slave_tx_byte = 0U;
    sim.slave_tx_bits_left = 0U;
    sim.scl_out = 1U;   /* chan nha */
    sim.sda_out = 1U;
    sim.scl_pulses = 0U;
    sim.stop_seen = 0U;
    sim.pp_violation = 0U;
    sim.od_inits = 0U;
    hi2c1.ErrorCode = 0U;
}

static void fire_isr(void)
{
    sim.it_pending = 0;
    if (sim.it_kind == HAL_OK) {
        for (uint16_t i = 0; i < sim.it_len; ++i) {
            sim.it_dst[i] = sim.mem[(uint8_t)(sim.it_addr + i)];
        }
        myI2C_MemRxCpltCallback(&hi2c1);
        if (sim.it_double) myI2C_ErrorCallback(&hi2c1);
    } else {
        hi2c1.ErrorCode = MYI2C_ERROR_AF;
        myI2C_ErrorCallback(&hi2c1);
        if (sim.it_double) myI2C_MemRxCpltCallback(&hi2c1);
    }
}

void sim_advance(uint64_t us)
{
    uint64_t target = sim.now_us + us;
    if (sim.it_pending && !sim.it_never && sim.it_due_us <= target) {
        sim.now_us = sim.it_due_us;
        fire_isr();
    }
    sim.now_us = target;
}

static void bus(uint32_t bytes) { sim_advance((uint64_t)bytes * sim.byte_us); }
static int busy(void) { return sim.now_us < sim.busy_until_us; }
static HAL_StatusTypeDef nack(myI2C_HandleTypeDef *h) { h->ErrorCode = MYI2C_ERROR_AF; return HAL_ERROR; }

/* ---------------------------------------------------------------- HAL / RTOS */
uint32_t HAL_GetTick(void) { sim_advance(1U); return (uint32_t)(sim.now_us / 1000U); }
void HAL_Delay(uint32_t ms) { sim_advance((uint64_t)(ms + 1U) * 1000U); }   /* HAL cong them 1 */
void HAL_NVIC_DisableIRQ(IRQn_Type IRQn) { (void)IRQn; }
void HAL_NVIC_EnableIRQ(IRQn_Type IRQn) { (void)IRQn; }
void Error_Handler(void) { sim.error_handler++; }

/* GPIO PB8 (SCL) / PB9 (SDA), open-drain: doc = master nha AND khong bi keo xuong.
 * Slave (AT24C02 bi reset giua byte) giu SDA = 0 cho den khi nhan du stuck_pulses
 * xung SCL (canh len khi master nha SDA; canh len cua STOP khong tinh), 0xFF = chap vinh vien.
 * Mo hinh slave-transmitter (slave_tx_*): keo SDA = 0 khi bit dang xuat = 0, chuyen
 * bit o moi canh xuong SCL (ke ca canh xuong cua chuoi STOP), het bit thi nha SDA.
 * STOP = SDA doc 0->1 trong luc SCL doc 1 truoc va sau (slave nha SDA o canh len SCL
 * khong tinh la STOP). */
static uint8_t scl_read(void) { return (uint8_t)(sim.scl_out && !sim.scl_stuck); }
static uint8_t slave_tx_low(void)
{
    return (uint8_t)(sim.slave_tx_bits_left != 0U &&
                     ((sim.slave_tx_byte >> (sim.slave_tx_bits_left - 1U)) & 1U) == 0U);
}
static uint8_t sda_read(void) { return (uint8_t)(sim.sda_out && sim.stuck_pulses == 0U && !slave_tx_low()); }

void HAL_GPIO_Init(GPIO_TypeDef *GPIOx, GPIO_InitTypeDef *init)
{
    if (GPIOx != GPIOB || (init->Pin & (GPIO_PIN_8 | GPIO_PIN_9)) == 0U) return;
    if (init->Mode == GPIO_MODE_OUTPUT_PP) sim.pp_violation++;
    if (init->Mode == GPIO_MODE_OUTPUT_OD) sim.od_inits++;
}

void HAL_GPIO_WritePin(GPIO_TypeDef *GPIOx, uint16_t pin, GPIO_PinState st)
{
    if (GPIOx != GPIOB) return;
    const uint8_t scl0 = scl_read(), sda0 = sda_read();
    if (pin & GPIO_PIN_8) sim.scl_out = (uint8_t)(st == GPIO_PIN_SET);
    if (pin & GPIO_PIN_9) sim.sda_out = (uint8_t)(st == GPIO_PIN_SET);
    if (scl0 != 0U && scl_read() == 0U && sim.slave_tx_bits_left != 0U) {
        sim.slave_tx_bits_left--;   /* slave-transmitter chuyen sang bit ke o canh xuong SCL */
    }
    if (scl0 == 0U && scl_read() != 0U && sim.sda_out != 0U) {
        sim.scl_pulses++;
        if (sim.stuck_pulses != 0U && sim.stuck_pulses != 0xFFU) sim.stuck_pulses--;
    }
    if (scl0 != 0U && scl_read() != 0U && sda0 == 0U && sda_read() != 0U) sim.stop_seen++;
}

GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *GPIOx, uint16_t pin)
{
    if (GPIOx != GPIOB) return GPIO_PIN_SET;
    uint8_t v = 1U;
    if (pin & GPIO_PIN_8) v = (uint8_t)(v & scl_read());
    if (pin & GPIO_PIN_9) v = (uint8_t)(v & sda_read());
    return v ? GPIO_PIN_SET : GPIO_PIN_RESET;
}

BaseType_t xTaskGetSchedulerState(void) { return sim.rtos ? taskSCHEDULER_RUNNING : taskSCHEDULER_NOT_STARTED; }
TaskHandle_t xTaskGetCurrentTaskHandle(void) { return (TaskHandle_t)&sim; }
TickType_t xTaskGetTickCount(void) { return (TickType_t)HAL_GetTick(); }
void taskYIELD(void) { sim_advance(1U); }

void vTaskNotifyGiveFromISR(TaskHandle_t t, BaseType_t *woken)
{
    if (t == NULL) { sim.null_notify++; return; }
    sim.notify++;
    sim.notify_gives++;
    *woken = pdTRUE;
}

uint32_t ulTaskNotifyTake(BaseType_t clear, TickType_t ticks)
{
    if (sim.it_pending) {
        if (ticks == 0U) {
            sim.zero_tick_waits++;          /* task khong ngu -> quay vong ton CPU */
        }
        uint64_t remain = sim.deadline_us > sim.now_us ? sim.deadline_us - sim.now_us : 0U;
        if ((uint64_t)ticks * 1000U + 1000U < remain) {
            sim.premature_waits++;          /* xin ngu ngan hon thoi gian con lai */
        }
    }
    if (sim.notify == 0U) {
        sim.waits++;
        if (ticks == 0U) {
            sim_advance(1U);
        } else if (ticks == portMAX_DELAY) {
            if (sim.it_pending && !sim.it_never) sim_advance(sim.it_due_us - sim.now_us);
        } else {
            uint64_t wake = sim.now_us + (uint64_t)ticks * 1000U;
            if (sim.it_pending && !sim.it_never && sim.it_due_us <= wake) {
                sim_advance(sim.it_due_us - sim.now_us);
            } else {
                sim_advance(wake - sim.now_us);
            }
        }
    }
    uint32_t v = sim.notify;
    sim.notify = clear ? 0U : (v ? v - 1U : 0U);
    return v;
}

/* ------------------------------------------------------------- myI2C mock */
/* Bus ket (SCL hoac SDA doc 0 do mo hinh stuck_pulses / slave_tx / scl_stuck): ngoai vi
 * I2C thay co BUSY -> giao dich tra HAL_BUSY, khong phat gi len bus. */
static int bus_low(void) { return !scl_read() || !sda_read(); }

HAL_StatusTypeDef myI2C_Init(myI2C_HandleTypeDef *h) { h->ErrorCode = 0U; return HAL_OK; }
HAL_StatusTypeDef myI2CEx_ConfigAnalogFilter(myI2C_HandleTypeDef *h, uint32_t f) { (void)h; (void)f; return HAL_OK; }
HAL_StatusTypeDef myI2CEx_ConfigDigitalFilter(myI2C_HandleTypeDef *h, uint32_t f) { (void)h; (void)f; return HAL_OK; }
HAL_StatusTypeDef myI2C_DeInit(myI2C_HandleTypeDef *h)
{
    (void)h;
    sim.reinit++;
    sim.it_pending = 0;   /* tat ngoai vi -> giao dich dang do bi huy */
    return HAL_OK;
}
uint32_t myI2C_GetError(const myI2C_HandleTypeDef *h) { return h->ErrorCode; }

HAL_StatusTypeDef myI2C_IsDeviceReady(myI2C_HandleTypeDef *h, uint16_t a, uint32_t trials, uint32_t t)
{
    (void)t;
    sim.ready_calls++;
    if (bus_low()) return HAL_BUSY;
    if (sim.bus_fault) { bus(1); h->ErrorCode = MYI2C_ERROR_BERR; return HAL_ERROR; }
    for (uint32_t i = 0; i < trials; ++i) {
        bus(1);
        if (a == DEV8 && !busy()) { h->ErrorCode = 0U; return HAL_OK; }
    }
    h->ErrorCode = sim.ready_err;
    return HAL_ERROR;
}

HAL_StatusTypeDef myI2C_Master_Transmit(myI2C_HandleTypeDef *h, uint16_t a, uint8_t *p, uint16_t n, uint32_t t)
{
    (void)p; (void)t;
    if (bus_low()) return HAL_BUSY;
    bus(1);
    if (a != DEV8 || busy()) return nack(h);
    bus(n);
    return HAL_OK;
}

HAL_StatusTypeDef myI2C_Mem_Write(myI2C_HandleTypeDef *h, uint16_t a, uint16_t m, uint16_t ms,
                                  uint8_t *p, uint16_t n, uint32_t t)
{
    (void)ms; (void)t;
    if (p == NULL || n == 0U) { h->ErrorCode = MYI2C_ERROR_INVALID_PARAM; return HAL_ERROR; }
    if (bus_low()) return HAL_BUSY;
    bus(1);
    if (a != DEV8) return nack(h);
    if (busy()) { sim.writes_while_busy++; return nack(h); }
    sim.mem_writes++;
    if (sim.fault_after_writes != 0U && sim.mem_writes == sim.fault_after_writes) sim.bus_fault = 1;
    for (uint16_t i = 0; i < n; ++i) {   /* page rollover cua AT24C02 */
        sim.mem[(uint8_t)((m & ~7U) | ((m + i) & 7U))] = p[i];
    }
    bus(1U + n);
    sim.busy_until_us = sim.now_us + sim.twr_us;
    return HAL_OK;
}

HAL_StatusTypeDef myI2C_Mem_Read(myI2C_HandleTypeDef *h, uint16_t a, uint16_t m, uint16_t ms,
                                 uint8_t *p, uint16_t n, uint32_t t)
{
    (void)ms; (void)t;
    if (p == NULL || n == 0U) { h->ErrorCode = MYI2C_ERROR_INVALID_PARAM; return HAL_ERROR; }
    if (bus_low()) return HAL_BUSY;
    bus(1);
    if (a != DEV8 || busy()) return nack(h);
    bus(2U + n);
    for (uint16_t i = 0; i < n; ++i) p[i] = sim.mem[(uint8_t)(m + i)];
    return HAL_OK;
}

HAL_StatusTypeDef myI2C_Mem_Read_IT(myI2C_HandleTypeDef *h, uint16_t a, uint16_t m, uint16_t ms,
                                    uint8_t *p, uint16_t n)
{
    (void)ms;
    if (p == NULL || n == 0U) { h->ErrorCode = MYI2C_ERROR_INVALID_PARAM; return HAL_ERROR; }
    if (sim.it_pending || bus_low()) return HAL_BUSY;
    if (a != DEV8 || busy()) return nack(h);
    sim.it_pending = 1;
    sim.it_started = 1;
    sim.it_dst = p;
    sim.it_addr = (uint8_t)m;
    sim.it_len = n;
    sim.it_due_us = sim.now_us + sim.it_delay_us;
    return HAL_OK;
}
