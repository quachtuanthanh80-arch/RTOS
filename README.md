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
- **ACK polling an toàn** thay cho `HAL_Delay(1)`: chỉ hỏi lại khi lỗi là `MYI2C_ERROR_AF` (EEPROM đang ghi nội), dừng ngay nếu gặp lỗi bus thật (`BERR`/`ARLO`/`HAL_BUSY`) để tránh spam bus hỏng; tự `taskYIELD()` nếu chạy trong FreeRTOS.
- **Mặc định an toàn `100 kHz`** (`DEMO_I2C_SPEED_KHZ = 100U`, `TIMINGR = 0x30420F13UL`): đạt chuẩn UM10204 về `tLOW`/`tHIGH` danh định và an toàn cho module AT24C02 3.3 V dùng điện trở kéo lên thông dụng. Có thể bật `400 kHz` bằng macro `-DDEMO_SPEED_400` (`0x10320309UL`) sau khi đo `tr + tf` trên mạch.
- **Tránh chia 64-bit trên Cortex-M0+**: `Demo_MsToTicks` dùng trực tiếp nhánh không chia khi `configTICK_RATE_HZ == 1000U` (không kéo `__aeabi_uldivmod`).

Thời gian pha Bare-Metal trên mô hình (`tests` P3, trường hợp xấu nhất với tWR 1–5 ms):

| | 100 kHz (mặc định an toàn) | 400 kHz (tùy chọn `-DDEMO_SPEED_400`) |
|---|---|---|
| Code báo cáo | 70.51 ms | 58.24 ms |
| Code mới | **22.88 ms (nhanh hơn 3.1×)** | **13.32 ms (nhanh hơn 5.3× so với bản báo cáo ở 100 kHz)** |

Đây là số đo trên mô hình, chưa phải số đo trên mạch. Số liệu kịch bản A–D trong báo cáo phải đo lại nếu thay đổi tốc độ bus hoặc hàm ghi.

## 2. "Delete half the codebase without breaking anything"

Chỉ áp dụng cho code nhóm (thư viện ST giữ nguyên). Số dòng code không tính chú thích và dòng trống (tính cả `.c` và `.h`):

| File | Báo cáo | Mới | Ghi chú |
|---|---:|---:|---|
| `Core/Src/myI2C_rtos_demo.c` | 275 | 189 | **−31.3%**: gộp `locked_read()`, macro `D7`/`D8`, helper `create()`, dùng chung `demo_eeprom_pattern` và `Demo_MsToTicks`, giữ nguyên timeout 20 ms cho C/D và vị trí `D7(0)` |
| `Core/Src/myI2C_demo.c` | 150 | 165 | **+10.0%**: thêm ghi theo page, khóa `I2C1_IRQn` + khôi phục filter khi timeout, dọn notification cũ/dư, kiểm tra tham số biên và lỗi bus |
| `Core/Inc/myI2C_demo.h` | 27 | 61 | Thêm `Demo_EepromChunk`, `Demo_MsToTicks`, macro `DEMO_I2C_TIMING_100/400` |
| `Core/Inc/myI2C_rtos_demo.h` | 26 | 30 | Thêm guard `#ifndef MYI2C_ACTIVE_SCENARIO_OVERRIDE` |
| **Tổng `.c`** | **425** | **354** | **−16.7%** |
| **Tổng `.c + .h`** | **478** | **445** | **−6.9%** |

Không thể cắt 50% mà vẫn giữ đủ tính năng và các lớp bảo vệ phần cứng/RTOS (khóa IRQ khi `DeInit`/`Init`, dọn notification tránh rò rỉ, kiểm tra nguồn xung `I2C1SEL`, snapshot chống torn read).

## 3. "Turn every bug we've ever fixed into a property test"

`tests/test_properties.c` sinh ngẫu nhiên (seed cố định), chạy trên **cả code mới lẫn code báo cáo**:

| Property | Lỗi từng gặp / phòng ngừa | Code báo cáo | Code mới |
|---|---|---|---|
| P1 `IT_Wait`: đúng kết quả, không rò rỉ notification (`sim.notify == 0`), hết hạn thì reinit, callback trễ không notify, chặn `timeout=0` / `addr>=256` / `HAL_BUSY` (20 000 ca) | Tranh chấp ISR vs timeout, notification cũ/rò rỉ, tham số biên | PASS (không kiểm rò rỉ) | PASS |
| P1b Timeout dài: task ngủ đúng thời gian còn lại | `pdMS_TO_TICKS` tràn 32 bit | **FAIL từ 4 294 968 ms** | PASS |
| P2 Ghi EEPROM: đúng dữ liệu, không chạm byte khác, không ghi khi EEPROM bận, số lần ghi tối thiểu (20 000 ca) | Ghi vượt page bị quay vòng ghi đè (FAQ báo cáo 7.3) | không có hàm | PASS |
| P3 Bare-Metal `pass = 1` (kiểm đủ 9 byte kể cả page 2) với tWR 1–5 ms, cả 2 tốc độ bus | Cả bài test Bare-Metal | PASS | PASS |
| `verify_build.py`: biên dịch `-Werror` cả `myI2C_demo.c`, `myI2C_rtos_demo.c`, `main_user_code`, `stm32g0xx_it_user_code`; kịch bản 0 và 5 phải báo `#error` | Chọn sai kịch bản, thiếu `extern hi2c1` trong `stm32g0xx_it.c` | — | PASS |

Những lỗi **không** mô phỏng trọn vẹn được trên PC (mock đơn luồng không ngắt xen giữa câu lệnh):
- SDA bị slave giữ mức 0 khi khởi động/timeout (cần thủ tục phát 9 xung SCL + STOP ở mức GPIO).
- Mức ưu tiên NVIC sai hoặc USART chưa bật clock (thuộc cấu hình CubeMX, phải kiểm trên mạch).
- Thực thi đa luồng thật của `myI2C_rtos_demo.c` (hiện chỉ kiểm biên dịch `-Werror` qua `verify_build.py`, chưa chạy mô phỏng RTOS đầy đủ trên PC).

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

## Những gì phải sửa trong báo cáo

- **Phụ lục A.4 (`main.c`):** Bổ sung `print_demo_report`/`uart_print` (đã thêm critical section chống torn read ở `print_task_stat_line`), kiểm tra `HAL_RCCEx_GetPeriphCLKFreq(RCC_PERIPHCLK_I2C1)`, và ghi chú cấu hình stack `StartDefaultTask >= 256 words` + ưu tiên `I2C1_IRQn` trong mục CubeMX.
- **Phụ lục A.5 (`stm32g0xx_it.c`):** Bổ sung `extern myI2C_HandleTypeDef hi2c1;` để biên dịch sạch.
- **Phụ lục A.2–A.3 & A.6–A.8:** Cập nhật code mới (`Demo_EepromWrite`, `Demo_MemRead_IT_Wait` có khóa IRQ + khôi phục filter + dọn notification, `Demo_MsToTicks`, `locked_read`, kiểm tra `configTICK_RATE_HZ`, `#error` kiểm tra kịch bản).
- **Mục 6 & TC-03/TC-04:** Ghi theo page (2 lần ghi cho 9 byte, đọc kiểm đủ 9 byte); bỏ câu *"ghi nhiều byte phải tự chia page"* ở mục 7.2. Nếu bật `400 kHz` thì phải đo lại toàn bộ kịch bản A–D và nêu rõ điều kiện `tSYNC`/`tr+tf` của I3.
