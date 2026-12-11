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
    int it_double;           /* khac 0: ISR goi them callback thu hai (kieu nguoc lai) ngay sau callback dau */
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
    /* mo phong chan PB8 (SCL) / PB9 (SDA) cho Demo_BusRecover */
    uint8_t stuck_pulses;         /* so xung SCL truoc khi slave nha SDA; 0xFF = chap vinh vien */
    int scl_stuck;                /* khac 0: SCL luon doc 0 */
    /* slave-TRANSMITTER bi ngat giua byte (reset MCU luc dang doc EEPROM): xuat cac bit
     * con lai cua slave_tx_byte (MSB truoc), keo SDA = 0 khi bit hien tai = 0, chuyen bit
     * o moi canh xuong SCL; het bit thi nha SDA (master se NACK). 0 bit = tat mo hinh. */
    uint8_t slave_tx_byte;
    uint8_t slave_tx_bits_left;   /* so bit con lai, gom bit dang xuat (0..8) */
    uint8_t scl_out, sda_out;     /* muc master xuat (1 = nha) */
    uint32_t scl_pulses;          /* so xung SCL (canh len, master nha SDA) */
    uint32_t stop_seen;           /* so lan SDA 0->1 trong luc SCL giu 1 */
    uint32_t pp_violation;        /* HAL_GPIO_Init push-pull tren PB8/PB9 */
    uint32_t od_inits;            /* HAL_GPIO_Init PB8/PB9 o che do OUTPUT_OD */
} Sim;

extern Sim sim;
extern myI2C_HandleTypeDef hi2c1;
void sim_reset(uint32_t byte_us, uint32_t twr_us);
void sim_advance(uint64_t us);
#endif
