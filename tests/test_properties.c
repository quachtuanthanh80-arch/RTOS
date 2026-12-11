/* Property test (sinh ngau nhien co seed, in phan vi du nho nhat khi sai).
 * Bien dich 2 lan: voi code moi (Core/) va voi code goc trong bao cao (-DBUILD_ORIGINAL).
 * Moi tinh chat ung voi mot loi da gap/da sua (xem README.md). */
#include "sim.h"
#include "myI2C_demo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef BUILD_ORIGINAL
#define NAME "ORIGINAL"
#else
#define NAME "NEW"
#endif

static uint64_t rng = 0x9E3779B97F4A7C15ULL;
static uint32_t rnd(uint32_t n)   /* xorshift64*, [0, n) */
{
    rng ^= rng >> 12; rng ^= rng << 25; rng ^= rng >> 27;
    return n ? (uint32_t)((rng * 0x2545F4914F6CDD1DULL) >> 33) % n : 0U;
}

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; printf("  FAIL " __VA_ARGS__); printf("\n"); return 0; } } while (0)

/* ---------------------------------------------------------------------------
 * P1 Demo_MemRead_IT_Wait: ket qua dung voi moi thoi diem/kieu ngat, het han
 * thi reinit, khong ngu sai thoi gian, khong de lai trang thai cho lan sau.
 * Bug lien quan: dua tranh ISR hoan tat vs timeout (Hazard 3 trong AUDIT-REPORT),
 * notification cu danh thuc som, tran pdMS_TO_TICKS.
 * ------------------------------------------------------------------------- */
static int it_case(int rtos, uint32_t stale, uint32_t timeout_ms, int never,
                   uint64_t delay_us, HAL_StatusTypeDef kind)
{
    sim_reset(23U, 3000U);
    for (int i = 0; i < 256; ++i) sim.mem[i] = (uint8_t)rnd(256);
    sim.rtos = rtos;
    sim.notify = stale;
    sim.it_never = never;
    sim.it_delay_us = delay_us;
    sim.it_kind = kind;
    uint8_t buf[8] = {0};
    const uint64_t t0 = sim.now_us;
    sim.deadline_us = t0 + (uint64_t)timeout_ms * 1000U;

    HAL_StatusTypeDef r = Demo_MemRead_IT_Wait(0x20U, buf, 8U, timeout_ms);
    const uint64_t took = sim.now_us - t0;

    const int done_early = !never && delay_us + 1000U < ((uint64_t)timeout_ms - 1U) * 1000U;
    const int done_late = never || delay_us > ((uint64_t)timeout_ms + 1U) * 1000U;
    if (done_early) CHECK(r == kind, "it: rtos=%d stale=%u timeout=%u delay=%lluus -> %d, mong %d",
                          rtos, stale, timeout_ms, (unsigned long long)delay_us, r, kind);
    if (done_late) CHECK(r == HAL_TIMEOUT, "it: rtos=%d timeout=%u never=%d -> %d, mong TIMEOUT",
                         rtos, timeout_ms, never, r);
    if (r == HAL_TIMEOUT) {
        CHECK(sim.reinit == 1U, "it: TIMEOUT nhung reinit=%u", sim.reinit);
        CHECK(took + 1000U >= (uint64_t)timeout_ms * 1000U,
              "it: bao TIMEOUT som (%lluus < %ums)", (unsigned long long)took, timeout_ms);
    } else {
        CHECK(sim.reinit == 0U, "it: ket qua %d nhung van reinit", r);
    }
    if (r == HAL_OK) CHECK(memcmp(buf, &sim.mem[0x20], 8) == 0, "it: OK nhung du lieu sai");
#ifndef BUILD_ORIGINAL
    if (r == HAL_TIMEOUT) {
        CHECK(sim.od_inits == 1U, "it: TIMEOUT nhung od_inits=%u (mong 1: giai phong bus)", sim.od_inits);
    } else {
        CHECK(sim.od_inits == 0U, "it: ket qua %d nhung van giai phong bus (od_inits=%u)", r, sim.od_inits);
    }
    CHECK(sim.pp_violation == 0U, "it: cau hinh push-pull tren PB8/PB9");
#endif
    CHECK(sim.null_notify == 0U, "it: ISR notify task NULL");
    if (rtos) CHECK(sim.zero_tick_waits == 0U, "it: timeout=%u: task quay vong (ulTaskNotifyTake 0 tick)", timeout_ms);
#ifndef BUILD_ORIGINAL
    if (rtos) CHECK(sim.notify == 0U, "it: ro ri notification (%u) sau khi tra ve", sim.notify);
#endif

    /* Callback den tre sau khi ham da tra ve: khong duoc danh thuc ai. */
    uint32_t gives = sim.notify_gives;
    myI2C_MemRxCpltCallback(&hi2c1);
    myI2C_ErrorCallback(&hi2c1);
    CHECK(sim.notify_gives == gives, "it: callback tre van notify task");

    /* Lan doc ke tiep binh thuong phai OK (khong ro ri trang thai). */
    sim.it_pending = 0; sim.it_started = 0; sim.it_never = 0;
    sim.it_delay_us = 400U; sim.it_kind = HAL_OK; sim.reinit = 0U;
    sim.deadline_us = sim.now_us + 20000U;
    r = Demo_MemRead_IT_Wait(0x20U, buf, 8U, 20U);
    CHECK(r == HAL_OK, "it: lan doc sau bi anh huong (%d)", r);
    return 1;
}

static void prop_it_wait(void)
{
    int n = 0;
    for (int i = 0; i < 20000; ++i) {
        uint32_t timeout = 1U + rnd(50U);
        int never = rnd(5U) == 0U;
        uint64_t delay = rnd((timeout + 5U) * 1000U);
        if (!it_case((int)rnd(2U), rnd(3U), timeout, never, delay, rnd(4U) ? HAL_OK : HAL_ERROR)) return;
        ++n;
    }
#ifndef BUILD_ORIGINAL
    /* Kiem tra tham so bien & nhanh tra ve som (timeout=0, addr>=256, HAL_BUSY). */
    uint8_t b = 0U;
    sim_reset(90U, 3000U); sim.rtos = 1;
    if (Demo_MemRead_IT_Wait(0x20U, &b, 1U, 0U) != HAL_ERROR ||
        Demo_MemRead_IT_Wait(256U, &b, 1U, 10U) != HAL_ERROR) {
        ++failures; printf("  FAIL P1 khong chan tham so sai (timeout=0 hoac addr>=256)\n"); return;
    }
    /* P1c: buf NULL, len 0, vung doc vuot 256 byte phai bi chan truoc khi phat xung. */
    uint8_t buf9[9] = {0};
    if (Demo_MemRead_IT_Wait(0x20U, NULL, 1U, 10U) != HAL_ERROR || sim.it_started != 0 ||
        Demo_MemRead_IT_Wait(0x20U, &b, 0U, 10U) != HAL_ERROR || sim.it_started != 0 ||
        Demo_MemRead_IT_Wait(0xF8U, buf9, 9U, 10U) != HAL_ERROR || sim.it_started != 0) {
        ++failures; printf("  FAIL P1c khong chan buf NULL, len 0 hoac vung doc vuot 256 byte\n"); return;
    }
    /* Ca hop le o bien: 0xF7 + 9 = 256 byte, phai doc duoc. */
    sim_reset(90U, 3000U); sim.rtos = 1;
    sim.it_delay_us = 400U; sim.deadline_us = sim.now_us + 10000U;
    if (Demo_MemRead_IT_Wait(0xF7U, buf9, 9U, 10U) != HAL_OK) {
        ++failures; printf("  FAIL P1c ca bien hop le (0xF7, 9 byte) bi tu choi\n"); return;
    }
    /* P1d: ISR goi 2 callback lien tiep (Rx xong roi Error, hoac nguoc lai): chi ket qua DAU TIEN
     * duoc ghi nhan va chi notify 1 lan. */
    for (int k = 0; k < 2; ++k) {
        const HAL_StatusTypeDef kind = k ? HAL_ERROR : HAL_OK;
        sim_reset(23U, 3000U); sim.rtos = 1;
        sim.it_delay_us = 400U; sim.it_kind = kind; sim.it_double = 1;
        sim.deadline_us = sim.now_us + 10000U;
        HAL_StatusTypeDef rr = Demo_MemRead_IT_Wait(0x20U, &b, 1U, 10U);
        if (rr != kind || sim.notify_gives != 1U) {
            ++failures; printf("  FAIL P1d callback kep: ket qua %d (mong %d), notify_gives=%u (mong 1)\n",
                               rr, kind, sim.notify_gives); return;
        }
    }
    /* P1e: ISR hoan tat NGAY trong luc doc tick dau vao (truoc khi vao ulTaskNotifyTake):
     * notification da giao phai bi don, khong de lai cho lan sau. */
    for (uint64_t d = 0U; d <= 3U; ++d) {
        sim_reset(23U, 3000U); sim.rtos = 1;
        sim.it_delay_us = d; sim.deadline_us = sim.now_us + 10000U;
        HAL_StatusTypeDef rr = Demo_MemRead_IT_Wait(0x20U, &b, 1U, 10U);
        if (rr != HAL_OK || sim.notify != 0U) {
            ++failures; printf("  FAIL P1e ISR den som (delay=%lluus): ket qua %d, ro ri notification %u\n",
                               (unsigned long long)d, rr, sim.notify); return;
        }
    }
    sim.it_pending = 1; sim.it_never = 1;
    if (Demo_MemRead_IT_Wait(0x20U, &b, 1U, 10U) != HAL_BUSY) {
        ++failures; printf("  FAIL P1 khong tra ve HAL_BUSY khi bus dang ban\n"); return;
    }
#endif
    printf("PASS P1 IT_Wait dung voi %d kich ban ngau nhien\n", n);
}

/* P1b: timeout dai (gioi han cua pdMS_TO_TICKS 32 bit). Tim phan vi du nho nhat. */
static void prop_it_long_timeout(void)
{
    uint32_t first_spin = 0U, first_premature = 0U;
    for (uint32_t t = 4294000U; t < 4296000U && (first_spin == 0U || first_premature == 0U); ++t) {
        sim_reset(23U, 3000U);
        sim.rtos = 1; sim.it_delay_us = 3000U;
        sim.deadline_us = sim.now_us + (uint64_t)t * 1000U;
        uint8_t b;
        (void)Demo_MemRead_IT_Wait(0x20U, &b, 1U, t);
        if (sim.zero_tick_waits && !first_spin) first_spin = t;
        if (sim.premature_waits && !first_premature) first_premature = t;
    }
    if (first_spin || first_premature) {
        ++failures;
        printf("  FAIL P1b timeout dai: quay vong tu timeout=%u ms, ngu ngan hon han tu %u ms\n",
               first_spin, first_premature);
    } else {
        printf("PASS P1b timeout 4 294 000..4 296 000 ms: luon ngu dung thoi gian con lai\n");
    }
}

#ifndef BUILD_ORIGINAL
/* ---------------------------------------------------------------------------
 * P2 Demo_EepromWrite: ghi dung moi (dia chi, do dai), khong cham byte khac,
 * khong ghi luc EEPROM ban, so lan ghi = so page toi thieu. Bug lien quan: ghi
 * 16 byte vuot page bi quay vong ghi de (FAQ bao cao 7.3).
 * ------------------------------------------------------------------------- */
static int eeprom_case(uint8_t addr, uint16_t len, int null_data, uint32_t twr, uint32_t ready_err)
{
    sim_reset(23U, twr);
    sim.ready_err = ready_err;
    uint8_t before[256], data[300];
    for (int i = 0; i < 256; ++i) sim.mem[i] = before[i] = (uint8_t)rnd(256);
    for (int i = 0; i < 300; ++i) data[i] = (uint8_t)rnd(256);
    HAL_StatusTypeDef r = Demo_EepromWrite(addr, null_data ? NULL : data, len);
    const int valid = !null_data && len > 0U && (uint32_t)addr + len <= 256U;
    if (!valid) {
        CHECK(r == HAL_ERROR && sim.mem_writes == 0U, "eeprom: tham so sai addr=%u len=%u -> %d", addr, len, r);
        return 1;
    }
    CHECK(r == HAL_OK, "eeprom: addr=%u len=%u tWR=%u -> %d", addr, len, twr, r);
    for (int i = 0; i < 256; ++i) {
        uint8_t want = (i >= addr && i < addr + len) ? data[i - addr] : before[i];
        CHECK(sim.mem[i] == want, "eeprom: addr=%u len=%u: o 0x%02X = %02X, mong %02X", addr, len, i, sim.mem[i], want);
    }
    uint32_t pages = (uint32_t)(addr + len - 1U) / 8U - addr / 8U + 1U;
    CHECK(sim.mem_writes == pages, "eeprom: addr=%u len=%u: %u lan ghi, toi thieu %u", addr, len, sim.mem_writes, pages);
    CHECK(sim.writes_while_busy == 0U, "eeprom: ghi luc EEPROM dang ghi noi");
    return 1;
}

static void prop_eeprom(void)
{
    int n = 0;
    for (int i = 0; i < 20000; ++i) {
        if (!eeprom_case((uint8_t)rnd(256U), (uint16_t)rnd(262U), rnd(50U) == 0U, 1000U + rnd(4001U), MYI2C_ERROR_TIMEOUT)) return;
        ++n;
    }
    printf("PASS P2 EepromWrite dung voi %d kich ban ngau nhien\n", n);

    /* Phan vi du cho cach ghi ngay tho (1 lan Mem_Write khong chia page). */
    sim_reset(23U, 3000U);
    uint8_t d[16];
    for (int i = 0; i < 16; ++i) d[i] = (uint8_t)(0xA0 + i);
    (void)myI2C_Mem_Write(&hi2c1, 0xA0U, 0x20U, I2C_MEMADD_SIZE_8BIT, d, 16U, 20U);
    printf("INFO P2 ghi ngay tho 16 byte tu 0x20: o 0x20 = %02X (mong A0) -> byte 0x28..0x2F ghi de len page 0x20\n",
           sim.mem[0x20]);
}

/* P2b: ket qua ghi khong phu thuoc ma loi NACK cua IsDeviceReady (AF hoac TIMEOUT). */
static void prop_eeprom_nack_codes(void)
{
    const uint32_t codes[2] = { MYI2C_ERROR_AF, MYI2C_ERROR_TIMEOUT };
    int n = 0;
    for (int c = 0; c < 2; ++c) {
        for (int i = 0; i < 5000; ++i) {
            if (!eeprom_case((uint8_t)rnd(256U), (uint16_t)rnd(262U), rnd(50U) == 0U,
                             1000U + rnd(4001U), codes[c])) return;
            ++n;
        }
    }
    printf("PASS P2b EepromWrite khong phu thuoc ma NACK (AF/TIMEOUT), %d kich ban\n", n);
}

/* P2c: loi bus that (BERR) -> dung ngay, khong hoi lai. */
static int bus_fault_case(void)
{
    sim_reset(23U, 3000U);
    sim.fault_after_writes = 1U;   /* Mem_Write dau tien xong -> bat bus_fault */
    uint8_t d[8];
    for (int i = 0; i < 8; ++i) d[i] = (uint8_t)(0x10 + i);
    HAL_StatusTypeDef r = Demo_EepromWrite(0x20U, d, 8U);
    CHECK(r == HAL_ERROR, "P2c: loi bus phai tra HAL_ERROR, nhan %d", r);
    CHECK(sim.ready_calls == 1U, "P2c: IsDeviceReady bi goi %u lan, mong 1", sim.ready_calls);
    CHECK(sim.mem_writes == 1U, "P2c: mem_writes = %u, mong 1", sim.mem_writes);
    printf("PASS P2c loi bus (BERR) -> dung ngay: r=%d, ready_calls=%u, mem_writes=%u\n",
           r, sim.ready_calls, sim.mem_writes);
    return 1;
}

static void prop_eeprom_bus_fault(void) { (void)bus_fault_case(); }

/* ---------------------------------------------------------------------------
 * P4 Demo_BusRecover: slave giu SDA=0 (reset giua byte) -> phat toi da 9 xung
 * SCL (dung som khi SDA=1) roi STOP; chi dung open-drain; khong treo khi SCL bi
 * giu thap hoac SDA chap vinh vien.
 * ------------------------------------------------------------------------- */
static int bus_recover_case(uint8_t k)
{
    sim_reset(90U, 3000U);
    sim.stuck_pulses = k;
    HAL_StatusTypeDef r = Demo_BusRecover();
    CHECK(r == HAL_OK, "P4: stuck=%u -> %d, mong HAL_OK", k, r);
    CHECK(sim.scl_pulses == k, "P4: stuck=%u: %u xung SCL, mong %u", k, sim.scl_pulses, k);
    CHECK(sim.stop_seen == 1U, "P4: stuck=%u: stop_seen=%u, mong 1", k, sim.stop_seen);
    CHECK(sim.pp_violation == 0U, "P4: stuck=%u: cau hinh push-pull tren PB8/PB9", k);
    CHECK(sim.od_inits == 1U, "P4: stuck=%u: od_inits=%u, mong 1", k, sim.od_inits);
    CHECK(HAL_GPIO_ReadPin(GPIOB, DEMO_BUS_SDA_PIN) == GPIO_PIN_SET &&
          HAL_GPIO_ReadPin(GPIOB, DEMO_BUS_SCL_PIN) == GPIO_PIN_SET,
          "P4: stuck=%u: bus chua ve SCL=SDA=1", k);
    return 1;
}

static int bus_recover_fault_cases(void)
{
    sim_reset(90U, 3000U);
    sim.stuck_pulses = 0xFFU;   /* SDA chap vinh vien */
    HAL_StatusTypeDef r = Demo_BusRecover();
    CHECK(r == HAL_ERROR, "P4 p4_bus_short: -> %d, mong HAL_ERROR", r);
    CHECK(sim.scl_pulses == 9U * DEMO_BUS_RECOVER_ROUNDS, "P4 p4_bus_short: %u xung SCL, mong %u",
          sim.scl_pulses, 9U * DEMO_BUS_RECOVER_ROUNDS);
    CHECK(sim.pp_violation == 0U, "P4 p4_bus_short: cau hinh push-pull");

    sim_reset(90U, 3000U);
    sim.scl_stuck = 1;          /* SCL bi giu thap: phai tra ve, khong treo */
    sim.stuck_pulses = 3U;
    r = Demo_BusRecover();
    CHECK(r == HAL_ERROR, "P4 p4_scl_stuck: -> %d, mong HAL_ERROR", r);
    CHECK(sim.pp_violation == 0U, "P4 p4_scl_stuck: cau hinh push-pull");

    sim_reset(90U, 3000U);
    sim.scl_stuck = 1;          /* SCL ket, SDA = 1: khong xung nao, STOP xong thay SCL = 0 */
    r = Demo_BusRecover();
    CHECK(r == HAL_ERROR, "P4 p4_scl_stuck_sda_hi: -> %d, mong HAL_ERROR", r);
    CHECK(sim.pp_violation == 0U, "P4 p4_scl_stuck_sda_hi: cau hinh push-pull");
    return 1;
}

/* P4b: MCU bi reset luc EEPROM dang GUI byte (slave-transmitter): slave keo SDA = 0
 * moi khi bit hien tai = 0 va chuyen bit o canh xuong SCL - ke ca canh xuong dau tien
 * cua chuoi STOP. Mot vong "xung + STOP" co the dung dung luc slave lai xuat bit 0
 * -> STOP hong; Demo_BusRecover phai lap lai vong cho den khi bus ve SCL = SDA = 1.
 * Duyet moi gia tri byte (256) x moi vi tri bit con lai (1..8). */
static int bus_recover_slave_tx_case(uint8_t byte, uint8_t bits_left)
{
    sim_reset(90U, 3000U);
    sim.slave_tx_byte = byte;
    sim.slave_tx_bits_left = bits_left;
    HAL_StatusTypeDef r = Demo_BusRecover();
    CHECK(r == HAL_OK, "P4b: byte=0x%02X bit con=%u -> %d, mong HAL_OK", byte, bits_left, r);
    CHECK(HAL_GPIO_ReadPin(GPIOB, DEMO_BUS_SDA_PIN) == GPIO_PIN_SET &&
          HAL_GPIO_ReadPin(GPIOB, DEMO_BUS_SCL_PIN) == GPIO_PIN_SET,
          "P4b: byte=0x%02X bit con=%u: bus chua ve SCL=SDA=1", byte, bits_left);
    CHECK(sim.stop_seen >= 1U, "P4b: byte=0x%02X bit con=%u: khong co STOP", byte, bits_left);
    CHECK(sim.pp_violation == 0U, "P4b: byte=0x%02X bit con=%u: cau hinh push-pull", byte, bits_left);
    return 1;
}

static void prop_bus_recover_slave_tx(void)
{
    uint32_t bad = 0U;
    for (uint32_t b = 0U; b < 256U; ++b) {
        for (uint8_t k = 1U; k <= 8U; ++k) {
            if (!bus_recover_slave_tx_case((uint8_t)b, k)) {
                if (++bad >= 5U) {
                    printf("  ... (dung sau 5 phan vi du)\n");
                    return;
                }
            }
        }
    }
    if (bad == 0U) {
        printf("PASS P4b BusRecover slave-transmitter: 256 byte x 8 vi tri bit -> HAL_OK, SCL=SDA=1, co STOP\n");
    }
}

static void prop_bus_recover(void)
{
    for (uint8_t k = 0U; k <= 9U; ++k) {
        if (!bus_recover_case(k)) return;
    }
    if (!bus_recover_fault_cases()) return;
    printf("PASS P4 BusRecover: SDA giu 0..9 xung -> dung so xung + 1 STOP; chap -> 9 xung x %u vong + HAL_ERROR; SCL ket -> HAL_ERROR\n",
           DEMO_BUS_RECOVER_ROUNDS);
}
#endif

/* ---------------------------------------------------------------------------
 * P3 Demo_RunBareMetal tren EEPROM ao: pass = 1; do thoi gian pha Bare-Metal.
 * ------------------------------------------------------------------------- */
static void prop_baremetal(void)
{
    const uint32_t speeds[2][2] = {{100U, 90U}, {400U, 23U}};
    for (int s = 0; s < 2; ++s) {
        uint64_t worst = 0U;
        for (uint32_t twr = 1000U; twr <= 5000U; twr += 500U) {
            sim_reset(speeds[s][1], twr);
            HAL_StatusTypeDef r = Demo_RunBareMetal();
            if (!(r == HAL_OK && myI2C_demo.pass == 1U)) {
                ++failures;
                printf("  FAIL P3 Bare-Metal tWR=%uus: r=%d pass=%u\n", twr, r, myI2C_demo.pass);
                return;
            }
            if (sim.now_us > worst) worst = sim.now_us;
        }
        printf("PASS P3 Bare-Metal pass=1 (tWR 1..5 ms), bus %u kHz: thoi gian xau nhat %.2f ms\n",
               speeds[s][0], (double)worst / 1000.0);
    }
}

int main(void)
{
    printf("== Property test, ban %s ==\n", NAME);
    prop_it_wait();
    prop_it_long_timeout();
#ifndef BUILD_ORIGINAL
    prop_eeprom();
    prop_eeprom_nack_codes();
    prop_eeprom_bus_fault();
    prop_bus_recover();
    prop_bus_recover_slave_tx();
#endif
    prop_baremetal();
    printf("== %s: %d tinh chat sai ==\n", NAME, failures);
    return failures ? 1 : 0;
}
