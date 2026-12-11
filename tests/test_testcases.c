/* Testcase theo slide 5-9 (THUYET_TRINH_MYI2C.pptx) chay tren mo phong PC.
 * Moi ham tc_* ung voi mot bullet tren slide; in PASS/FAIL kem ma testcase.
 * TC-A/C/D can FreeRTOS that tren mach nen chi in INFO, khong tinh la PASS. */
#include "sim.h"
#include "myI2C_demo.h"
#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; printf("  FAIL " __VA_ARGS__); printf("\n"); return 0; } } while (0)

static const char *const st[4] = {"OK", "ERROR", "BUSY", "TIMEOUT"};
static HAL_StatusTypeDef run_res;

static void verdict(int ok, const char *code, const char *desc)
{
    printf("%s %s %s\n", ok ? "PASS" : "FAIL", code, desc);
}

/* Khoi UART gia lap, dung dinh dang print_demo_report trong main_user_code.c.txt */
static void print_uart(HAL_StatusTypeDef res)
{
    printf("--- UART gia lap (doi chieu slide 6) ---\n=== myI2C Bare-Metal Test ===\nScan ACK addr:");
    for (uint8_t a = 0x08U; a <= 0x77U; ++a)
        if (myI2C_demo.ack[a] != 0U) printf(" 0x%02X", a);
    printf("\nprobe=%s write=%s read=%s\nreceived:",
           st[myI2C_demo.probe_status & 3U], st[myI2C_demo.write_status & 3U],
           st[myI2C_demo.read_status & 3U]);
    for (uint8_t i = 0U; i < 8U; ++i) printf(" %02X", myI2C_demo.received[i]);
    printf("\nnack(0x%02X)=%s(err=0x%02lX) after_err=%s invalid=%s(err=0x%03lX) res=%s\n"
           "RESULT: %s (pass=%u)\n--- het UART ---\n",
           myI2C_demo.absent_addr, st[myI2C_demo.nack_status & 3U],
           (unsigned long)myI2C_demo.nack_error_code, st[myI2C_demo.after_error_status & 3U],
           st[myI2C_demo.invalid_status & 3U], (unsigned long)myI2C_demo.invalid_error_code,
           st[res & 3U], (myI2C_demo.pass != 0U) ? "PASS" : "FAIL", (unsigned)myI2C_demo.pass);
}

static int tc_n1(void)
{
    CHECK(myI2C_demo.ack[0x50] == 1U, "ack[0x50]=%u", myI2C_demo.ack[0x50]);
    for (unsigned a = 0x08U; a <= 0x77U; ++a)
        if (a != 0x50U) CHECK(myI2C_demo.ack[a] == 0U, "ack[0x%02X] != 0", a);
    CHECK(myI2C_demo.probe_status == HAL_OK, "probe_status=%d", (int)myI2C_demo.probe_status);
    return 1;
}

static int tc_n2(void)
{
    CHECK(memcmp(&sim.mem[0x20], demo_eeprom_pattern, 9) == 0, "mem 0x20..0x28 khac mau");
    CHECK(myI2C_demo.write_status == HAL_OK, "write_status=%d", (int)myI2C_demo.write_status);
    CHECK(sim.mem_writes == 2U, "mem_writes=%u", (unsigned)sim.mem_writes);
    return 1;
}

static int tc_n3(void)
{
    CHECK(myI2C_demo.read_status == HAL_OK, "read_status=%d", (int)myI2C_demo.read_status);
    CHECK(memcmp((const void *)myI2C_demo.received, demo_eeprom_pattern, 8) == 0, "received khac mau");
    return 1;
}

static int tc_n4(void)
{
    CHECK(myI2C_demo.absent_addr == 0x51U, "absent_addr=0x%02X", myI2C_demo.absent_addr);
    CHECK(myI2C_demo.nack_status == HAL_ERROR, "nack_status=%d", (int)myI2C_demo.nack_status);
    CHECK((myI2C_demo.nack_error_code & MYI2C_ERROR_AF) != 0U, "nack_error_code=0x%lX",
          (unsigned long)myI2C_demo.nack_error_code);
    CHECK(myI2C_demo.after_error_status == HAL_OK, "after_error_status=%d", (int)myI2C_demo.after_error_status);
    return 1;
}

static int tc_n5(void)
{
    CHECK(myI2C_demo.invalid_status == HAL_ERROR, "invalid_status=%d", (int)myI2C_demo.invalid_status);
    CHECK((myI2C_demo.invalid_error_code & MYI2C_ERROR_INVALID_PARAM) != 0U, "invalid_error_code=0x%lX",
          (unsigned long)myI2C_demo.invalid_error_code);
    CHECK(myI2C_demo.pass == 1U, "pass=%u", myI2C_demo.pass);
    return 1;
}

static int tc_n6(void)
{
    /* Khong go bus: SDA = 0 -> moi giao dich I2C cua mock tra HAL_BUSY -> bai test hong. */
    sim_reset(90U, 5000U);
    sim.stuck_pulses = 5;   /* slave giu SDA them 5 xung SCL (reset giua luc doc) */
    CHECK(Demo_RunBareMetal() != HAL_OK, "Demo_RunBareMetal KHONG go bus van OK (mock khong phu thuoc bus)");
    CHECK(myI2C_demo.pass == 0U, "pass=%u khi bus ket", myI2C_demo.pass);

    /* Go bus truoc (nhu MX_I2C1_Init trong main) -> bai test dat. */
    sim_reset(90U, 5000U);
    sim.stuck_pulses = 5;
    CHECK(Demo_BusRecover() == HAL_OK, "Demo_BusRecover != OK");
    CHECK(sim.scl_pulses == 5U, "scl_pulses=%u, mong 5", (unsigned)sim.scl_pulses);
    CHECK(sim.stop_seen == 1U, "stop_seen=%u", (unsigned)sim.stop_seen);
    CHECK(Demo_RunBareMetal() == HAL_OK, "Demo_RunBareMetal sau go bus != OK");
    CHECK(myI2C_demo.pass == 1U, "pass=%u", myI2C_demo.pass);
    return 1;
}

static int tc_b(void)
{
    uint8_t buf[8] = {0};
    sim_reset(90U, 3000U);
    sim.rtos = 1;
    sim.it_delay_us = 1000U;
    sim.deadline_us = sim.now_us + 10000U;
    CHECK(Demo_MemRead_IT_Wait(0x20U, buf, 8U, 10U) == HAL_OK, "Demo_MemRead_IT_Wait != OK");
    CHECK(sim.waits >= 1U, "waits=%u (CPU khong duoc nha)", (unsigned)sim.waits);
    CHECK(sim.zero_tick_waits == 0U, "zero_tick_waits=%u (quay vong)", (unsigned)sim.zero_tick_waits);
    return 1;
}

int main(void)
{
    sim_reset(90U, 5000U);   /* 100 kHz, tWR xau nhat */
    run_res = Demo_RunBareMetal();
    print_uart(run_res);

    int ok;
    ok = tc_n1(); verdict(ok, "TC-N1", "Quet bus tim dung AT24C02 o 0x50");
    ok = tc_n2(); verdict(ok, "TC-N2", "Ghi ACK polling 5A..DE (0x20..0x27) + A5 (0x28)");
    ok = tc_n3(); verdict(ok, "TC-N3", "Doc lai bang Repeated START, khop du lieu");
    ok = tc_n4(); verdict(ok, "TC-N4", "NACK dia chi trong 0x51 -> hoi phuc bus, _IT doc 0x5A");
    ok = tc_n5(); verdict(ok, "TC-N5", "Chan tham so sai (NULL)");
    ok = tc_n6(); verdict(ok, "TC-N6", "Bus ket luc khoi dong (bam reset giua luc doc)");
    ok = tc_b();  verdict(ok, "TC-B", "Ngat _IT nha CPU trong luc truyen (task ngu, khong quay vong)");
    printf("INFO TC-A/C/D: xem prove_invariants I4/I5 (mo hinh) + so do tren mach (slide 7-9)\n");

    printf(failures ? "TESTCASE: %d FAIL\n" : "TESTCASE: TAT CA PASS\n", failures);
    return failures ? 1 : 0;
}
