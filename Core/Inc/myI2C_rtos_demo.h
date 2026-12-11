#ifndef MYI2C_RTOS_DEMO_H
#define MYI2C_RTOS_DEMO_H

#include <stdint.h>
#include "main.h"
#include "myI2C.h"

#define MYI2C_SCENARIO_A_POLLING       1
#define MYI2C_SCENARIO_B_INTERRUPT     2
#define MYI2C_SCENARIO_C_SEMAPHORE_PI  3
#define MYI2C_SCENARIO_D_MUTEX_PI      4

/* ============================================================================
 * CHON KICH BAN TEST TAI DAY (doi so 1..4 -> Ctrl+S -> Build & Run):
 *   1 = Kich ban A: Polling + Task_Load (CPU bi treo trong luc cho I2C)
 *   2 = Kich ban B: Ngat _IT + Task_Load (CPU ranh cho Task_Load chay xen ke)
 *   3 = Kich ban C: Binary Semaphore (Loi dao nguoc uu tien ~15ms)
 *   4 = Kich ban D: Mutex Priority Inheritance (Het dao nguoc uu tien <=1ms)
 * ============================================================================ */
#define MYI2C_ACTIVE_SCENARIO MYI2C_SCENARIO_D_MUTEX_PI

/* Chi dung cho verification/verify_build.py (bien dich ca 4 kich ban). */
#ifdef MYI2C_ACTIVE_SCENARIO_OVERRIDE
#undef MYI2C_ACTIVE_SCENARIO
#define MYI2C_ACTIVE_SCENARIO MYI2C_ACTIVE_SCENARIO_OVERRIDE
#endif

typedef struct {
    uint32_t success;
    uint32_t transfer_errors;
    uint32_t data_errors;
    uint32_t mutex_timeouts;
    uint32_t max_mutex_wait_ms;
    uint32_t max_response_ms;
    uint32_t deadline_misses;
    HAL_StatusTypeDef last_status;
    uint8_t last_value;
} MyI2C_TaskStats;

extern volatile MyI2C_TaskStats myI2C_task_stats[2];

/* Run exactly once after osKernelInitialize and before osKernelStart.
 * Requires Demo_RunBareMetal to have initialized EEPROM values first.
 */
void DemoRtos_CreateTasks(void);
const char *DemoRtos_ScenarioName(void);
uint32_t DemoRtos_GetBgCounter(void);

#endif
