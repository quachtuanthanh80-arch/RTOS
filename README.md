# myI2C v3: áp dụng feedback và tối ưu an toàn cho mạch

Thư mục này chứa **phần code nhóm tự viết** của báo cáo `BAO_CAO_MYI2C_v3.docx` (Phụ lục A.2–A.8),
sau khi áp dụng 4 yêu cầu feedback và xử lý các phát hiện từ vòng phản biện EGM (ưu tiên hiệu quả và
an toàn phần cứng/RTOS cho mạch NUCLEO-G0B1RE + AT24C02). Thư viện `myI2C.c/.h`, `myI2C_ex.c/.h`
(ST HAL I2C V1.6.3 đổi tên) **giữ nguyên**, vì báo cáo cam kết "chỉ đổi tên, không sửa thuật toán" (mục 4.5).

| Thư mục | Nội dung |
|---|---|
| `original/` | Code đúng như trong báo cáo, tách bằng `tools/extract_from_docx.py` (để so sánh) |
| `Core/` | Code mới. Chép `Core/Inc`, `Core/Src` vào project `myI2C_Test`, dán 3 file `*_user_code.c.txt` vào đúng vùng `USER CODE`: `main_user_code.c.txt` → `Core/Src/main.c`, `stm32g0xx_it_user_code.c.txt` → `Core/Src/stm32g0xx_it.c`, `stm32g0xx_hal_msp_user_code.c.txt` → `Core/Src/stm32g0xx_hal_msp.c` |
| `tests/` | Mock myI2C + EEPROM AT24C02 ảo + FreeRTOS ảo, property test, bộ kiểm tra bất biến |
| `verification/` | Biên dịch chéo `arm-none-eabi-gcc -Werror` cho 4 kịch bản × 2 tốc độ bus (gồm cả `main` và `it` snippets) |

Cách chạy (không cần mạch):

```powershell
python tests\run_tests.py
python verification\verify_build.py
```

Kết quả mong đợi: `KET QUA: TAT CA DUNG KY VONG` và `KET QUA: TAT CA PASS`.
`tests/run_tests.py` cần Zig (`winget install zig.zig`).

## 1. "Make this 100x faster" (ưu tiên an toàn cho mạch)

Không làm được 100 lần: thời gian bị chặn bởi vật lý. Bus I2C chạy 100–400 kHz, và AT24C02 cần tới 5 ms
(tWR) cho mỗi lần ghi page. Đã làm:

- **Ghi theo page** (`Demo_EepromWrite`): 9 byte của TC-03 chỉ cần **2 lần ghi** thay vì 9 lần; TC-04 đọc và kiểm tra đủ cả 9 byte (bao gồm byte `0x28` ở page 2).
- **ACK polling an toàn** thay cho `HAL_Delay(1)` (`wait_write_done`): hỏi lại với mọi `HAL_ERROR` không kèm lỗi bus (`BERR`/`ARLO`/`OVR`, gộp trong `DEMO_I2C_BUS_FAULT`), nên chạy đúng dù thư viện báo NACK là `AF` hay `TIMEOUT`; dừng ngay nếu gặp lỗi bus thật hoặc `HAL_BUSY` để tránh spam bus hỏng; hết `2 × tWR` thì trả `HAL_TIMEOUT`; tự `taskYIELD()` nếu chạy trong FreeRTOS.
- **Mặc định an toàn `100 kHz`** (`DEMO_I2C_SPEED_KHZ = 100U`, `TIMINGR = 0x30420F13UL`): đạt chuẩn UM10204 về `tLOW`/`tHIGH` danh định và an toàn cho module AT24C02 3.3 V dùng điện trở kéo lên thông dụng. Có thể bật `400 kHz` bằng macro `-DDEMO_SPEED_400` (`0x10320309UL`) sau khi đo `tr + tf` trên mạch.
- **Tránh chia 64-bit trên Cortex-M0+**: `Demo_MsToTicks` dùng trực tiếp nhánh không chia khi `configTICK_RATE_HZ == 1000U` (không kéo `__aeabi_uldivmod`).

Thời gian pha Bare-Metal trên mô hình (`tests` P3, trường hợp xấu nhất với tWR 1–5 ms):

| | 100 kHz (mặc định an toàn) | 400 kHz (tùy chọn `-DDEMO_SPEED_400`) |
|---|---|---|
| Code báo cáo | 70.51 ms | 58.24 ms |
| Code mới | **22.88 ms (nhanh hơn 3.1×)** | **13.32 ms (nhanh hơn 5.3× so với bản báo cáo ở 100 kHz)** |

Đây là số đo trên mô hình, chưa phải số đo trên mạch. Số liệu kịch bản A–D trong báo cáo phải đo lại nếu thay đổi tốc độ bus hoặc hàm ghi.

## 2. "Delete half the codebase without breaking anything"

Chỉ áp dụng cho code nhóm (thư viện ST giữ nguyên). Số dòng code **không tính chú thích và dòng trống** (tính cả `.c` và `.h`).
Cách đếm: script Python xóa khối `/* ... */`, cắt phần `// ...` cuối dòng, rồi đếm các dòng còn lại khác rỗng; "Báo cáo" đếm trên `original/`, "Mới" đếm trên `Core/` (số liệu ngày 2026-12-11, sau khi thêm `Demo_BusRecover` nhiều vòng).

| File | Báo cáo | Mới | Ghi chú |
|---|---:|---:|---|
| `Core/Src/myI2C_rtos_demo.c` | 275 | 189 | **−31.3%**: gộp `locked_read()`, macro `D7`/`D8`, helper `create()`, dùng chung `demo_eeprom_pattern` và `Demo_MsToTicks`, giữ nguyên timeout 20 ms cho C/D và vị trí `D7(0)` |
| `Core/Src/myI2C_demo.c` | 150 | 218 | **+45.3%**: thêm ghi theo page, khóa `I2C1_IRQn` + khôi phục filter khi timeout, dọn notification cũ/dư, kiểm tra tham số biên và lỗi bus, `Demo_BusRecover` (gỡ bus, lặp tối đa 5 vòng) |
| `Core/Inc/myI2C_demo.h` | 27 | 66 | Thêm `Demo_EepromChunk`, `Demo_MsToTicks`, macro `DEMO_I2C_TIMING_100/400`, `DEMO_I2C_BUS_FAULT`, chân `DEMO_BUS_SCL/SDA_PIN`, `DEMO_BUS_RECOVER_ROUNDS` |
| `Core/Inc/myI2C_rtos_demo.h` | 26 | 30 | Thêm guard `#ifndef MYI2C_ACTIVE_SCENARIO_OVERRIDE` |
| **Tổng `.c`** | **425** | **407** | **−4.2%** |
| **Tổng `.c + .h`** | **478** | **503** | **+5.2%** |

Mục tiêu đã chuyển từ "ít dòng hơn" sang "demo ổn định": tổng số dòng tăng nhẹ vì thêm gỡ bus và chặn tham số. Không thể cắt 50% mà vẫn giữ đủ tính năng và các lớp bảo vệ phần cứng/RTOS (khóa IRQ khi `DeInit`/`Init`, dọn notification tránh rò rỉ, kiểm tra nguồn xung `I2C1SEL`, snapshot chống torn read).

## 3. "Turn every bug we've ever fixed into a property test"

`tests/test_properties.c` sinh ngẫu nhiên (seed cố định), chạy trên **cả code mới lẫn code báo cáo**:

| Property | Lỗi từng gặp / phòng ngừa | Code báo cáo | Code mới |
|---|---|---|---|
| P1 `IT_Wait`: đúng kết quả, không rò rỉ notification (`sim.notify == 0`), hết hạn thì reinit, callback trễ không notify, chặn `timeout=0` / `addr>=256` / `HAL_BUSY` (20 000 ca) | Tranh chấp ISR vs timeout, notification cũ/rò rỉ, tham số biên | PASS (không kiểm rò rỉ) | PASS |
| P1b Timeout dài: task ngủ đúng thời gian còn lại | `pdMS_TO_TICKS` tràn 32 bit | **FAIL từ 4 294 968 ms** | PASS |
| P1c Chặn `buf == NULL`, `len == 0`, `mem_addr + len > 256` trước khi phát xung (biên hợp lệ `0xF7`+9 byte vẫn qua) | Tham số đọc vượt 256 byte | — | PASS |
| P1d ISR gọi 2 callback liên tiếp (Rx xong rồi Error, hoặc ngược lại): chỉ nhận kết quả đầu, notify đúng 1 lần | Callback kép/trễ | — | PASS |
| P1e ISR hoàn tất ngay trong lúc task đọc tick đầu (trước `ulTaskNotifyTake`): không rò notification | Notification rò rỉ khi ISR đến sớm | — | PASS |
| P2 Ghi EEPROM: đúng dữ liệu, không chạm byte khác, không ghi khi EEPROM bận, số lần ghi tối thiểu (20 000 ca) | Ghi vượt page bị quay vòng ghi đè (FAQ báo cáo 7.3) | không có hàm | PASS |
| P2b Kết quả ghi không phụ thuộc mã NACK của `IsDeviceReady` (`AF` hoặc `TIMEOUT`), 10 000 ca | Thư viện báo NACK bằng mã khác với giả định | — | PASS |
| P2c Lỗi bus (`BERR`) khi hỏi: dừng ngay, `ready_calls = 1`, `mem_writes = 1` | Phòng ngừa (chưa từng xảy ra): spam bus hỏng bằng ACK polling. `[⚠️ UNVERIFIED]` `IsDeviceReady` thật có thể không bao giờ báo `BERR/ARLO/OVR` khi hỏi | — | PASS |
| P3 Bare-Metal `pass = 1` (kiểm đủ 9 byte kể cả page 2) với tWR 1–5 ms, cả 2 tốc độ bus | Cả bài test Bare-Metal | PASS | PASS |
| P4 `Demo_BusRecover`: SDA bị giữ 0..9 xung thì phát đúng số xung + 1 STOP, chỉ cấu hình open-drain (1 lần), SDA kẹt mãi thì 5 vòng × 9 = 45 xung rồi `HAL_ERROR`, SCL kẹt thấp (SDA 0 hoặc 1) thì `HAL_ERROR` ngay | Bus kẹt sau reset giữa byte | — | PASS |
| P4b `Demo_BusRecover` khi EEPROM đang **gửi** byte (slave-transmitter đổi bit ở mỗi cạnh xuống SCL, kể cả cạnh xuống của chuỗi STOP): 256 giá trị byte × 8 vị trí bit → `HAL_OK`, SCL = SDA = 1, có STOP, không push-pull | Reset giữa lúc đọc: 1 vòng xung + STOP có thể hỏng vì slave lại xuất bit 0 | — | PASS (1 vòng: sai 769/2048 ca; 3 vòng: sai 30; 4 vòng: sai 1 — `0xAA` còn 8 bit) |
| `verify_build.py`: biên dịch `-Werror` cả `myI2C_demo.c`, `myI2C_rtos_demo.c`, `main_user_code`, `stm32g0xx_it_user_code`; kịch bản 0 và 5 phải báo `#error` | Chọn sai kịch bản, thiếu `extern hi2c1` trong `stm32g0xx_it.c` | — | PASS |

Ngoài property còn có:

- `tests/mutation_test.py`: 11 đột biến (xóa/sửa một chỗ trong code mới), `test_properties` phải bắt được từng đột biến. Kết quả hiện tại **BAT 11/11**. Lần chạy đầu bắt 8/10; hai đột biến sống sót (`bo_don_notification`, `bo_it_done_trong_finish`) dẫn tới bổ sung P1d/P1e. Đột biến thứ 11 `bus_recover_1_vong` (ép `DEMO_BUS_RECOVER_ROUNDS = 1`) bị P4b bắt.
- `tests/test_testcases.c`: các testcase trên slide 5–9 chạy trên mô phỏng PC. TC-N1…N6 (quét bus, ghi ACK polling, đọc Repeated START, NACK 0x51 rồi đọc `_IT`, chặn tham số NULL, bus kẹt lúc khởi động) và TC-B (task ngủ trong lúc `_IT` truyền) đều PASS. Mock `myI2C` trả `HAL_BUSY` (không truyền gì) khi SCL hoặc SDA mô phỏng đang ở 0, nên TC-N6 thật sự phụ thuộc gỡ bus: slave giữ SDA thêm 5 xung → **không** gọi `Demo_BusRecover` thì `Demo_RunBareMetal()` hỏng (`pass = 0`); gọi `Demo_BusRecover()` trước thì đúng 5 xung SCL + 1 STOP rồi `Demo_RunBareMetal()` PASS. TC-N6 gọi `Demo_BusRecover` trực tiếp, **không** chạy `main` (xem mục "Demo ổn định"). TC-A/C/D chỉ in `INFO` vì phụ thuộc scheduler thật, tham chiếu `prove_invariants` I4/I5 (mô hình) và số đo trên mạch.

Những lỗi **không** mô phỏng trọn vẹn được trên PC (mock đơn luồng không ngắt xen giữa câu lệnh):
- Dạng sóng thật khi SDA bị slave giữ ở mức 0: P4/P4b chỉ kiểm logic số xung + STOP + open-drain trên mock GPIO (mô hình slave giữ SDA N xung và mô hình slave-transmitter), không kiểm thời gian xung, điện trở kéo lên, hay AT24C02 thật nhả SDA.
- Mức ưu tiên NVIC sai hoặc USART chưa bật clock (thuộc cấu hình CubeMX, phải kiểm trên mạch).
- Thực thi đa luồng thật của `myI2C_rtos_demo.c` (hiện chỉ kiểm biên dịch `-Werror` qua `verify_build.py`, chưa chạy mô phỏng RTOS đầy đủ trên PC).

### Bảng truy vết: lỗi → bằng chứng

Mỗi dòng là một lỗi đã gặp hoặc đã phòng ngừa. Cột "Đột biến số" là mutant trong `tests/mutation_test.py` (xóa đúng chỗ sửa đó thì property phải đỏ). "Chỉ kiểm trên mạch" là phần PC không chứng minh được.

| # | Lỗi | Property | Đột biến số | Biên dịch (`verify_build.py`) | Chỉ kiểm trên mạch |
|---|---|---|---|---|---|
| 1 | `pdMS_TO_TICKS` tràn 32 bit, ngủ ngắn hơn hạn | P1b, I2 | `mstoticks_tran_so` | — | — |
| 2 | Ghi vượt page, địa chỉ nội quay vòng ghi đè | P2, I1 | `chunk_khong_chia_page` | — | Đọc lại 9 byte đúng sau reset |
| 3 | Notification rò rỉ (giữ lại sau lần đọc trước) | P1, P1e | `bo_don_notification` | — | — |
| 4 | Callback trễ/kép làm notify hai lần | P1, P1d | `bo_it_done_trong_finish` | — | — |
| 5 | Thiếu reinit khi `_IT` timeout | P1 | `bo_deinit_khi_timeout` | — | Rút dây SDA lúc đọc, quan sát bus tự lành |
| 6 | NACK báo `AF` hay `TIMEOUT` tùy thư viện | P2b | (không có đột biến riêng) | — | Xác nhận mã NACK thật của `myI2C.c` |
| 7 | Phòng ngừa: lỗi bus (`BERR`/`ARLO`/`OVR`) khi ACK polling. Chưa từng xảy ra; `[⚠️ UNVERIFIED]` đối chiếu `myI2C.c` thật: `IsDeviceReady` có lẽ không báo các mã này | P2c | `bo_bus_fault_wait_write` | — | Tên macro `MYI2C_ERROR_BERR/ARLO/OVR` (xem mục "Kiểm trên mạch") |
| 8 | Tham số đọc vượt 256 byte, `buf NULL`, `len 0` | P1c | `bo_kiem_tra_bien_read_it` | — | — |
| 8b | Tham số ghi vượt 256 byte | P2 | `bo_kiem_tra_bien_write` | — | — |
| 9 | Bus kẹt (SDA bị giữ 0) sau reset giữa lúc đọc | P4, P4b, TC-N6 | `bo_bus_recover_khi_timeout` | Lời gọi lúc khởi động và trước lần thử lại trong `main`: chỉ `-Werror` | Bấm reset ~20 lần; xem SDA/SCL bằng logic analyzer |
| 10 | Gỡ bus thiếu STOP | P4 | `bus_recover_bo_stop` | — | Thấy STOP trên Logic 2 sau chuỗi xung |
| 10b | Gỡ bus 1 vòng: slave đang gửi lại xuất bit 0 ở cạnh xuống SCL của STOP, STOP hỏng | P4b | `bus_recover_1_vong` | — | Có thể thấy nhiều vòng xung + STOP trên Logic 2 |
| 11 | Thiếu `extern hi2c1` trong `stm32g0xx_it.c` | — | — | `-Werror` cho `stm32g0xx_it_user_code` | — |
| 12 | Chọn sai kịch bản (0 hoặc 5) | — | — | `SCENARIO_0/5_PHAI_BAO_LOI` (`#error`) | — |
| 13 | Torn read khi in thống kê task | — | — | Biên dịch `main_user_code` | Chạy dài vài phút, số liệu không nhảy lung tung (đã có critical section trong `print_task_stat_line`) |
| 14 | `I2C1SEL` sai, xung nhân I2C1 không phải 16 MHz | I3 (mô hình) | — | Biên dịch `main_user_code` | `HAL_RCCEx_GetPeriphCLKFreq(RCC_PERIPHCLK_I2C1) == 16 MHz` lúc chạy |
| 15 | `configTICK_RATE_HZ != 1000` | I2 (giả định 1 kHz) | — | `-Werror` cho `myI2C_rtos_demo.c` | Kiểm lúc chạy trong `DemoRtos_CreateTasks` |

## 4. "Find all implicit invariants, formally prove them or find counterexamples"

`tests/prove_invariants.c` kiểm tra các bất biến bằng vét cạn (I1, I2), đối chiếu trực tiếp macro `DEMO_I2C_TIMING_100/400` (I3), và mô hình hóa lịch biểu (I4, I5):

| # | Bất biến | Kết quả |
|---|---|---|
| I1 | `Demo_EepromChunk`: mỗi lần ghi nằm trọn trong 1 page, số lần ghi = số page, vòng lặp luôn kết thúc | **Chứng minh**: vét cạn 32 896 cặp `(addr, len)` |
| I2 | `Demo_MsToTicks(ms) ≥ min(ms, portMAX_DELAY−1)` (tại 1 kHz, `TickType_t` 32-bit), tăng dần, `< portMAX_DELAY` | **Chứng minh**: vét cạn 2³² giá trị. **Phản ví dụ** code báo cáo: `pdMS_TO_TICKS(4294968) = 0` |
| I3 | `DEMO_I2C_TIMING_100/400` theo chuẩn UM10204 (với `I2CCLK = 16 MHz`) | **Có điều kiện (`COND`)**: `100 kHz` đạt `tLOW/tHIGH` danh định nhưng cần `tr+tf ≥ 650 ns` để `f_SCL ≤ 100 kHz`. `400 kHz` có `tLOW = 1.25 µs < 1.3 µs` **và** `tHIGH = 0.50 µs < 0.6 µs` (chỉ đạt nhờ `tSYNC ≥ 175 ns`) và vượt 400 kHz nếu `tr+tf < 400 ns` → chọn `100 kHz` làm mặc định an toàn |
| I4 | Không trễ hạn (RTA trong điều kiện **không lỗi bus**) | A/B @100 kHz: `R ≤ 3.17 ms ≤ 20 ms`. D @100 kHz: `R(Task_High) ≤ 1.82 ms ≤ 5 ms`. **Phản ví dụ** C: `R ≥ 14.82 ms @100 kHz` (`≥ 14.28 ms @400 kHz`) > 5 ms, trễ hạn mọi chu kỳ. *(Lưu ý: nếu `Task_Low` gặp timeout bus 20 ms thì `Task_High` vẫn trễ hạn)* |
| I5 | Mô hình lập lịch ưu tiên (C: Binary, D: Mutex + Polling) | **Minh họa mô hình** (32 800 tổ hợp, không thay thế chứng minh kernel FreeRTOS): với Mutex + Polling, `Task_High` chờ tối đa 1 đoạn găng của `Task_Low`; với Binary, thời gian chờ cộng dồn toàn bộ các `Task_Med`. *(Giả định C/D dùng Polling; nếu dùng `_IT`, `Task_Low` nhả CPU khi chờ ngắt)* |

Các bất biến ngầm bắt buộc của phần cứng & FreeRTOS (để tránh lỗi/hư mạch khi tích hợp vào CubeMX):
- **Nguồn xung I2C1 (`I2C1SEL`):** Phải bằng `16 MHz` — `main_user_code.c.txt` kiểm tra trực tiếp bằng `HAL_RCCEx_GetPeriphCLKFreq(RCC_PERIPHCLK_I2C1) != 16000000UL`.
- **Ưu tiên ngắt `I2C1_IRQn`:** Phải có giá trị số học `>= configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY` (không để `0` mặc định của CubeMX) vì `it_finish()` gọi `vTaskNotifyGiveFromISR()`.
- **Stack `StartDefaultTask` (`Task_Log`):** Phải `>= 256 words` (1024 byte) vì dùng `snprintf` + `buf[160]` (mặc định 128 words của CubeMX sẽ tràn stack), và phải hạ về `tskIDLE_PRIORITY` để không chen ngang các task đo I4.
- **Cấu hình FreeRTOS:** `configTICK_RATE_HZ == 1000` (kiểm tra lúc chạy trong `DemoRtos_CreateTasks`), `configUSE_MUTEXES == 1`, `configUSE_TASK_NOTIFICATIONS == 1`, `configUSE_TIME_SLICING == 1` (để `Task_Load` và `Task_Log` chia CPU ở priority 0), `HAL_GetTick()` chạy ở 1 kHz.
- **Thứ tự khởi chạy:** Gọi `Demo_RunBareMetal()` (và kiểm tra `myI2C_demo.pass == 1`) trước `osKernelStart()`; gọi `DemoRtos_CreateTasks()` đúng 1 lần trước khi bật scheduler.
- **Dùng chung tài nguyên:** Mọi task dùng `hi2c1` phải giữ chung 1 mutex; task gọi `Demo_MemRead_IT_Wait` không dùng Task Notification cho việc khác trong lúc đọc; chân `PA8`/`PA9` thuộc sở hữu riêng của marker D7/D8; bus phải có ít nhất 1 địa chỉ trống trong `0x50..0x77` cho TC-05.

## Demo ổn định

Mục tiêu của vòng này: demo trước hội đồng không phải rút nguồn dù bấm reset bất cứ lúc nào. Chỉ sửa code nhóm; `myI2C.c/.h` vẫn là ST HAL I2C V1.6.3 đổi tên.

- **`Demo_BusRecover()`** (`Core/Src/myI2C_demo.c`): khi slave bị reset giữa một byte, AT24C02 có thể giữ SDA ở mức 0. Hàm đặt PB8 (SCL) và PB9 (SDA) thành GPIO **chỉ open-drain** (ODR = 1 trước khi đổi chế độ, không bao giờ đẩy mức 1 lên bus), rồi lặp **tối đa 5 vòng** (`DEMO_BUS_RECOVER_ROUNDS`): mỗi vòng phát tối đa 9 xung SCL (dừng sớm khi SDA = 1) rồi phát STOP. Cần nhiều vòng vì nếu EEPROM đang **gửi** byte, nó đổi bit ở cạnh xuống SCL đầu tiên của chuỗi STOP; gặp bit 0 thì STOP hỏng và SDA vẫn 0. Trả `HAL_OK` ngay khi sau một STOP đọc được SCL = SDA = 1; trả `HAL_ERROR` ngay nếu SCL bị giữ thấp, hoặc sau 5 vòng mà SDA vẫn 0. Chỉ gọi `HAL_GPIO_Init` một lần (không init lại mỗi vòng); mọi vòng lặp đều có giới hạn. Ban đầu dự định 3 vòng, nhưng P4b cho thấy 3 vòng sai 30/2048 ca và 4 vòng sai 1 ca (`0xAA` còn 8 bit), nên chọn 5. Trường hợp xấu nhất (SDA chập) tốn 5 × (9 xung + STOP) = 110 nửa chu kỳ ≥ 5 µs, tức cỡ 0,55 ms trở lên, chỉ trên đường lỗi. Được gọi ở ba chỗ:
  1. Lúc khởi động (`main_user_code.c.txt`, USER CODE 2), trước `MyI2C1_Init()` khi I2C1 chưa sở hữu PB8/PB9; nếu thất bại chỉ in cảnh báo.
  2. Trong nhánh timeout của `Demo_MemRead_IT_Wait`, sau `myI2C_DeInit` và trước `myI2C_Init` (lúc đó I2C1 đã nhả chân).
  3. Trước lần thử lại **duy nhất** của pha Bare-metal: nếu `pass != 1` thì in báo cáo lần 1, `myI2C_DeInit`, `Demo_BusRecover`, `MyI2C1_Init`, chạy lại `Demo_RunBareMetal` đúng 1 lần.

  **Mức kiểm chứng của từng chỗ gọi:** chỗ 2 được test PC chạy thật (P1, mutant `bo_bus_recover_khi_timeout`). Chỗ 1 (gọi lúc khởi động) và chỗ 3 (thử lại 1 lần trong `main`) **chỉ** được kiểm bằng biên dịch `-Werror` (`verify_build.py`) và trên mạch: `main` không chạy trên PC. TC-N6 chỉ mô phỏng trình tự "gỡ bus rồi chạy Bare-metal" bằng cách tự gọi hai hàm.
- **`wait_write_done`**: không còn dựa vào mã `AF` để nhận biết NACK. Hỏi lại với mọi `HAL_ERROR` không kèm `DEMO_I2C_BUS_FAULT` (`BERR | ARLO | OVR`), nên đúng dù thư viện báo `AF` hay `TIMEOUT`; lỗi bus thật hoặc `HAL_BUSY` thì dừng ngay.
- **Chặn tham số**: `Demo_MemRead_IT_Wait` trả `HAL_ERROR` khi `buf == NULL`, `len == 0`, `timeout_ms == 0` hoặc `mem_addr + len > 256`; `Demo_EepromWrite` chặn tương tự cho `data`, `len`, `word_addr + len`.
- **Thử lại Bare-metal 1 lần**: sau khi gỡ bus, nếu lần chạy thứ hai vẫn FAIL thì mới nháy LED, không lặp vô hạn.

## Kiểm trên mạch sau khi nạp

Phần PC không thay thế được các bước sau (cần mạch NUCLEO-G0B1RE + AT24C02):

1. Bấm reset liên tục khoảng 20 lần, trong đó có những lần bấm đúng lúc kịch bản B đang đọc. Lần nào khởi động lại cũng phải ra `Bare-metal PASS`.
2. Đo lại D7/D8 bằng logic analyzer. Số đo kịch bản C/D phải không đổi so với báo cáo (vì `Demo_BusRecover` chỉ chạy lúc khởi động và khi lỗi).
3. Đo lại thời gian pha Bare-metal nếu muốn đưa số vào báo cáo (số P3 ở mục 1 là số mô hình, không phải số đo).
4. `[⚠️ UNVERIFIED]` Tên macro `MYI2C_ERROR_BERR`, `MYI2C_ERROR_ARLO`, `MYI2C_ERROR_OVR` trong `myI2C.h` thật phải tồn tại và có giá trị `0x01`, `0x02`, `0x08` như báo cáo mục 5. Nếu thư viện đổi tên khác thì sửa `DEMO_I2C_BUS_FAULT` trong `Core/Inc/myI2C_demo.h` cho khớp (nếu không, `wait_write_done` biên dịch lỗi hoặc không nhận ra lỗi bus).

## Những gì phải sửa trong báo cáo

Số Phụ lục đúng theo tiêu đề trong `BAO_CAO_MYI2C_v3.docx`:

| Phụ lục | Nội dung | Cập nhật |
|---|---|---|
| A.1 | Thư viện `myI2C` (ST HAL I2C V1.6.3 đổi tên) | Giữ nguyên (không sửa thuật toán) |
| A.2 | `stm32g0xx_it.c` (USER CODE) | Thay bằng `Core/Src/stm32g0xx_it_user_code.c.txt`: thêm `extern myI2C_HandleTypeDef hi2c1;` để biên dịch sạch |
| A.3 | `stm32g0xx_hal_msp.c` (USER CODE 1) + `stm32g0xx_hal_conf.h` | Đối chiếu `Core/Src/stm32g0xx_hal_msp_user_code.c.txt` (`myI2C_MspInit`/`MspDeInit`) |
| A.4 | `main.c` | Thay bằng `Core/Src/main_user_code.c.txt`: `print_demo_report`/`uart_print` (critical section chống torn read ở `print_task_stat_line`), kiểm `HAL_RCCEx_GetPeriphCLKFreq(RCC_PERIPHCLK_I2C1)`, `Demo_BusRecover()` lúc khởi động, thử lại Bare-metal 1 lần; ghi chú stack `StartDefaultTask >= 256 words` + ưu tiên `I2C1_IRQn` trong mục CubeMX |
| A.5 | `myI2C_demo.h` | Thay bằng `Core/Inc/myI2C_demo.h` (`Demo_EepromChunk`, `Demo_MsToTicks`, `DEMO_I2C_BUS_FAULT`, `DEMO_BUS_*`, `DEMO_BUS_RECOVER_ROUNDS`) |
| A.6 | `myI2C_demo.c` | Thay bằng `Core/Src/myI2C_demo.c` (`Demo_EepromWrite`, `Demo_MemRead_IT_Wait` có khóa IRQ + khôi phục filter + dọn notification, `Demo_BusRecover` nhiều vòng) |
| A.7 | `myI2C_rtos_demo.h` | Thay bằng `Core/Inc/myI2C_rtos_demo.h` (guard `MYI2C_ACTIVE_SCENARIO_OVERRIDE`, `#error` kiểm tra kịch bản) |
| A.8 | `myI2C_rtos_demo.c` | Thay bằng `Core/Src/myI2C_rtos_demo.c` (`locked_read`, `Demo_MsToTicks`, kiểm tra `configTICK_RATE_HZ`) |

- **Mục 4.9, 5.1, 6.1, 7.1–7.3 và slide:** xem `docs/CAP_NHAT_BAO_CAO.md` (bản đồ cập nhật chi tiết, kèm trích đoạn hiện tại và nguồn).
- **Mục 6 & TC-03/TC-04:** Ghi theo page (2 lần ghi cho 9 byte, đọc kiểm đủ 9 byte); bỏ câu *"ghi nhiều byte phải tự chia page"* ở mục 7.2. Nếu bật `400 kHz` thì phải đo lại toàn bộ kịch bản A–D và nêu rõ điều kiện `tSYNC`/`tr+tf` của I3.
