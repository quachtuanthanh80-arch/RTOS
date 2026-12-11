#include "myI2C_rtos_demo.h"
#include "myI2C_demo.h"
#include "main.h"
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include <string.h>

#if (MYI2C_ACTIVE_SCENARIO < 1) || (MYI2C_ACTIVE_SCENARIO > 4)
#error "MYI2C_ACTIVE_SCENARIO must be 1, 2, 3, or 4."
#endif

#define MARKER_D7_PIN (1UL << 8)  /* PA8 -> Arduino D7 (CN9) */
#define MARKER_D8_PIN (1UL << 9)  /* PA9 -> Arduino D8 (CN5) */

volatile MyI2C_TaskStats myI2C_task_stats[2];
static volatile uint32_t bg_counter;
static SemaphoreHandle_t bus_lock;

static inline void marker_d7_high(void) { GPIOA->BSRR = MARKER_D7_PIN; }
static inline void marker_d7_low(void)  { GPIOA->BSRR = (MARKER_D7_PIN << 16); }
static inline void marker_d8_high(void) { GPIOA->BSRR = MARKER_D8_PIN; }
static inline void marker_d8_low(void)  { GPIOA->BSRR = (MARKER_D8_PIN << 16); }

static void marker_pins_init(void)
{
    RCC->IOPENR |= RCC_IOPENR_GPIOAEN;
    (void)RCC->IOPENR;

    GPIOA->BSRR = ((MARKER_D7_PIN | MARKER_D8_PIN) << 16);
    GPIOA->OTYPER &= ~(MARKER_D7_PIN | MARKER_D8_PIN);
    GPIOA->PUPDR &= ~((3UL << 16) | (3UL << 18));
    GPIOA->OSPEEDR = (GPIOA->OSPEEDR & ~((3UL << 16) | (3UL << 18))) |
                     (2UL << 16) | (2UL << 18);
    GPIOA->MODER = (GPIOA->MODER & ~((3UL << 16) | (3UL << 18))) |
                   (1UL << 16) | (1UL << 18);
}

static void record_transfer_result(volatile MyI2C_TaskStats *stats,
                                   HAL_StatusTypeDef result, uint8_t value,
                                   uint8_t data_ok)
{
    stats->last_status = result;
    stats->last_value = value;
    if (result != HAL_OK) {
        ++stats->transfer_errors;
    } else if (data_ok == 0U) {
        ++stats->data_errors;
    } else {
        ++stats->success;
    }
}

static void record_timing(volatile MyI2C_TaskStats *stats,
                          uint32_t wait_ms, uint32_t response_ms,
                          uint32_t deadline_ms)
{
    if (wait_ms > stats->max_mutex_wait_ms) {
        stats->max_mutex_wait_ms = wait_ms;
    }
    if (response_ms > stats->max_response_ms) {
        stats->max_response_ms = response_ms;
    }
    if (response_ms > deadline_ms) {
        ++stats->deadline_misses;
    }
}

#if (MYI2C_ACTIVE_SCENARIO == MYI2C_SCENARIO_A_POLLING) || \
    (MYI2C_ACTIVE_SCENARIO == MYI2C_SCENARIO_B_INTERRUPT)

typedef struct {
    uint8_t index;
    uint8_t word_addr;
    uint8_t length;
    uint8_t mark_d7;
    uint32_t period_ms;
} ReaderConfig;

static TickType_t common_start;
static const uint8_t expected_block[9] = {
    0x5AU, 0x12U, 0x34U, 0x56U, 0x78U, 0x9AU, 0xBCU, 0xDEU, 0xA5U
};
static const ReaderConfig readers[2] = {
    {0U, 0x20U, 8U, 1U, 20U},
    {1U, 0x20U, 9U, 0U, 50U}
};

static void reader_task(void *argument)
{
    const ReaderConfig *config = argument;
    volatile MyI2C_TaskStats *stats = &myI2C_task_stats[config->index];
    TickType_t last_wake = common_start;
    TickType_t period = pdMS_TO_TICKS(config->period_ms);

    for (;;) {
        vTaskDelayUntil(&last_wake, period);
        uint32_t started = HAL_GetTick();
        uint8_t buf[9] = {0};

        if (xSemaphoreTake(bus_lock, pdMS_TO_TICKS(10U)) == pdTRUE) {
            uint32_t waited = (uint32_t)(HAL_GetTick() - started);
            if (config->mark_d7 != 0U) {
                marker_d7_high();
            }
            HAL_StatusTypeDef result =
#if MYI2C_ACTIVE_SCENARIO == MYI2C_SCENARIO_B_INTERRUPT
                /* Ngat: myI2C_Mem_Read_IT + Task Notification (task ngu trong luc truyen) */
                Demo_MemRead_IT_Wait(config->word_addr, buf, config->length, 10U);
#else
                /* Polling: myI2C_Mem_Read cho co trong vong lap (CPU bi giu) */
                myI2C_Mem_Read(&hi2c1, DEMO_EEPROM_ADDR8, config->word_addr,
                               I2C_MEMADD_SIZE_8BIT, buf, config->length, 10U);
#endif
            if (config->mark_d7 != 0U) {
                marker_d7_low();
            }
            xSemaphoreGive(bus_lock);

            uint8_t data_ok = (memcmp(buf, expected_block, config->length) == 0) ? 1U : 0U;
            uint8_t shown = (config->index == 0U) ? buf[0] : buf[config->length - 1U];
            record_transfer_result(stats, result, shown, data_ok);

            uint32_t resp_ms = (uint32_t)(xTaskGetTickCount() - last_wake) * portTICK_PERIOD_MS;
            record_timing(stats, waited, resp_ms, config->period_ms);
        } else {
            ++stats->mutex_timeouts;
            uint32_t resp_ms = (uint32_t)(xTaskGetTickCount() - last_wake) * portTICK_PERIOD_MS;
            record_timing(stats, 10U, resp_ms, config->period_ms);
        }
    }
}

static void load_task(void *argument)
{
    (void)argument;
    for (;;) {
        marker_d8_high();
        for (volatile uint32_t i = 0U; i < 80U; ++i) {
            __NOP();
        }
        marker_d8_low();
        for (volatile uint32_t i = 0U; i < 80U; ++i) {
            __NOP();
        }
        ++bg_counter;
    }
}

#else

#define PI_CYCLE_PERIOD_MS  100U
#define PI_MED_BURN_MS      15U
#define PI_HIGH_DEADLINE_MS 5U
#define PI_LOCK_TIMEOUT_MS  50U

static TaskHandle_t h_task_high;
static TaskHandle_t h_task_med;

static void high_task(void *argument)
{
    (void)argument;
    volatile MyI2C_TaskStats *stats = &myI2C_task_stats[0];

    for (;;) {
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        uint32_t req_ms = HAL_GetTick();
        uint8_t val = 0U;

        marker_d7_high();
        if (xSemaphoreTake(bus_lock, pdMS_TO_TICKS(PI_LOCK_TIMEOUT_MS)) == pdTRUE) {
            uint32_t waited_ms = (uint32_t)(HAL_GetTick() - req_ms);
            HAL_StatusTypeDef result = myI2C_Mem_Read(&hi2c1, DEMO_EEPROM_ADDR8, 0x20U,
                                                      I2C_MEMADD_SIZE_8BIT, &val, 1U, 20U);
            xSemaphoreGive(bus_lock);
            marker_d7_low();

            record_transfer_result(stats, result, val, (val == 0x5AU) ? 1U : 0U);
            uint32_t resp_ms = (uint32_t)(HAL_GetTick() - req_ms);
            record_timing(stats, waited_ms, resp_ms, PI_HIGH_DEADLINE_MS);
        } else {
            marker_d7_low();
            ++stats->mutex_timeouts;
            uint32_t resp_ms = (uint32_t)(HAL_GetTick() - req_ms);
            record_timing(stats, PI_LOCK_TIMEOUT_MS, resp_ms, PI_HIGH_DEADLINE_MS);
        }
    }
}

static void med_task(void *argument)
{
    (void)argument;
    for (;;) {
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        marker_d8_high();
        uint32_t start_ms = HAL_GetTick();
        while ((uint32_t)(HAL_GetTick() - start_ms) < PI_MED_BURN_MS) {
            __NOP();
        }
        marker_d8_low();
        ++bg_counter;
    }
}

static void low_task(void *argument)
{
    (void)argument;
    volatile MyI2C_TaskStats *stats = &myI2C_task_stats[1];
    TickType_t last_wake = xTaskGetTickCount();
    const TickType_t period = pdMS_TO_TICKS(PI_CYCLE_PERIOD_MS);

    for (;;) {
        vTaskDelayUntil(&last_wake, period);
        uint32_t started_ms = HAL_GetTick();
        uint8_t val = 0U;

        if (xSemaphoreTake(bus_lock, pdMS_TO_TICKS(PI_LOCK_TIMEOUT_MS)) == pdTRUE) {
            uint32_t waited_ms = (uint32_t)(HAL_GetTick() - started_ms);
            if (h_task_high != NULL) {
                xTaskNotifyGive(h_task_high);
            }
            if (h_task_med != NULL) {
                xTaskNotifyGive(h_task_med);
            }
            HAL_StatusTypeDef result = myI2C_Mem_Read(&hi2c1, DEMO_EEPROM_ADDR8, 0x28U,
                                                      I2C_MEMADD_SIZE_8BIT, &val, 1U, 20U);
            xSemaphoreGive(bus_lock);

            record_transfer_result(stats, result, val, (val == 0xA5U) ? 1U : 0U);
            uint32_t resp_ms = (uint32_t)(HAL_GetTick() - started_ms);
            record_timing(stats, waited_ms, resp_ms, PI_CYCLE_PERIOD_MS);
        } else {
            ++stats->mutex_timeouts;
        }
    }
}

#endif

const char *DemoRtos_ScenarioName(void)
{
#if MYI2C_ACTIVE_SCENARIO == MYI2C_SCENARIO_A_POLLING
    return "A: Polling + Task_Load";
#elif MYI2C_ACTIVE_SCENARIO == MYI2C_SCENARIO_B_INTERRUPT
    return "B: Interrupt _IT + Task_Load";
#elif MYI2C_ACTIVE_SCENARIO == MYI2C_SCENARIO_C_SEMAPHORE_PI
    return "C: Binary Semaphore (Priority Inversion)";
#else
    return "D: Mutex (Priority Inheritance)";
#endif
}

uint32_t DemoRtos_GetBgCounter(void)
{
    return bg_counter;
}

void DemoRtos_CreateTasks(void)
{
    if (configTICK_RATE_HZ != 1000U) {
        Error_Handler();
    }

    marker_pins_init();
    bg_counter = 0U;
    memset((void *)myI2C_task_stats, 0, sizeof(myI2C_task_stats));

#if (MYI2C_ACTIVE_SCENARIO == MYI2C_SCENARIO_A_POLLING) || \
    (MYI2C_ACTIVE_SCENARIO == MYI2C_SCENARIO_B_INTERRUPT)
    bus_lock = xSemaphoreCreateMutex();
    if (bus_lock == NULL) {
        Error_Handler();
    }
    common_start = xTaskGetTickCount();
    if (xTaskCreate(reader_task, "I2C_A", 256U, (void *)&readers[0],
                    tskIDLE_PRIORITY + 1U, NULL) != pdPASS) {
        Error_Handler();
    }
    if (xTaskCreate(reader_task, "I2C_B", 256U, (void *)&readers[1],
                    tskIDLE_PRIORITY + 1U, NULL) != pdPASS) {
        Error_Handler();
    }
    if (xTaskCreate(load_task, "Task_Load", 128U, NULL,
                    tskIDLE_PRIORITY, NULL) != pdPASS) {
        Error_Handler();
    }
#else
#if MYI2C_ACTIVE_SCENARIO == MYI2C_SCENARIO_C_SEMAPHORE_PI
    bus_lock = xSemaphoreCreateBinary();
    if (bus_lock == NULL || xSemaphoreGive(bus_lock) != pdTRUE) {
        Error_Handler();
    }
#else
    bus_lock = xSemaphoreCreateMutex();
    if (bus_lock == NULL) {
        Error_Handler();
    }
#endif
    if (xTaskCreate(high_task, "Task_High", 256U, NULL,
                    tskIDLE_PRIORITY + 3U, &h_task_high) != pdPASS) {
        Error_Handler();
    }
    if (xTaskCreate(med_task, "Task_Med", 128U, NULL,
                    tskIDLE_PRIORITY + 2U, &h_task_med) != pdPASS) {
        Error_Handler();
    }
    if (xTaskCreate(low_task, "Task_Low", 256U, NULL,
                    tskIDLE_PRIORITY + 1U, NULL) != pdPASS) {
        Error_Handler();
    }
#endif
}
