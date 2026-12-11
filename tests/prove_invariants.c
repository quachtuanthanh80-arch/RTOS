/* Chung minh bat bien bang vet can toan bo mien gia tri (mien huu han -> vet can = chung minh),
 * hoac tim phan vi du. Moi muc in "PROVED", "CONDITIONAL", "COUNTEREXAMPLE" hoac "FAIL".
 *  I1 Demo_EepromChunk          : vet can 32 896 cap (addr, len)
 *  I2 Demo_MsToTicks            : vet can 2^32 gia tri ms; so sanh pdMS_TO_TICKS
 *  I3 TIMINGR 100/400 kHz       : kiem truc tiep macro DEMO_I2C_TIMING_100/400 theo UM10204
 *  I4 Phan tich thoi gian dap ung (RTA) kich ban A/B va C/D (khong loi bus)
 *  I5 Minh hoa mo hinh lap lich uu tien (C: Binary, D: Mutex + Polling) */
#include "sim.h"
#include "myI2C_demo.h"
#include <stdio.h>

static int bad;
#define RESULT(ok, ...) do { printf((ok) ? "PROVED " : "FAIL   "); printf(__VA_ARGS__); printf("\n"); if (!(ok)) ++bad; } while (0)

/* ------------------------------------------------------------------ I1 */
static void i1_chunk(void)
{
    unsigned cases = 0;
    for (unsigned a = 0; a < 256; ++a) {
        for (unsigned len = 1; a + len <= 256; ++len, ++cases) {
            unsigned addr = a, left = len, calls = 0;
            while (left) {
                unsigned n = Demo_EepromChunk((uint8_t)addr, (uint16_t)left);
                /* (a) tien trien, (b) khong vuot page, (c) chi dung som khi cham bien page */
                if (n < 1 || n > left || addr % 8 + n > 8 || (n != left && (addr + n) % 8 != 0)) {
                    RESULT(0, "I1 chunk(addr=%u, len=%u) = %u", addr, left, n);
                    return;
                }
                addr += n; left -= n; ++calls;
            }
            unsigned pages = (a + len - 1) / 8 - a / 8 + 1;
            if (calls != pages) { RESULT(0, "I1 addr=%u len=%u: %u lan ghi != %u page", a, len, calls, pages); return; }
        }
    }
    RESULT(1, "I1 Demo_EepromChunk: %u truong hop, moi lan ghi nam trong 1 page, so lan ghi = so page (toi thieu), luon ket thuc", cases);
}

/* ------------------------------------------------------------------ I2 */
static void i2_ticks(void)
{
    uint32_t first_bad_pdms = 0; int found = 0;
    TickType_t prev = 0;
    for (uint64_t m = 0; m <= 0xFFFFFFFFULL; ++m) {
        const uint32_t ms = (uint32_t)m;
        const TickType_t t = Demo_MsToTicks(ms);
        const uint32_t want = ms < portMAX_DELAY - 1U ? ms : portMAX_DELAY - 1U;
        if (t < want || t >= portMAX_DELAY || t < prev) {
            RESULT(0, "I2 Demo_MsToTicks(%u) = %u", ms, t);
            return;
        }
        prev = t;
        if (!found && pdMS_TO_TICKS(ms) < ms) { found = 1; first_bad_pdms = ms; }
    }
    RESULT(1, "I2 Demo_MsToTicks: voi moi ms trong [0, 2^32): ticks >= min(ms, portMAX_DELAY-1), tang dan, < portMAX_DELAY (khong bao gio cho vo han)");
    printf("COUNTEREXAMPLE I2 pdMS_TO_TICKS(%u) = %u < %u (tran 32 bit) -> code goc ngu ngan/quay vong\n",
           first_bad_pdms, pdMS_TO_TICKS(first_bad_pdms), first_bad_pdms);
}

/* ------------------------------------------------------------------ I3 */
typedef struct { const char *name; uint32_t timingr; double tlow_min, thigh_min, f_max, tsu_dat, thd_dat_max; } Mode;

static void i3_timing(void)
{
    const double ti2c = 1.0 / 16e6;                 /* I2CCLK = PCLK = 16 MHz */
    const double taf_min = 50e-9, taf_max = 260e-9; /* loc tuong tu (datasheet STM32G0B1) */
    const Mode modes[2] = {
        {"100 kHz", DEMO_I2C_TIMING_100, 4.7e-6, 4.0e-6, 100e3, 250e-9, 3.45e-6},
        {"400 kHz", DEMO_I2C_TIMING_400, 1.3e-6, 0.6e-6, 400e3, 100e-9, 0.9e-6},
    };
    for (int i = 0; i < 2; ++i) {
        const Mode *m = &modes[i];
        const double tp = ((m->timingr >> 28) + 1) * ti2c;
        const double scldel = (((m->timingr >> 20) & 0xF) + 1) * tp;
        const double sdadel = ((m->timingr >> 16) & 0xF) * tp;
        const double sclh = (((m->timingr >> 8) & 0xFF) + 1) * tp;
        const double scll = ((m->timingr & 0xFF) + 1) * tp;
        /* RM0444: tSYNC = tAF + (2..3) x tI2CCLK (bo qua do doc suon). */
        const double sync_min = taf_min + 2 * ti2c;
        const int nominal_low_ok = scll >= m->tlow_min;
        const int nominal_high_ok = sclh >= m->thigh_min;
        const int real_ok = scll + sync_min >= m->tlow_min && sclh + sync_min >= m->thigh_min &&
                            scldel >= m->tsu_dat && sdadel + ti2c + taf_max <= m->thd_dat_max;
        const double t_min = scll + sclh + 2 * sync_min;          /* chu ky ngan nhat */
        const double need_edges = 1.0 / m->f_max - t_min;          /* tr + tf toi thieu */
        const char *tag = !real_ok ? "FAIL   " : (nominal_low_ok && nominal_high_ok && need_edges <= 0 ? "PROVED " : "COND   ");
        printf("%s I3 %s TIMINGR=0x%08lX: tLOW=%.3f us, tHIGH=%.3f us, tSU;DAT=%.0f ns, f_SCL <= %.1f kHz (tr=tf=0)\n",
               tag, m->name, (unsigned long)m->timingr, scll * 1e6, sclh * 1e6,
               scldel * 1e9, 1e-3 / t_min);
        if (!real_ok) ++bad;
        if (!nominal_low_ok || !nominal_high_ok)
            printf("COUNTEREXAMPLE I3 %s: gia tri thanh ghi tLOW=%.3f us (min %.1f), tHIGH=%.3f us (min %.1f); dat chuan chi nho tSYNC >= %.0f ns\n",
                   m->name, scll * 1e6, m->tlow_min * 1e6, sclh * 1e6, m->thigh_min * 1e6, sync_min * 1e9);
        if (need_edges > 0)
            printf("COUNTEREXAMPLE I3 %s: neu tr+tf < %.0f ns (bus ngan, pull-up manh) thi f_SCL > %.0f kHz\n",
                   m->name, need_edges * 1e9, m->f_max / 1e3);
    }
}

/* ------------------------------------------------------------------ I4 */
/* Thoi gian 1 lan Mem_Read n byte: S + [addr+W] + word + Sr + [addr+R] + n data + P = (3 + n) x 9 bit. */
static double read_ms(unsigned n, double khz) { return (3.0 + n) * 9.0 / khz + 0.05; /* +50 us phan mem */ }

static void i4_rta(void)
{
    const double khz[2] = {100.0, 400.0};
    for (int i = 0; i < 2; ++i) {
        const double ca = read_ms(8, khz[i]), cb = read_ms(9, khz[i]), c1 = read_ms(1, khz[i]);
        /* A/B: I2C_A, I2C_B cung prio 1, khoa Mutex, khong bi task khac chen (Task_Load prio 0).
         * Xau nhat: vua phat hanh thi task kia giu khoa -> R = C_minh + C_kia (+1 tick do do). */
        const double ra = ca + cb + 1.0, rb = cb + ca + 1.0;
        RESULT(ra <= 20.0 && rb <= 50.0, "I4 A/B @%.0f kHz: R(I2C_A) <= %.2f ms <= 20, R(I2C_B) <= %.2f ms <= 50 -> khong bao gio tre han",
               khz[i], ra, rb);
        /* D (Mutex + PI): Task_High bi chan toi da 1 doan gang cua Task_Low. */
        const double rd = c1 + c1 + 1.0;
        RESULT(rd <= 5.0, "I4 D @%.0f kHz: R(Task_High) <= C_low + C_high + 1 tick = %.2f ms <= 5", khz[i], rd);
        /* C (Binary): med_task dung HAL_GetTick() < 15 -> dot 14..15 ms tuy pha tick. */
        const double rc_min = c1 + 14.0 + c1;
        printf("COUNTEREXAMPLE I4 C @%.0f kHz: R(Task_High) >= %.2f ms > 5 ms -> tre han MOI chu ky (bao cao do: wait=15 ms, resp=16 ms, miss=872/872)\n",
               khz[i], rc_min);
    }
}

/* ------------------------------------------------------------------ I5 */
/* Mo hinh lap lich uu tien co dinh, buoc 10 us. t=0: Task_Low (1) vua giu khoa va
 * danh thuc Task_High (3) cung nmed task Med (2) dot CPU burn us. Tra ve thoi gian
 * Task_High cho khoa. */
static unsigned simulate(int mutex, unsigned cs_us, unsigned burn_us, unsigned nmed)
{
    enum { STEP = 10 };
    unsigned low_left = cs_us, med_left[4] = {0};
    for (unsigned i = 0; i < nmed; ++i) med_left[i] = burn_us;
    for (unsigned t = 0;; t += STEP) {
        if (low_left == 0) return t;                     /* Low nha khoa -> High lay ngay (prio 3) */
        /* High dang bi chan. Uu tien hieu dung cua Low: 3 neu Mutex (ke thua), 1 neu Binary. */
        const unsigned low_prio = mutex ? 3U : 1U;
        int med = -1;
        for (unsigned i = 0; i < nmed; ++i) if (med_left[i]) { med = (int)i; break; }
        if (med >= 0 && 2U > low_prio) {
            med_left[med] = med_left[med] > STEP ? med_left[med] - STEP : 0;
        } else {
            low_left = low_left > STEP ? low_left - STEP : 0;
        }
    }
}

static void i5_priority(void)
{
    unsigned cases = 0, worst_c = 0, wc_cs = 0, wc_burn = 0, wc_n = 0;
    for (unsigned cs = 10; cs <= 2000; cs += 10)
        for (unsigned burn = 0; burn <= 20000; burn += 500)
            for (unsigned n = 0; n <= 3; ++n, ++cases) {
                const unsigned wd = simulate(1, cs, burn, n);
                if (wd > cs) { RESULT(0, "I5 D: cs=%u burn=%u n=%u: High cho %u us > cs", cs, burn, n, wd); return; }
                const unsigned wc = simulate(0, cs, burn, n);
                if (wc > worst_c) { worst_c = wc; wc_cs = cs; wc_burn = burn; wc_n = n; }
            }
    printf("MODEL  I5 D (Mutex + Polling, mo hinh): %u to hop (cs 10..2000 us, burn 0..20 ms, 0..3 task Med): Task_High cho <= 1 doan gang cua Low (gia dinh C/D dung Polling, khong loi bus)\n", cases);
    printf("COUNTEREXAMPLE I5 C (Binary): cs=%u us, %u task Med x %u us -> Task_High cho %u us (= cs + tong thoi gian Med, khong co can tren)\n",
           wc_cs, wc_n, wc_burn, worst_c);
}

int main(void)
{
    printf("== Chung minh bat bien / tim phan vi du ==\n");
    i1_chunk();
    i3_timing();
    i4_rta();
    i5_priority();
    i2_ticks();   /* lau nhat (~vai giay) */
    printf("== %d bat bien sai ==\n", bad);
    return bad ? 1 : 0;
}
