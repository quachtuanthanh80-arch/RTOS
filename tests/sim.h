#ifndef SIM_H
#define SIM_H
#include "main.h"
#include "myI2C.h"
#include "FreeRTOS.h"
#include "task.h"

typedef struct {
    uint64_t now_us;
    uint32_t byte_us;        /* 9 bit: 90 us @100 kHz, 22.5 -> 23 us @400 kHz */
    uint32_t twr_us;         /* thoi gian ghi noi cua EEPROM */
    uint8_t mem[256];
    uint64_t busy_until_us;
    /* giao dich _IT dang chay */
    int it_pending, it_started, it_never;
    uint64_t it_due_us;
    uint64_t it_delay_us;
    HAL_StatusTypeDef it_kind;
    uint8_t *it_dst;
    uint8_t it_addr;
    uint16_t it_len;
    /* RTOS */
    int rtos;
    uint32_t notify;
    uint64_t deadline_us;    /* test dat: moc het han cua lan cho hien tai */
    /* bo dem de kiem tra tinh chat */
    uint32_t notify_gives, null_notify, waits, zero_tick_waits, premature_waits;
    uint32_t reinit, mem_writes, writes_while_busy, error_handler;
    /* mo phong ma loi cua IsDeviceReady */
    uint32_t ready_err;           /* ma loi khi IsDeviceReady bi NACK (mac dinh TIMEOUT) */
    int bus_fault;                /* khac 0: IsDeviceReady tra HAL_ERROR + BERR */
    uint32_t ready_calls;         /* dem loi goi IsDeviceReady */
    uint32_t fault_after_writes;  /* 0 = tat; Mem_Write thanh cong thu N thi bat bus_fault */
} Sim;

extern Sim sim;
extern myI2C_HandleTypeDef hi2c1;
void sim_reset(uint32_t byte_us, uint32_t twr_us);
void sim_advance(uint64_t us);
#endif
