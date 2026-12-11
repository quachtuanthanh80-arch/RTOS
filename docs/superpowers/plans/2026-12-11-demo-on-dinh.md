# Demo myI2C v3 ổn định — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Demo trên NUCLEO-G0B1RE + AT24C02 khởi động ổn định: ghi EEPROM không phụ thuộc mã lỗi
NACK, tự gỡ bus I2C kẹt, chặn tham số sai, và có bằng chứng test/mutation trên PC.

**Architecture:** Mọi thay đổi code sản phẩm nằm trong `Core/Inc/myI2C_demo.h`,
`Core/Src/myI2C_demo.c` và đoạn `USER CODE 2` của `Core/Src/main_user_code.c.txt`. Gỡ bus dùng API
GPIO của HAL (`HAL_GPIO_Init/WritePin/ReadPin`) để mock được trên PC. Test PC chạy bằng Zig với mock
trong `tests/`; biên dịch chéo bằng `arm-none-eabi-gcc -Werror` với stub trong `verification/`.

**Tech Stack:** C11, STM32 HAL (G0), FreeRTOS, Zig cc (test PC), arm-none-eabi-gcc 14.2, Python 3.

**Spec:** [docs/superpowers/specs/2026-12-11-demo-on-dinh-design.md](../specs/2026-12-11-demo-on-dinh-design.md)

## Global Constraints

- Không sửa thư viện `myI2C.c/.h` thật (ST HAL I2C V1.6.3 đổi tên).
- Chân bus: PB8 = SCL, PB9 = SDA (theo `stm32g0xx_hal_msp_user_code.c.txt`).
- Gỡ bus chỉ dùng `GPIO_MODE_OUTPUT_OD`, `GPIO_NOPULL`. **Không bao giờ** dùng push-pull trên PB8/PB9.
- Gỡ bus: tối đa 9 xung SCL, dừng sớm khi SDA = 1, rồi phát STOP. Nửa chu kỳ ≥ 5 µs.
- Không chạy gỡ bus khi I2C1 còn giữ chân (phải `myI2C_DeInit` trước, hoặc trước `MyI2C1_Init`).
- Không thêm watchdog, không đổi `.ioc`, không đổi tốc độ bus hay đường chạy bình thường của kịch bản A–D.
- Mã lỗi (giá trị ST HAL): `BERR 0x01`, `ARLO 0x02`, `AF 0x04`, `OVR 0x08`, `TIMEOUT 0x20`, `INVALID_PARAM 0x200`.
- Không phải git repo: bước "Commit" được thay bằng chạy lại toàn bộ test. Baseline lưu ở Task 0.
- Lệnh xác nhận cuối: `python tests\run_tests.py` → `KET QUA: TAT CA DUNG KY VONG`;
  `python verification\verify_build.py` → `KET QUA: TAT CA PASS`.

## Review Focus

1. **SDA chập đất / thiếu pull-up vĩnh viễn:** `Demo_BusRecover` phải dừng sau đúng 9 xung và trả `HAL_ERROR`, không lặp vô hạn → test `p4_bus_short` (Task 3).
2. **SCL bị giữ thấp (clock stretching kẹt):** xung SCL không lên được → không được treo; trả `HAL_ERROR` → test `p4_scl_stuck` (Task 3).
3. **EEPROM bận + mã NACK là `TIMEOUT`** (hành vi ST nhiều khả năng nhất) → test P2b (Task 1).
4. **Timeout đọc ngắt khi slave đang giữ SDA:** sau timeout phải gỡ bus đúng 1 lần, lần đọc kế tiếp OK → kiểm tra trong `it_case` (Task 3).
5. **Bare-metal FAIL lần đầu do bus kẹt lúc khởi động:** chỉ kiểm được trên mạch (main không chạy trên PC) → bước kiểm trên mạch ở Task 6.

---

### Task 0: Lưu baseline

**Files:** Create: `build/baseline-2026-12-11/` (bản sao `Core/`, `tests/`, `verification/`, `README.md`)

- [ ] **Step 1:** Sao chép `Core`, `tests`, `verification`, `README.md` vào `build/baseline-2026-12-11/`.
- [ ] **Step 2:** Chạy `python tests\run_tests.py` và `python verification\verify_build.py`. Kỳ vọng: cả hai PASS (trạng thái hiện tại).

---

### Task 1: `wait_write_done` không phụ thuộc mã NACK

**Files:**
- Modify: `Core/Inc/myI2C_demo.h` (thêm macro sau `DEMO_EEPROM_TWR_MS`)
- Modify: `Core/Src/myI2C_demo.c:204-221` (`wait_write_done`)
- Modify: `tests/mock/myI2C.h`, `verification/stub/myI2C.h` (thêm mã lỗi)
- Modify: `tests/sim.h`, `tests/sim.c:150-158` (`myI2C_IsDeviceReady`)
- Test: `tests/test_properties.c`

**Interfaces:**
- Produces: `#define DEMO_I2C_BUS_FAULT (MYI2C_ERROR_BERR | MYI2C_ERROR_ARLO | MYI2C_ERROR_OVR)` trong `myI2C_demo.h`.
- Produces (mock): `Sim.ready_err` (`uint32_t`, mã lỗi gán khi `IsDeviceReady` bị NACK, `sim_reset` đặt = `MYI2C_ERROR_TIMEOUT`); `Sim.bus_fault` (`int`, khác 0 → `IsDeviceReady` trả `HAL_ERROR` với `ErrorCode = MYI2C_ERROR_BERR`); `Sim.ready_calls` (`uint32_t`, đếm lời gọi `IsDeviceReady`).
- Produces (mock/stub headers): `MYI2C_ERROR_BERR 0x01U`, `MYI2C_ERROR_ARLO 0x02U`, `MYI2C_ERROR_OVR 0x08U`, `MYI2C_ERROR_TIMEOUT 0x20U`.

- [ ] **Step 1: Thêm mã lỗi vào mock/stub và các trường `Sim`.** Trong `sim.c`, nhánh NACK của `myI2C_IsDeviceReady` gán `h->ErrorCode = sim.ready_err` (thay vì gọi `nack()`); `bus_fault` trả `HAL_ERROR` + `BERR` ngay ở lần thử đầu; mỗi lời gọi tăng `ready_calls`. `Master_Transmit`/`Mem_*` giữ nguyên `AF`.
- [ ] **Step 2: Viết test thất bại.** Trong `test_properties.c`, thêm tham số `uint32_t ready_err` cho `eeprom_case` (gán `sim.ready_err` sau `sim_reset`), rồi:

```c
/* P2b: ket qua ghi khong phu thuoc ma loi NACK cua IsDeviceReady */
static void prop_eeprom_nack_codes(void);   /* chay 5000 ca ngau nhien x {MYI2C_ERROR_AF, MYI2C_ERROR_TIMEOUT},
                                               cung assertion nhu P2; in "PASS P2b ..." */
/* P2c: loi bus that -> dung ngay */
static void prop_eeprom_bus_fault(void);
/*   sim_reset(23U, 3000U); dat sim.bus_fault = 1 NGAY SAU lan Mem_Write dau tien
 *   (bat bang cach goi Demo_EepromWrite(0x20, d, 8)); ky vong:
 *   r == HAL_ERROR, sim.ready_calls == 1U, sim.mem_writes == 1U */
```
  Để đặt `bus_fault` sau lần ghi đầu, thêm `Sim.fault_after_writes` (`uint32_t`, 0 = tắt): `Mem_Write` thành công thứ N thì bật `bus_fault`.
  P2 cũ giữ nguyên nhưng giờ chạy với `ready_err = TIMEOUT` mặc định.
- [ ] **Step 3: Chạy và xác nhận FAIL.** `python tests\run_tests.py` → `test_new` FAIL ở P2 (với `TIMEOUT`, code cũ trả `HAL_ERROR` ở lần hỏi đầu). P3 cũng có thể FAIL vì cùng nguyên nhân.
- [ ] **Step 4: Sửa `wait_write_done`.** Hỏi lại khi `st == HAL_ERROR && (myI2C_GetError(&hi2c1) & DEMO_I2C_BUS_FAULT) == 0U`; mọi trường hợp khác (`HAL_BUSY`, lỗi bus) trả `st` ngay. Giữ nguyên vòng thời gian `2U * DEMO_EEPROM_TWR_MS` và `taskYIELD()`. Cập nhật chú thích trên hàm.
- [ ] **Step 5: Chạy lại.** `python tests\run_tests.py` → `TAT CA DUNG KY VONG`; có dòng `PASS P2b` và `PASS P2c`. `test_original` vẫn FAIL đúng kỳ vọng (chỉ ở P1b).

---

### Task 2: Chặn tham số sai trong `Demo_MemRead_IT_Wait`

**Files:**
- Modify: `Core/Src/myI2C_demo.c:138` và chú thích hàm trong `Core/Inc/myI2C_demo.h`
- Test: `tests/test_properties.c` (khối `#ifndef BUILD_ORIGINAL` trong `prop_it_wait`)

- [ ] **Step 1: Viết test thất bại (P1c).** Sau `sim_reset(90U, 3000U); sim.rtos = 1;`, với mỗi lời gọi kiểm tra `== HAL_ERROR` **và** `sim.it_started == 0`:
  `Demo_MemRead_IT_Wait(0x20U, NULL, 1U, 10U)`, `(0x20U, &b, 0U, 10U)`, `(0xF8U, buf9, 9U, 10U)` (0xF8 + 9 = 257 > 256).
  Thêm một ca hợp lệ ở biên: `(0xF7U, buf9, 9U, 10U)` với `sim.it_delay_us = 400U` → `HAL_OK`.
- [ ] **Step 2: Chạy → FAIL** (`it_started == 1` vì mock nhận `0xF8 + 9`).
- [ ] **Step 3: Sửa guard đầu hàm:** thêm `buf == NULL || len == 0U || (uint32_t)mem_addr + len > DEMO_EEPROM_SIZE` vào điều kiện trả `HAL_ERROR`; bỏ `mem_addr >= DEMO_EEPROM_SIZE` vì đã bị bao hàm. Cập nhật chú thích header: "HAL_ERROR neu buf NULL, len 0, timeout 0 hoac vung doc vuot 256 byte".
- [ ] **Step 4: Chạy → PASS** toàn bộ `run_tests.py`.

---

### Task 3: `Demo_BusRecover` + dùng trong nhánh timeout

**Files:**
- Modify: `Core/Inc/myI2C_demo.h` (khai báo + 2 macro), `Core/Src/myI2C_demo.c` (định nghĩa, gọi trong nhánh timeout)
- Modify: `tests/mock/main.h` (API GPIO tối thiểu), `tests/sim.h`, `tests/sim.c` (mô hình chân + AT24C02 giữ SDA)
- Test: `tests/test_properties.c` (P4 mới; thêm kiểm tra vào `it_case`)

**Interfaces:**
- Produces: `HAL_StatusTypeDef Demo_BusRecover(void);` — gọi khi I2C1 KHÔNG giữ PB8/PB9. `HAL_OK` nếu cuối cùng SCL = SDA = 1, ngược lại `HAL_ERROR`. Để chân ở chế độ OD output, nhả cả hai (mức 1); `myI2C_Init` → `MspInit` sẽ cấu hình lại AF.
- Produces: `#define DEMO_BUS_SCL_PIN GPIO_PIN_8`, `#define DEMO_BUS_SDA_PIN GPIO_PIN_9` (cổng `GPIOB`).
- Produces (mock `main.h`): `GPIO_TypeDef`, `GPIOB`, `GPIO_InitTypeDef {Pin, Mode, Pull, Speed, Alternate}`, `GPIO_PinState {GPIO_PIN_RESET, GPIO_PIN_SET}`, `GPIO_PIN_8`, `GPIO_PIN_9`, `GPIO_MODE_OUTPUT_OD`, `GPIO_MODE_OUTPUT_PP`, `GPIO_NOPULL`, `GPIO_SPEED_FREQ_LOW`, `__HAL_RCC_GPIOB_CLK_ENABLE()` (no-op), `HAL_GPIO_Init`, `HAL_GPIO_WritePin`, `HAL_GPIO_ReadPin`.
- Produces (mock `Sim`): `stuck_pulses` (số xung SCL trước khi slave nhả SDA; `0xFF` = chập vĩnh viễn), `scl_stuck` (`int`, SCL luôn đọc 0), `scl_pulses`, `stop_seen`, `pp_violation`, `od_inits` (số lần `HAL_GPIO_Init` PB8/PB9 ở chế độ OD).

- [ ] **Step 1: Mô hình chân trong `sim.c`.** Đọc chân = mức master nhả (1) AND không bị kéo xuống. SDA bị kéo xuống khi `stuck_pulses > 0`; mỗi cạnh lên SCL (0→1, master nhả, `!scl_stuck`) tăng `scl_pulses` và giảm `stuck_pulses` (trừ `0xFF`). `stop_seen++` khi SDA đi 0→1 trong lúc SCL đọc 1. `HAL_GPIO_Init` với `GPIO_MODE_OUTPUT_PP` trên PB8/PB9 → `pp_violation++`.
- [ ] **Step 2: Viết test thất bại (P4).**

```c
static void prop_bus_recover(void);
/* for k in 0..9: sim_reset(90U,3000U); sim.stuck_pulses = k;
 *   r = Demo_BusRecover();
 *   CHECK r == HAL_OK; sim.scl_pulses == k; sim.stop_seen == 1U; sim.pp_violation == 0U;
 *   HAL_GPIO_ReadPin(GPIOB, DEMO_BUS_SDA_PIN) == GPIO_PIN_SET (va SCL cung SET)
 * p4_bus_short: sim.stuck_pulses = 0xFF -> r == HAL_ERROR, sim.scl_pulses == 9U
 * p4_scl_stuck: sim.scl_stuck = 1, stuck_pulses = 3 -> r == HAL_ERROR, ham tra ve (khong treo)
 * in "PASS P4 BusRecover ..." */
```
  Thêm vào `it_case` (chỉ bản mới): `if (r == HAL_TIMEOUT) CHECK(sim.od_inits == 1U, ...)`, ngược lại `CHECK(sim.od_inits == 0U, ...)`.
- [ ] **Step 3: Chạy → FAIL** (link error / `Demo_BusRecover` chưa có). Bản ORIGINAL không gọi P4 (bọc `#ifndef BUILD_ORIGINAL`).
- [ ] **Step 4: Cài `Demo_BusRecover` trong `myI2C_demo.c`.** Trễ nửa chu kỳ bằng một hàm `static void bus_half_period(void)` với vòng `volatile` `DEMO_BUS_DELAY_LOOPS` (đặt `100U`, chú thích "≥ 5 µs ở 64 MHz, chậm hơn vẫn an toàn"). Trình tự:

```c
/* clock GPIOB; init PB8|PB9 OUTPUT_OD, NOPULL, LOW speed; nha ca hai (SET); tre
 * for (i = 0; i < 9 && SDA == 0; ++i) { SCL=0; tre; SCL=1; tre; if (SCL doc 0) return HAL_ERROR; }
 * STOP: SCL=0; tre; SDA=0; tre; SCL=1; tre; SDA=1; tre
 * return (SCL == 1 && SDA == 1) ? HAL_OK : HAL_ERROR */
```
- [ ] **Step 5: Gọi trong nhánh timeout** của `Demo_MemRead_IT_Wait`: giữa `myI2C_DeInit(&hi2c1)` và `myI2C_Init(&hi2c1)` thêm `(void)Demo_BusRecover();`; sửa chú thích "(Neu slave giu SDA=0 can phat 9 xung SCL.)" thành mô tả việc đã làm.
- [ ] **Step 6: Chạy → PASS** toàn bộ `run_tests.py`; có dòng `PASS P4`.

---

### Task 4: Khởi động có gỡ bus + chạy lại một lần; biên dịch chéo

**Files:**
- Modify: `Core/Src/main_user_code.c.txt` (khối `USER CODE BEGIN 2`)
- Modify: `verification/stub/stm32g0xx_hal.h` (API GPIO như mock ở Task 3, dùng `GPIO_TypeDef`/`GPIOB` từ CMSIS; thêm `HAL_GPIO_Init`, `HAL_GPIO_WritePin`, `HAL_GPIO_ReadPin`, `GPIO_InitTypeDef`, `GPIO_PinState`, các macro `GPIO_*`, `__HAL_RCC_GPIOB_CLK_ENABLE()`)

**Interfaces:** Consumes `Demo_BusRecover` (Task 3), `myI2C_DeInit`, `MyI2C1_Init`.

- [ ] **Step 1: Chạy `python verification\verify_build.py` → FAIL** (stub thiếu API GPIO mà `myI2C_demo.c` giờ dùng).
- [ ] **Step 2: Bổ sung stub GPIO** → chạy lại; mọi biến thể PASS trừ khi `main` chưa sửa (vẫn PASS).
- [ ] **Step 3: Sửa `USER CODE 2`.** Sau kiểm tra `I2C1SEL`: gọi `Demo_BusRecover()` trước `MyI2C1_Init()`; nếu trả `HAL_ERROR` thì `uart_print("CANH BAO: bus I2C van ket (kiem tra day/pull-up)\r\n")` nhưng vẫn tiếp tục. Sau lần `Demo_RunBareMetal()` đầu, nếu `myI2C_demo.pass != 1U`: in báo cáo lần 1, `uart_print("Bare-metal FAIL lan 1 -> go bus, chay lai 1 lan...\r\n")`, `myI2C_DeInit(&hi2c1)`, `Demo_BusRecover()`, `MyI2C1_Init()`, chạy lại `Demo_RunBareMetal()`. Sau đó giữ nguyên luồng hiện có (in báo cáo, `while(1)` nhấp nháy LED nếu vẫn FAIL). Lưu ý: `UART` chưa init trước `MyI2C1_Init`? — `MX_USART2_UART_Init` do CubeMX gọi trước `USER CODE 2`, nên `uart_print` dùng được.
- [ ] **Step 4: Chạy `python verification\verify_build.py` → `KET QUA: TAT CA PASS`** (gồm `-Wconversion -Wshadow`).

---

### Task 5: Mutation test

**Files:**
- Create: `tests/mutation_test.py`
- Modify: `tests/run_tests.py` (gọi mutation test, đưa kết quả vào `results`)

**Interfaces:** Dùng lại `CC`/cách tìm `zig` như `run_tests.py` (tách thành hàm dùng chung hoặc import từ `run_tests` — để `run_tests.py` không chạy lại khi import, bọc phần chạy trong `if __name__ == '__main__':`).

- [ ] **Step 1: Viết `mutation_test.py`.** Với mỗi đột biến `(ten, file_tuong_doi, chuoi_cu, chuoi_moi)`: chép `Core/Inc` và `Core/Src/myI2C_demo.c` vào `build/mut/<ten>/`, `assert` chuỗi cũ xuất hiện **đúng 1 lần**, thay, biên dịch `sim.c + test_properties.c + myI2C_demo.c` đột biến, chạy. Đột biến "bị bắt" khi exe trả mã ≠ 0 (hoặc biên dịch lỗi thì báo `LOI DOT BIEN`, tính là thất bại của script). In `BAT x/10`, exit 0 chỉ khi bắt đủ.
  Danh sách (chuỗi cũ lấy đúng từ code sau Task 1–3):
  1. `Demo_EepromChunk` → `return len;` (không chia page) — P2
  2. `Demo_MsToTicks` nhánh 1 kHz → `return pdMS_TO_TICKS(ms);` — P1b
  3. bỏ `ulTaskNotifyTake(pdTRUE, 0U)` dọn notification sau khi đọc xong (dòng có chú thích "Don notification du") — P1
  4. bỏ `|| it_done != 0U` trong `it_finish` — P1 (callback trễ)
  5. bỏ `(void)myI2C_DeInit(&hi2c1);` trong nhánh timeout — P1 (`reinit`)
  6. `wait_write_done` bỏ điều kiện `DEMO_I2C_BUS_FAULT` — P2c
  7. `Demo_EepromWrite` bỏ `|| (uint32_t)word_addr + len > DEMO_EEPROM_SIZE` — P2
  8. `Demo_MemRead_IT_Wait` bỏ `|| (uint32_t)mem_addr + len > DEMO_EEPROM_SIZE` — P1c
  9. bỏ `(void)Demo_BusRecover();` trong nhánh timeout — P1 (`od_inits`)
  10. `Demo_BusRecover` bỏ bước STOP — P4 (`stop_seen`)
- [ ] **Step 2: Chạy `python tests\mutation_test.py` → `BAT 10/10`.** Đột biến nào sống sót thì bổ sung assertion vào property tương ứng (không sửa đột biến cho dễ bắt).
- [ ] **Step 3: Nối vào `run_tests.py`;** chạy → `KET QUA: TAT CA DUNG KY VONG`.

---

### Task 6: README, truy vết và kiểm trên mạch

**Files:**
- Modify: `README.md`
- Modify: `egm_lite_checklist.md` (dòng đầu: "Đã thay bằng docs/superpowers/plans/2026-12-11-demo-on-dinh.md")

- [ ] **Step 1:** Thêm mục **"Demo ổn định"**: `Demo_BusRecover` (khi nào được gọi, chỉ open-drain), sửa `wait_write_done`, chặn tham số, thử lại Bare-metal 1 lần.
- [ ] **Step 2:** Thêm bảng **truy vết bug → bằng chứng**: mỗi dòng là một lỗi (pdMS_TO_TICKS tràn, ghi vượt page, notification rò rỉ, callback trễ, thiếu reinit khi timeout, NACK `AF`/`TIMEOUT`, lỗi bus khi hỏi, tham số đọc vượt 256, bus kẹt, thiếu STOP, thiếu `extern hi2c1`, sai kịch bản, torn read, `I2C1SEL`, `configTICK_RATE_HZ`) với cột: property / đột biến số / biên dịch / **chỉ kiểm trên mạch**.
- [ ] **Step 3:** Cập nhật bảng số dòng code (đếm lại không tính chú thích, dòng trống) và thời gian P3 từ output mới.
- [ ] **Step 4:** Thêm mục **"Kiểm trên mạch sau khi nạp"** (từ spec): bấm reset ~20 lần, có lần bấm giữa lúc kịch bản B đang đọc → luôn `Bare-metal PASS`; đo D7/D8, số đo C/D không đổi; ghi chú `[⚠️ UNVERIFIED]` tên macro `MYI2C_ERROR_BERR/ARLO/OVR` trong `myI2C.h` thật phải tồn tại (nếu thư viện đổi tên khác, sửa `DEMO_I2C_BUS_FAULT`).
- [ ] **Step 5: Xác nhận cuối.** `python tests\run_tests.py` → `TAT CA DUNG KY VONG`; `python verification\verify_build.py` → `TAT CA PASS`.

---

### Task 7: Bản đồ cập nhật báo cáo và slide

**Files:** Create: `docs/CAP_NHAT_BAO_CAO.md` (không sửa `.docx`/`.pptx` trong task này)

Báo cáo đề tài đi theo hướng "demo ổn định". Liệt kê cho mỗi mục: nội dung cần thêm/sửa và nguồn (file/test):

- [ ] **Step 1: `BAO_CAO_MYI2C_v3.docx`:**
  - 4.9 *Xử lý lỗi và phục hồi bus*: phân biệt phục hồi của thư viện (reinit) với `Demo_BusRecover` của nhóm (9 xung + STOP, open-drain); vì sao `wait_write_done` xét lỗi bus thay vì `AF`.
  - 5.1 *Test Case Bare-Metal*: TC-03 ghi theo page + ACK polling; thêm bước "gỡ bus lúc khởi động, chạy lại 1 lần".
  - 6.1: TC-01…07 đo lại trên mạch; thêm kết quả thử reset ~20 lần.
  - 7.1/7.2: kiểm thử trên PC (property, mutation 10/10, chứng minh I1–I5) làm bằng chứng; hạn chế còn lại (RTOS không chạy trên PC, NVIC/CubeMX).
  - 7.3: thêm câu hỏi "nếu bấm reset giữa lúc đọc thì sao?", "vì sao không dùng 400 kHz?".
  - Phụ lục A.4–A.6: thay bằng code mới.
- [ ] **Step 2: `THUYET_TRINH_MYI2C.pptx`** (người dùng chốt: bảo vệ bằng **ST HAL đổi tên, v3**). Liệt kê mọi chỗ slide còn mô tả thư viện thanh ghi v2 và nội dung thay thế:
  - footer "Thư viện HAL myI2C bằng thanh ghi" (mọi slide);
  - slide 4: quy trình đổi tên ST HAL;
  - slide 5/6/9: `MYI2C_BAD_ARG` → `HAL_ERROR` + `MYI2C_ERROR_INVALID_PARAM`; bỏ `last_isr`/`reset_peripheral()` → `ErrorCode` AF + reinit; "đọc 8 byte" → 9 byte (kiểm cả 0x28); dòng UART trên slide 6 lấy đúng định dạng `print_demo_report` v3;
  - slide 10: file nộp (`myI2C.c/.h` là ST HAL đổi tên), chuyển "GPIO Bus Recovery" từ *hướng phát triển* sang *đã làm*, thêm "bấm reset bất kỳ lúc nào vẫn PASS".
- [ ] **Step 3:** Ghi rõ số liệu nào **phải đo lại trên mạch** trước khi đưa vào báo cáo (P3 là số mô hình, không phải số đo).

---

### Task 8: Test theo testcase trên slide (chạy sau Task 5, trước Task 6)

Người dùng yêu cầu: kiểm thử tập trung vào testcase trong `THUYET_TRINH_MYI2C.pptx` (slide 5–9), với thư viện **ST HAL đổi tên (v3)**.

**Files:**
- Create: `tests/test_testcases.c` (biên dịch cùng `tests/sim.c` + `Core/Src/myI2C_demo.c`, include `Core/Inc`)
- Modify: `tests/run_tests.py` (thêm build/run `test_testcases`, `expect_ok=True`)

**Interfaces:** Consumes `Demo_RunBareMetal`, `myI2C_demo` (`MyI2C_DemoReport`), `demo_eeprom_pattern`, `Demo_MemRead_IT_Wait`, `Demo_BusRecover`, mock `sim` (`mem`, `mem_writes`, `it_started`, `stuck_pulses`, `stop_seen`, `waits`, `zero_tick_waits`, `rtos`).

Mỗi testcase là một hàm `static int tc_<ten>(void)` dùng macro `CHECK` như `test_properties.c`, in `PASS <ma> <mo ta slide>` hoặc `FAIL ...`. Exit ≠ 0 nếu có FAIL.

- [ ] **Step 1: Viết test (TDD: mọi case phải PASS trên code hiện tại, trừ khi lộ lỗi thật; ghi lại nếu có).** Chuẩn bị chung: `sim_reset(90U, 5000U)` (100 kHz, tWR xấu nhất), rồi `Demo_RunBareMetal()` một lần cho N1–N5.
  - `TC-N1` "Quét bus tìm đúng AT24C02 ở 0x50": `myI2C_demo.ack[0x50] == 1`, mọi địa chỉ khác trong `0x08..0x77` = 0, `probe_status == HAL_OK`.
  - `TC-N2` "Ghi ACK polling 5A..DE (0x20..0x27) + A5 (0x28)": `memcmp(&sim.mem[0x20], demo_eeprom_pattern, 9) == 0`, `write_status == HAL_OK`, `sim.mem_writes == 2U`.
  - `TC-N3` "Đọc lại bằng Repeated START, khớp dữ liệu": `read_status == HAL_OK`, `memcmp(myI2C_demo.received, demo_eeprom_pattern, 8) == 0`.
  - `TC-N4` "NACK địa chỉ trống 0x51 → hồi phục bus, _IT đọc 0x5A": `absent_addr == 0x51`, `nack_status == HAL_ERROR`, `(nack_error_code & MYI2C_ERROR_AF) != 0`, `after_error_status == HAL_OK`.
  - `TC-N5` "Chặn tham số sai (NULL)": `invalid_status == HAL_ERROR`, `(invalid_error_code & MYI2C_ERROR_INVALID_PARAM) != 0`, và `myI2C_demo.pass == 1`.
  - `TC-N6` "Bus kẹt lúc khởi động (bấm reset giữa lúc đọc)": `sim_reset(90U, 5000U); sim.stuck_pulses = 5;` → `Demo_BusRecover() == HAL_OK`, `sim.stop_seen == 1`, rồi `Demo_RunBareMetal() == HAL_OK` và `pass == 1`.
  - `TC-B` "Ngắt _IT: CPU được nhả trong lúc truyền (D8 nhấp nháy trong D7)": `sim_reset(90U, 3000U); sim.rtos = 1; sim.it_delay_us = 1000U; sim.deadline_us = sim.now_us + 10000U;` đọc `Demo_MemRead_IT_Wait(0x20U, buf, 8U, 10U)` → `HAL_OK`, `sim.waits >= 1`, `sim.zero_tick_waits == 0` (task ngủ, không quay vòng).
  - `TC-A`, `TC-C`, `TC-D`: không chạy được trên PC (cần FreeRTOS thật). In `INFO TC-A/C/D: xem prove_invariants I4/I5 (mo hinh) + so do tren mach (slide 7-9)`; không tính là PASS.
- [ ] **Step 2:** In thêm khối "UART giả lập" đúng định dạng `print_demo_report` của `main_user_code.c.txt` từ `myI2C_demo` (để đối chiếu slide 6): `Scan ACK addr: 0x50`, `probe=OK write=OK read=OK`, `received: 5A 12 34 56 78 9A BC DE`, `nack(0x51)=ERROR(err=0x..) after_err=OK invalid=ERROR(err=0x...) res=OK`, `RESULT: PASS (pass=1)`.
- [ ] **Step 3:** Nối vào `run_tests.py`; chạy `python tests\run_tests.py` → `KET QUA: TAT CA DUNG KY VONG`, có đủ `PASS TC-N1..N6`, `PASS TC-B`.
