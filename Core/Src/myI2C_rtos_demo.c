/* Code TU VIET cua nhom: 4 kich ban FreeRTOS dung chung bus I2C1.
 *  A/B: I2C_A (20 ms, 8 byte, D7 = luc doc) + I2C_B (50 ms, 9 byte) prio 1 + Task_Load prio 0;
 *       A doc Polling, B doc bang ngat (Demo_MemRead_IT_Wait).
 *  C/D: Task_High (prio 3, deadline 5 ms, D7 = tu luc xin khoa den khi doc xong),
 *       Task_Med (prio 2, dot CPU 15 ms, D8), Task_Low (prio 1, 100 ms);
 *       C khoa bang Binary Semaphore, D bang Mutex (Priority Inheritance). */
#include "myI2C_rtos_demo.h"
#include "myI2C_demo.h"
#include "task.h"
#include "semphr.h"
#include <string.h>

#if (MYI2C_ACTIVE_SCENARIO < 1) || (MYI2C_ACTIVE_SCENARIO > 4)
#error "MYI2C_ACTIVE_SCENARIO must be 1, 2, 3, or 4."
#endif
#define SCENARIO_AB (MYI2C_ACTIVE_SCENARIO <= MYI2C_SCENARIO_B_INTERRUPT)

/* Marker Logic Analyzer: D7 = PA8, D8 = PA9 (ghi BSRR: 1 lenh, khong can khoa). */
#define D7(on) (GPIOA->BSRR = (on) ? (1UL << 8) : (1UL << (8 + 16)))
#define D8(on) (GPIOA->BSRR = (on) ? (1UL << 9) : (1UL << (9 + 16)))

volatile MyI2C_TaskStats myI2C_task_stats[2];
static volatile uint32_t bg_counter;   /* A/B: vong Task_Load, C/D: so lan Task_Med */
static SemaphoreHandle_t bus_lock;

typedef struct {
    uint8_t stats;        /* o trong myI2C_task_stats */
    uint8_t addr;         /* o nho EEPROM (0x20..0x28) */
    uint8_t len;          /* so byte doc (<= 9) */
    uint8_t shown;        /* chi so byte luu vao last_value */
    uint8_t mark_d7;      /* 0=khong, 1=luc doc (A/B), 2=tu luc xin khoa den khi tra khoa (C/D) */
    uint32_t io_ms;       /* timeout doc I2C (10 ms A/B, 20 ms C/D nhu ban goc) */
    uint32_t lock_ms;     /* cho khoa toi da */
    uint32_t deadline_ms; /* tinh tu luc phat hanh (release) */
} ReadJob;

static void update_max(volatile uint32_t *max, uint32_t v) { if (v > *max) { *max = v; } }

/* Xin khoa -> doc -> tra khoa -> ghi thong ke. on_locked chay ngay khi vua giu khoa. */
static void locked_read(const ReadJob *j, TickType_t release, void (*on_locked)(void))
{
    volatile MyI2C_TaskStats *s = &myI2C_task_stats[j->stats];
    const TickType_t asked = xTaskGetTickCount();
    uint32_t waited = j->lock_ms;
    uint8_t buf[9] = {0};

    if (j->mark_d7 == 2U) { D7(1); }
    if (xSemaphoreTake(bus_lock, Demo_MsToTicks(j->lock_ms)) == pdTRUE) {
        waited = (uint32_t)(xTaskGetTickCount() - asked) * portTICK_PERIOD_MS;
        if (on_locked != NULL) {
            on_locked();
        }
        if (j->mark_d7 == 1U) { D7(1); }
#if MYI2C_ACTIVE_SCENARIO == MYI2C_SCENARIO_B_INTERRUPT
        HAL_StatusTypeDef r = Demo_MemRead_IT_Wait(j->addr, buf, j->len, j->io_ms);
#else
        HAL_StatusTypeDef r = myI2C_Mem_Read(&hi2c1, DEMO_EEPROM_ADDR8, j->addr,
                                             I2C_MEMADD_SIZE_8BIT, buf, j->len, j->io_ms);
#endif
        if (j->mark_d7 == 1U) { D7(0); }
        xSemaphoreGive(bus_lock);
        if (j->mark_d7 == 2U) { D7(0); }

        s->last_status = r;
        s->last_value = buf[j->shown];
        if (r != HAL_OK) {
            ++s->transfer_errors;
        } else if (memcmp(buf, &demo_eeprom_pattern[j->addr - 0x20U], j->len) != 0) {
            ++s->data_errors;
        } else {
            ++s->success;
        }
    } else {
        if (j->mark_d7 == 2U) { D7(0); }
        ++s->mutex_timeouts;
    }

    const uint32_t resp = (uint32_t)(xTaskGetTickCount() - release) * portTICK_PERIOD_MS;
    update_max(&s->max_mutex_wait_ms, waited);
    update_max(&s->max_response_ms, resp);
    if (resp > j->deadline_ms) {
        ++s->deadline_misses;
    }
}

#if SCENARIO_AB

static TickType_t common_start;   /* moc chung -> 2 task khong troi pha */
static const ReadJob jobs[2] = {
    {0U, 0x20U, 8U, 0U, 1U, 10U, 10U, 20U},   /* I2C_A */
    {1U, 0x20U, 9U, 8U, 0U, 10U, 10U, 50U}    /* I2C_B */
};

static void reader_task(void *argument)
{
    const ReadJob *j = argument;
    TickType_t last_wake = common_start;
    for (;;) {
        vTaskDelayUntil(&last_wake, Demo_MsToTicks(j->deadline_ms));   /* chu ky = deadline */
        locked_read(j, last_wake, NULL);
    }
}

/* Task_Load (prio 0): dao D8, bg_counter do CPU con ranh. Giu 80/80 vong de
 * delta_2s so sanh duoc voi so do cu. */
static void load_task(void *argument)
{
    (void)argument;
    for (;;) {
        D8(1);
        for (volatile uint32_t i = 0U; i < 80U; ++i) { __NOP(); }
        D8(0);
        for (volatile uint32_t i = 0U; i < 80U; ++i) { __NOP(); }
        ++bg_counter;
    }
}

#else /* C / D */

static TaskHandle_t h_task_high;
static TaskHandle_t h_task_med;

static void high_task(void *argument)
{
    static const ReadJob job = {0U, 0x20U, 1U, 0U, 2U, 20U, 50U, 5U};
    (void)argument;
    for (;;) {
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        locked_read(&job, xTaskGetTickCount(), NULL);
    }
}

static void med_task(void *argument)
{
    (void)argument;
    for (;;) {
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        D8(1);
        const uint32_t start_ms = HAL_GetTick();
        while ((uint32_t)(HAL_GetTick() - start_ms) < 15U) {
            __NOP();
        }
        D8(0);
        ++bg_counter;
    }
}

/* Task_Low vua giu khoa thi danh thuc High (phai cho khoa) va Med (chen CPU). */
static void wake_high_and_med(void)
{
    xTaskNotifyGive(h_task_high);
    xTaskNotifyGive(h_task_med);
}

static void low_task(void *argument)
{
    static const ReadJob job = {1U, 0x28U, 1U, 0U, 0U, 20U, 50U, 100U};
    TickType_t last_wake = xTaskGetTickCount();
    (void)argument;
    for (;;) {
        vTaskDelayUntil(&last_wake, Demo_MsToTicks(job.deadline_ms));
        locked_read(&job, xTaskGetTickCount(), wake_high_and_med);
    }
}

#endif

const char *DemoRtos_ScenarioName(void)
{
    static const char *const names[4] = {
        "A: Polling + Task_Load", "B: Interrupt _IT + Task_Load",
        "C: Binary Semaphore (Priority Inversion)", "D: Mutex (Priority Inheritance)"};
    return names[MYI2C_ACTIVE_SCENARIO - 1];
}

uint32_t DemoRtos_GetBgCounter(void)
{
    return bg_counter;
}

static void create(TaskFunction_t fn, const char *name, uint16_t stack, void *arg,
                   UBaseType_t prio, TaskHandle_t *handle)
{
    if (xTaskCreate(fn, name, stack, arg, tskIDLE_PRIORITY + prio, handle) != pdPASS) {
        Error_Handler();
    }
}

void DemoRtos_CreateTasks(void)
{
    /* Moi so ms/tick o tren gia dinh tick 1 ms. */
    if (configTICK_RATE_HZ != 1000U) {
        Error_Handler();
    }

    /* PA8/PA9: output push-pull, fast, khong pull. */
    RCC->IOPENR |= RCC_IOPENR_GPIOAEN;
    (void)RCC->IOPENR;
    GPIOA->BSRR = (3UL << (8 + 16));
    GPIOA->OTYPER &= ~(3UL << 8);
    GPIOA->PUPDR &= ~(0xFUL << 16);
    GPIOA->OSPEEDR = (GPIOA->OSPEEDR & ~(0xFUL << 16)) | (0xAUL << 16);
    GPIOA->MODER = (GPIOA->MODER & ~(0xFUL << 16)) | (0x5UL << 16);

    bg_counter = 0U;
    memset((void *)myI2C_task_stats, 0, sizeof(myI2C_task_stats));

#if MYI2C_ACTIVE_SCENARIO == MYI2C_SCENARIO_C_SEMAPHORE_PI
    /* Binary semaphore tao ra o trang thai rong -> Give 1 lan de "mo khoa". */
    bus_lock = xSemaphoreCreateBinary();
    if (bus_lock == NULL || xSemaphoreGive(bus_lock) != pdTRUE) {
        Error_Handler();
    }
#else
    bus_lock = xSemaphoreCreateMutex();   /* A/B/D: Mutex co Priority Inheritance */
    if (bus_lock == NULL) {
        Error_Handler();
    }
#endif

#if SCENARIO_AB
    common_start = xTaskGetTickCount();
    create(reader_task, "I2C_A", 256U, (void *)&jobs[0], 1U, NULL);
    create(reader_task, "I2C_B", 256U, (void *)&jobs[1], 1U, NULL);
    create(load_task, "Task_Load", 128U, NULL, 0U, NULL);
#else
    create(high_task, "Task_High", 256U, NULL, 3U, &h_task_high);
    create(med_task, "Task_Med", 128U, NULL, 2U, &h_task_med);
    create(low_task, "Task_Low", 256U, NULL, 1U, NULL);
#endif
}
