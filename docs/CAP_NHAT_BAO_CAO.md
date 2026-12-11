# Bản đồ cập nhật báo cáo và slide (hướng "demo ổn định")

Tài liệu này **không sửa** `BAO_CAO_MYI2C_v3.docx` và `THUYET_TRINH_MYI2C.pptx`. Nó liệt kê, từng mục và từng slide: nội dung **hiện tại** (trích nguyên văn), nội dung **đề xuất**, và **nguồn** (file/test trong repo này) để bạn chép sang.

Quyết định đã chốt: bảo vệ bằng thư viện `myI2C` = **ST HAL I2C V1.6.3 đổi tên (v3)**. Slide hiện vẫn mô tả thư viện thanh ghi tự viết (v2), phải sửa cho khớp.

## 0. Số liệu nào phải đo lại trên mạch

| Số liệu | Trạng thái | Ghi chú |
|---|---|---|
| Kịch bản A–D: `I2C_A=17.301`, `I2C_B=6.920`, `delta_2s ≈ 15.359`; B: `8.385 / 3.354 / 16.279 (+6,0%)`; C: `wait=15ms resp=16ms miss=872/872`; D: `wait=0ms resp=1ms miss=0 (2.048 chu kỳ)`; D7 ~1.05/1.12/15.8/1.10 ms | **Không đổi bởi đợt này** (về mặt thiết kế), nhưng báo cáo mục 6 đã tự ghi là đo bằng bản trước, nên **phải đo lại bằng firmware v3 hiện tại** | `Demo_BusRecover` chỉ chạy lúc khởi động và khi lỗi/timeout, không nằm trong vòng đo của A–D. Số đo cũ chỉ được giữ nếu đo lại cho kết quả tương đương |
| P3: `22.88 ms` @100 kHz, `13.32 ms` @400 kHz (bản báo cáo: `70.51 / 58.24 ms`) | **Số mô hình, không phải số đo.** Không đưa vào báo cáo như kết quả thực nghiệm | Muốn đưa số thật: đo pha Bare-metal bằng Logic 2 (từ START quét bus đến hết TC-07) hoặc bằng bộ đếm `HAL_GetTick`. P3 chưa tính `Demo_BusRecover` ở lúc khởi động |
| Log UART `Bare-metal PASS` / `RESULT: PASS (pass=1)` | Chụp lại từ mạch | Hình 5–8 trong slide và Hình 6–8 trong báo cáo đang ghi `[CẦN CHỤP LẠI với firmware myI2C đổi tên]` |
| Kết quả thử reset ~20 lần | **Mới, chưa có**, phải làm trên mạch | Bảng 6.1 đề xuất bên dưới có chỗ trống `__/20` |
| Tên `MYI2C_ERROR_BERR/ARLO/OVR` trong `myI2C.h` thật | `[⚠️ UNVERIFIED]` | Đối chiếu trên file thật, sai thì sửa `DEMO_I2C_BUS_FAULT` trong `Core/Inc/myI2C_demo.h` |
| Số dòng thư viện (~7 500), kích thước gói nộp (28.94 MB, 6.65 MB, 0.11 MB) | Không thuộc đợt này | Giữ nguyên nếu không đổi project |

Số có thể trích thẳng vào báo cáo vì đến từ chạy kiểm thử PC (ghi rõ "trên PC/mô hình"): mutation `BAT 11/11`; `TESTCASE: TAT CA PASS`; I1–I5 như `README.md`.

---

# PHẦN A. `BAO_CAO_MYI2C_v3.docx`

Lưu ý đánh số: các mục **A.1–A.6 của tài liệu này** chỉ là số thứ tự trong bản đồ, **không** phải số Phụ lục của báo cáo. Khi nói tới Phụ lục báo cáo, tài liệu luôn ghi "Phụ lục A.x" (bảng đầy đủ ở mục A.6).

## A.1. Mục 4.9 "Xử lý lỗi và phục hồi bus trong thư viện"

**Hiện tại** (đoạn đầu): "NACK (polling): I2C_IsErrorOccurred() (dòng 7150) thấy NACKF, chờ STOP (tự phát nếu cần), xóa NACKF/STOPF, xả TXDR, ghi ErrorCode |= MYI2C_ERROR_AF, đưa State về READY và trả HAL_ERROR. Bus được nhả ngay nên lệnh kế tiếp chạy bình thường (TC-05 → TC-06)." và đoạn cuối "Timeout: mọi vòng chờ cờ ... trả HAL_ERROR. Vì thế HAL timebase phải chạy (TIM6) ...".

**Đề xuất:** giữ nguyên 4 đoạn về thư viện, thêm hai đoạn mới cuối mục:

> **Hai lớp phục hồi, đừng nhầm.** (1) *Thư viện* (ST HAL đổi tên) chỉ phục hồi ở mức thiết bị ngoại vi: khi lỗi, nó xóa cờ, đưa `State` về READY, và với timeout `Demo_MemRead_IT_Wait` của nhóm gọi `myI2C_DeInit` rồi `myI2C_Init` (reinit). Thư viện **không** điều khiển chân PB8/PB9 khi slave giữ SDA ở mức 0. (2) *Nhóm tự viết* `Demo_BusRecover()` (`myI2C_demo.c`): chuyển PB8 (SCL) và PB9 (SDA) sang GPIO **chỉ open-drain** (ODR = 1 trước khi đổi chế độ, không bao giờ đẩy mức 1 lên bus), rồi lặp **tối đa 5 vòng** (`DEMO_BUS_RECOVER_ROUNDS`), mỗi vòng phát tối đa **9 xung SCL** (dừng sớm khi SDA lên 1) rồi phát **STOP**. Phải lặp vì nếu EEPROM bị ngắt lúc đang **gửi** byte, nó đổi bit ở cạnh xuống SCL đầu tiên của chuỗi STOP; gặp bit 0 thì STOP hỏng. Hàm trả `HAL_OK` ngay khi sau một STOP đọc được SCL = SDA = 1, trả `HAL_ERROR` ngay nếu SCL bị giữ thấp, hoặc sau 5 vòng mà SDA vẫn 0. Hàm được gọi ở ba chỗ: lúc khởi động trước `MyI2C1_Init()`, trong nhánh timeout của `Demo_MemRead_IT_Wait` (sau `myI2C_DeInit`, trước `myI2C_Init`), và trước lần thử lại duy nhất của pha Bare-metal. Chỉ chỗ gọi trong `Demo_MemRead_IT_Wait` được test PC chạy thật; chỗ gọi lúc khởi động và lần thử lại nằm trong `main`, chỉ được kiểm bằng biên dịch `-Werror` và trên mạch (`main` không chạy trên PC).
>
> **Vì sao `wait_write_done` xét lỗi bus thay vì `AF`.** Khi AT24C02 đang ghi nội (tWR ≤ 5 ms) nó không ACK, nhưng thư viện có thể báo NACK này là `MYI2C_ERROR_AF` hoặc là `TIMEOUT` tùy đường đi trong code. Nếu hỏi lại chỉ khi thấy `AF` thì có thể thoát sớm và ghi hỏng. Cách của nhóm: hỏi lại với mọi `HAL_ERROR` **không** kèm `BERR | ARLO | OVR` (`DEMO_I2C_BUS_FAULT`); thấy `HAL_BUSY` hoặc mã lỗi bus thì dừng ngay để không spam bus hỏng; hết `2 × tWR` thì trả `HAL_TIMEOUT`. Nhánh lỗi bus là **phòng ngừa**, chưa từng xảy ra trên mạch: `[⚠️ UNVERIFIED]` đối chiếu `myI2C.c` thật, nhiều khả năng `IsDeviceReady` không bao giờ báo `BERR/ARLO/OVR` khi hỏi.

**Nguồn:** `Core/Src/myI2C_demo.c` (`Demo_BusRecover`, `wait_write_done`, nhánh `it_done == 0U`); `Core/Inc/myI2C_demo.h` (`DEMO_I2C_BUS_FAULT`, `DEMO_BUS_SCL/SDA_PIN`); `Core/Src/main_user_code.c.txt` (USER CODE 2). Test: P2b, P2c, P4, P4b trong `tests/test_properties.c`; mutant `bo_bus_fault_wait_write`, `bo_bus_recover_khi_timeout`, `bus_recover_bo_stop`, `bus_recover_1_vong`, `bo_deinit_khi_timeout`.

## A.2. Mục 5.1 "Test Case pha Bare-Metal (myI2C_demo.c)"

**Hiện tại** (bảng):
- TC-03 "Ghi từng byte + ACK polling": "myI2C_Mem_Write(&hi2c1, 0xA0, 0x20+i, 8BIT, &v, 1, 20) cho 5A 12 34 56 78 9A BC DE và A5 tại 0x28; giữa các byte gọi myI2C_IsDeviceReady mỗi 1 ms" → "write_status = HAL_OK".
- TC-04 "Đọc 8 byte + Repeated START": "myI2C_Mem_Read(&hi2c1, 0xA0, 0x20, 8BIT, received, 8, 20)" → "HAL_OK, dữ liệu khớp".

**Đề xuất:**

| Mã TC | Tên | Thao tác trong code | Kết quả kỳ vọng |
|---|---|---|---|
| TC-03 | Ghi theo page + ACK polling | `Demo_EepromWrite(0x20, demo_eeprom_pattern, 9)`: `Demo_EepromChunk` cắt theo ranh giới page 8 byte, nên 9 byte = **2 lần** `myI2C_Mem_Write` (0x20..0x27 rồi 0x28); sau mỗi lần ghi, `wait_write_done` gọi `myI2C_IsDeviceReady` đến khi ACK (tối đa `2 × tWR`) | `write_status = HAL_OK` |
| TC-04 | Đọc 9 byte + Repeated START | `myI2C_Mem_Read(&hi2c1, 0xA0, 0x20, 8BIT, received, 9, 20)` | `HAL_OK`, 9 byte khớp `5A 12 34 56 78 9A BC DE A5` (kiểm cả page 2: 0x28) |

Thêm một đoạn sau bảng:

> **Bước khởi động (không đánh số TC).** Trước pha Bare-metal, `main` gọi `Demo_BusRecover()` để gỡ bus nếu slave đang giữ SDA ở mức 0 (ví dụ vừa bấm reset giữa lúc đọc). Nếu `Demo_RunBareMetal()` trả `pass != 1`, firmware in báo cáo lần 1, gọi `myI2C_DeInit` + `Demo_BusRecover` + `MyI2C1_Init` rồi chạy lại **đúng 1 lần**; lần hai vẫn FAIL mới dừng và nháy LED.
>
> *(Ghi chú cho nhóm, không chép vào báo cáo: lời gọi lúc khởi động và lần thử lại này nằm trong `main`, chỉ được kiểm bằng biên dịch `-Werror` và trên mạch; test PC không chạy `main`.)*

Thêm cột/ghi chú TC-06: nhánh timeout của `Demo_MemRead_IT_Wait` cũng gọi `Demo_BusRecover` giữa `DeInit` và `Init`. Bổ sung TC-07: `Demo_MemRead_IT_Wait` chặn `buf == NULL`, `len == 0`, `mem_addr + len > 256` (trả `HAL_ERROR`, không phát xung).

**Nguồn:** `Core/Src/myI2C_demo.c` (`Demo_EepromWrite`, `Demo_RunBareMetal`), `Core/Src/main_user_code.c.txt`; test `tests/test_testcases.c` (TC-N2, N3, N6), P2, P3, P1c, I1.

## A.3. Mục 6.1 "Kết quả pha Bare-Metal (TC-01 → TC-07)"

**Hiện tại:** khối log UART dạng `received: 5A 12 34 56 78 9A BC DE` / `nack(0x51)=ERROR(err=0x04) after_err=OK invalid=ERROR(err=0x200) res=OK` / `RESULT: PASS (pass=1) [err 0x04 = ...]`; ba hình 6–8 ghi `[CẦN CHỤP LẠI với firmware myI2C đổi tên]`.

**Đề xuất:**
1. Đo lại TC-01…07 trên mạch với firmware hiện tại; thay khung log bằng ảnh/log thật. Định dạng dòng đúng với `print_demo_report` (đã khớp, không cần đổi chữ): xem output mô phỏng trong `tests/run_tests.py` ("UART gia lap").
2. Lưu ý: dòng `received:` chỉ in **8** byte đầu (vòng `i < 8`) dù TC-04 đọc 9 byte; byte `0xA5` tại 0x28 được kiểm trong `pass` nhưng không in. Hoặc ghi chú câu này, hoặc sửa `i < 9` trong `main_user_code.c.txt` rồi đo lại.
3. Thêm mục con **6.1b "Thử bấm reset"**:

> Bấm nút RESET khoảng 20 lần liên tiếp, trong đó có những lần bấm đúng lúc kịch bản B đang đọc EEPROM. Quan sát log UART: lần nào cũng phải ra `Bare-metal PASS`. Kết quả: `__/20` lần PASS; số lần phải thử lại (thấy dòng `Bare-metal FAIL lan 1 -> go bus...`): `__`; số lần phải rút nguồn: `0` (kỳ vọng). Có thể chụp SDA/SCL trên Logic 2 ở lần reset giữa lúc đọc để thấy chuỗi xung SCL + STOP (có thể lặp vài vòng nếu EEPROM đang gửi byte).

**Nguồn:** `Core/Src/main_user_code.c.txt`; `tests/test_testcases.c` TC-N6: trên mock, slave giữ SDA thêm 5 xung; mock `myI2C` trả `HAL_BUSY` khi SDA/SCL ở 0, nên **không** gỡ bus thì `Demo_RunBareMetal()` hỏng, gọi `Demo_BusRecover()` trước (đúng 5 xung + 1 STOP) thì PASS. TC-N6 tự gọi hai hàm này, **không** chạy `main`; trình tự trong `main` chỉ kiểm bằng `-Werror` và trên mạch. Phần `__/20` **chỉ điền được từ mạch**.

## A.4. Mục 7.1 "Đánh giá chung" và 7.2 "Hạn chế và hướng phát triển"

**Hiện tại 7.1:** ba gạch đầu dòng ("Thư viện myI2C được tạo đúng yêu cầu...", "Nhóm giải thích được thư viện ở mức thanh ghi...", "Bốn kịch bản FreeRTOS cho thấy...").

**Đề xuất thêm gạch thứ tư (7.1):**

> **Kiểm thử trên PC làm bằng chứng bổ sung.** Phần code nhóm tự viết được kiểm bằng bộ test chạy trên PC với mock `myI2C`, EEPROM ảo và FreeRTOS ảo: property test P1–P4b (20 000 kịch bản ngẫu nhiên cho `Demo_MemRead_IT_Wait` và `Demo_EepromWrite`, cộng các ca biên; P4b duyệt 256 giá trị byte × 8 vị trí bit cho gỡ bus khi EEPROM đang gửi); mutation test 11 đột biến, bắt được **11/11** (lần chạy đầu bắt 8/10, hai đột biến sống sót dẫn tới bổ sung P1d/P1e); kiểm các testcase của slide (TC-N1…N6, TC-B PASS); và chứng minh bất biến I1 (chia page, vét cạn 32 896 cặp), I2 (`Demo_MsToTicks`, vét cạn 2³² giá trị, có phản ví dụ `pdMS_TO_TICKS(4294968) = 0`), I3 (TIMINGR, có điều kiện), I4/I5 (lập lịch, mô hình). Biên dịch chéo `arm-none-eabi-gcc -Werror` cho 4 kịch bản × 2 tốc độ bus.

**Hiện tại 7.2 (Hạn chế):** "...Chưa có hàm phục hồi bus bằng 9 xung SCL khi slave treo SDA ở mức thấp. Ghi EEPROM mới làm từng byte; ghi nhiều byte phải tự chia theo page 8 byte của AT24C02."

**Đề xuất (Hạn chế), thay hai câu trên bằng:**

> Đã có `Demo_BusRecover` (tối đa 5 vòng, mỗi vòng ≤ 9 xung SCL + STOP, chỉ open-drain) và ghi EEPROM theo page (`Demo_EepromWrite`). Hạn chế còn lại của phần kiểm thử: (a) FreeRTOS chạy thật (đa luồng, ngắt xen giữa câu lệnh) **không** chạy được trên PC, chỉ kiểm biên dịch `-Werror` và mô hình lập lịch I4/I5; (b) cấu hình CubeMX/NVIC (ưu tiên `I2C1_IRQn ≥ configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY`, stack `StartDefaultTask ≥ 256 words`, `I2C1SEL` = 16 MHz) phải kiểm trên mạch; (c) P4/P4b chỉ kiểm logic gỡ bus trên GPIO mô phỏng, không kiểm thời gian xung hay AT24C02 thật nhả SDA; lời gọi gỡ bus lúc khởi động và lần thử lại Bare-metal trong `main` chỉ kiểm bằng biên dịch và trên mạch; (d) `DEMO_I2C_BUS_FAULT` phụ thuộc đúng tên macro `MYI2C_ERROR_BERR/ARLO/OVR` trong `myI2C.h`.

**Hiện tại 7.2 (Hướng phát triển):** "...viết hàm bus recovery (chuyển PB8 sang GPIO, phát 9 xung, phát STOP rồi myI2C_Init lại);..."

**Đề xuất:** bỏ cụm "viết hàm bus recovery ..." (đã làm); thay bằng "đưa `Demo_BusRecover` vào thành API của thư viện bọc; thêm watchdog và kiểm tra stack (phương án C trong thiết kế, chưa làm vì phải đổi CubeMX)".

**Nguồn:** `README.md` mục 3 (property, mutation, testcase), mục 4 (I1–I5); `docs/superpowers/specs/2026-12-11-demo-on-dinh-design.md` (phương án A/B/C); kết quả `python tests\run_tests.py` ngày 2026-12-11: `TAT CA DUNG KY VONG`, `BAT 11/11`.

## A.5. Mục 7.3 "Câu hỏi vấn đáp thường gặp"

**Hiện tại** (câu cuối): "Ghi 16 byte liên tục vào AT24C02 một lần được không? Không nên: AT24C02 ghi theo page 8 byte, vượt ranh giới page thì địa chỉ nội quay vòng và ghi đè; phải tách từng page và chờ ACK polling sau mỗi page." (Câu này vẫn đúng, giữ nguyên, thêm "Nhóm đã làm trong `Demo_EepromWrite`".)

**Đề xuất thêm hai câu hỏi:**

> **Nếu bấm reset giữa lúc đọc thì sao?** AT24C02 có thể đang giữ SDA ở mức 0 giữa một byte, khiến bus kẹt. Lúc khởi động firmware gọi `Demo_BusRecover()` (tối đa 5 vòng, mỗi vòng ≤ 9 xung SCL + STOP, chỉ open-drain) trước khi khởi tạo I2C1; nếu pha Bare-metal vẫn FAIL, nó gỡ bus và chạy lại đúng 1 lần. Nhờ vậy bấm reset bất cứ lúc nào vẫn ra `Bare-metal PASS` mà không cần rút nguồn. (Đã thử `__/20` lần trên mạch.)
>
> **Vì sao không dùng 400 kHz?** Mặc định 100 kHz (`TIMINGR = 0x30420F13`) đạt chuẩn UM10204 về `tLOW/tHIGH` danh định và an toàn cho module AT24C02 3.3 V dùng điện trở kéo lên thông dụng. Chế độ 400 kHz (`0x10320309`) chỉ đạt `tLOW = 1.25 µs` và `tHIGH = 0.50 µs`, thấp hơn mức tối thiểu 1.3 µs và 0.6 µs của chuẩn, chỉ qua được nhờ độ trễ đồng bộ `tSYNC ≥ 175 ns`, và vượt 400 kHz nếu `tr + tf < 400 ns`. Vì vậy nhóm chọn 100 kHz làm mặc định, chỉ bật 400 kHz (`-DDEMO_SPEED_400`) sau khi đo `tr + tf` trên mạch và đo lại toàn bộ kịch bản A–D.

**Nguồn:** `tests/prove_invariants.c` I3 (output: `COND`/`COUNTEREXAMPLE I3 400 kHz ...`); `Core/Inc/myI2C_demo.h`; `README.md` mục 1 và 4.

## A.6. Phụ lục A.1–A.8 (thay bằng code mới)

Số Phụ lục theo đúng tiêu đề trong `BAO_CAO_MYI2C_v3.docx`: A.1 thư viện; A.2 `stm32g0xx_it.c` (USER CODE); A.3 `stm32g0xx_hal_msp.c` (USER CODE 1) + `stm32g0xx_hal_conf.h`; A.4 `main.c`; A.5 `myI2C_demo.h`; A.6 `myI2C_demo.c`; A.7 `myI2C_rtos_demo.h`; A.8 `myI2C_rtos_demo.c`.

| Phụ lục | Hiện tại (đầu mục) | Thay bằng | Điểm khác chính |
|---|---|---|---|
| A.4 `main.c` | "USER CODE BEGIN 2 ... if (HAL_RCC_GetPCLK1Freq() != 16000000UL)" | Toàn bộ `Core/Src/main_user_code.c.txt` | Kiểm `HAL_RCCEx_GetPeriphCLKFreq(RCC_PERIPHCLK_I2C1)`; `Demo_BusRecover()` trước `MyI2C1_Init()`; thử lại Bare-metal 1 lần; thêm `uart_print`/`print_demo_report`/`print_task_stat_line` (critical section chống torn read) |
| A.5 `myI2C_demo.h` | "Core/Inc/myI2C_demo.h" (bản cũ) | `Core/Inc/myI2C_demo.h` | `Demo_EepromChunk`, `Demo_MsToTicks`, `DEMO_I2C_BUS_FAULT`, `DEMO_BUS_SCL/SDA_PIN`, `DEMO_BUS_RECOVER_ROUNDS`, khai báo `Demo_BusRecover`, `DEMO_I2C_TIMING_100/400` |
| A.6 `myI2C_demo.c` | "it_finish(...) { if (hi2c->Instance != I2C1) {" | `Core/Src/myI2C_demo.c` | `it_done` (chỉ nhận kết quả đầu), chặn tham số, dọn notification, khóa `I2C1_IRQn`, `Demo_BusRecover` (tối đa 5 vòng), `wait_write_done`, `Demo_EepromWrite` |

Phụ lục A.1 (thư viện) giữ nguyên. Phụ lục A.2 (`stm32g0xx_it.c`, thêm `extern myI2C_HandleTypeDef hi2c1;`), A.7 (`myI2C_rtos_demo.h`, guard `MYI2C_ACTIVE_SCENARIO_OVERRIDE`), A.8 (`myI2C_rtos_demo.c`, kiểm `configTICK_RATE_HZ`) cũng cần thay bằng bản mới; Phụ lục A.3 (`stm32g0xx_hal_msp.c` USER CODE 1 + `stm32g0xx_hal_conf.h`) đối chiếu với `Core/Src/stm32g0xx_hal_msp_user_code.c.txt`. Xem `README.md` mục "Những gì phải sửa trong báo cáo". Số dòng code nhóm trong mục 4.10 (nếu có) cập nhật theo bảng đếm ở `README.md` mục 2 (`.c`: 407, `.c + .h`: 503).

---

# PHẦN B. `THUYET_TRINH_MYI2C.pptx`

Nguyên tắc: bảo vệ bằng **ST HAL đổi tên (v3)**. Mọi chỗ nói "tắt HAL I2C của ST, 100% thanh ghi CMSIS, tự viết driver" phải đổi thành "đổi tên toàn bộ ST HAL I2C V1.6.3, tắt module gốc `HAL_I2C_MODULE_ENABLED`; nhóm tự viết phần demo/testcase/gỡ bus". Chú ý một điểm tế nhị: v3 vẫn dùng thanh ghi I2C1 (do thư viện ST), nên câu "100% thanh ghi" chỉ đúng theo nghĩa thư viện chạy ở mức thanh ghi, không phải nhóm tự viết.

## B.1. Footer mọi slide (2–10) và tiêu đề trang bìa

**Hiện tại:** "Đồ án RTOS — HCM-UTE (FAE) | Thư viện HAL myI2C bằng thanh ghi trên STM32G0B1RE" (slide 2–10); slide 1: "TẠO THƯ VIỆN HAL cho truyền dữ liệu I2C, đặt tên myI2C bằng thanh ghi".

**Đề xuất:** footer → "Đồ án RTOS — HCM-UTE (FAE) | Thư viện myI2C (ST HAL I2C đổi tên) trên STM32G0B1RE"; slide 1 → "TẠO THƯ VIỆN HAL cho truyền dữ liệu I2C, đặt tên myI2C bằng cách đổi tên ST HAL".

## B.2. Slide 1 (bìa), "ĐIỂM NỔI BẬT"

**Hiện tại:** "✓ Tắt HAL I2C của ST — 100% thanh ghi I2C1 (100 kHz)"; "✓ Chạy ổn định hàng chục nghìn giao dịch (tx_err = 0)".

**Đề xuất:** "✓ Đổi tên toàn bộ ST HAL I2C V1.6.3 → myI2C, tắt module gốc (100 kHz)"; thêm "✓ Bấm reset bất kỳ lúc nào vẫn Bare-metal PASS (tự gỡ bus: xung SCL + STOP)" **chỉ khi đã thử trên mạch** (mục A.3). Giữ "hàng chục nghìn giao dịch" nếu đo lại cho kết quả tương đương.

## B.3. Slide 2 "Kiến trúc phân tầng 5 lớp"

**Hiện tại:** tiêu đề phụ "Tắt hoàn toàn HAL I2C của ST — Tự viết driver thanh ghi CMSIS và đưa lên FreeRTOS"; lớp "3. HAL myI2C: myI2C_Init • Probe • Write/_IT • Read/_IT • WriteRead/_IT, MemWrite/_IT • MemRead/_IT • myI2C_IRQHandler • Tự hồi phục lỗi"; lớp "2. THANH GHI: Truy cập trực tiếp CMSIS I2C1: CR1 • CR2 • TIMINGR ..."; ô "TẮT ST HAL ... Tắt #define HAL_I2C_MODULE_ENABLED"; chân "PB8/PB9 (AF6 Open-Drain)".

**Đề xuất:**
- Tiêu đề phụ: "Đổi tên ST HAL I2C thành myI2C, tắt module gốc và đưa lên FreeRTOS".
- Lớp 3: "myI2C (ST HAL I2C V1.6.3 đổi tên): myI2C_Init • IsDeviceReady • Master_Transmit/Receive • Mem_Write/Read (+ _IT) • EV/ER_IRQHandler • ErrorCode (AF, BERR, ARLO, OVR) và reinit". Tên hàm đúng theo `myI2C.h` thật (`[⚠️ UNVERIFIED]` các tên IRQ handler đã đổi tên).
- Lớp 2: "Thanh ghi I2C1 do thư viện ST truy cập (CR1, CR2, TIMINGR 0x30420F13, ISR, ICR, TXDR, RXDR); nhóm chỉ gọi API". Giữ phần thanh ghi như hình minh họa nhưng ghi "do thư viện truy cập".
- Thêm dòng ở lớp 1 hoặc 5: "Gỡ bus GPIO (`Demo_BusRecover`) dùng PB8/PB9 open-drain khi I2C1 chưa sở hữu chân".

**Nguồn:** `Core/Inc/myI2C_demo.h`, `Core/Src/myI2C_demo.c`; `README.md` mở đầu ("ST HAL I2C V1.6.3 đổi tên").

## B.4. Slide 4 "Tách khỏi ST HAL & Quy trình đổi tên thư viện myI2C"

**Hiện tại:** bảng "1. NGUYÊN TẮC TÁCH KHỎI ST HAL": `HAL_I2C_Init -> myI2C_Init(timing, millis) "Cài trực tiếp RCC, GPIOB AF6 OD, TIMINGR, NVIC"`; `HAL_I2C_IsDeviceReady -> myI2C_Probe / IsDeviceReady "Dò ACK 7-bit (NBYTES=0, AUTOEND=1)"`; `HAL_I2C_Master_Tx / Rx -> myI2C_Write / Read (+ _IT)`; `HAL_I2C_Mem_Write / Read -> myI2C_MemWrite / MemRead (+ _IT)`; `HAL_I2C_EV/ER_IRQHandler -> myI2C_IRQHandler() "Máy trạng thái ngắt hợp nhất + sửa Errata BERR"`. Hộp "HAI THỨ TUYỆT ĐỐI KHÔNG ĐƯỢC ĐỔI TÊN" và "QUY TRÌNH 5 BƯỚC ... (VÍ DỤ: uteI2C)".

**Đề xuất:** thay bảng bằng quy tắc đổi tên thực tế của v3 (đúng với báo cáo 4.3/4.5):

| ST HAL | myI2C |
|---|---|
| `HAL_I2C_Init` | `myI2C_Init(&hi2c1)` + `myI2C_MspInit` do nhóm viết (GPIO AF6 OD, clock, NVIC) |
| `HAL_I2C_IsDeviceReady` | `myI2C_IsDeviceReady` |
| `HAL_I2C_Master_Transmit/Receive` | `myI2C_Master_Transmit/Receive` (+ `_IT`) |
| `HAL_I2C_Mem_Write/Read` | `myI2C_Mem_Write/Read` (+ `_IT`) |
| `HAL_I2C_EV/ER_IRQHandler` | `myI2C_EV/ER_IRQHandler` `[⚠️ UNVERIFIED]` (đối chiếu tên trong `myI2C.h` thật), gọi từ `I2C1_IRQHandler` |
| `I2C_HandleTypeDef`, `HAL_I2C_ERROR_*` | `myI2C_HandleTypeDef`, `MYI2C_ERROR_*` |

Thêm dòng: "Chứng minh chỉ đổi tên: diff với file gốc ST chỉ khác comment `@file`, 1 dòng include, 2 dòng define; file .map không còn `HAL_I2C_*`." Hộp "KHÔNG ĐƯỢC ĐỔI TÊN" giữ nguyên (`I2C1_IRQHandler`, tên thanh ghi CMSIS). Quy trình 5 bước giữ nguyên.

**Nguồn:** báo cáo mục 4.3, 4.5, 7.3 (câu "Làm sao chứng minh chỉ đổi tên?"); `README.md` đầu trang.

## B.5. Slide 5 "Hệ thống Testcase"

**Hiện tại (TESTCASE NỀN):**
- "• Ghi ACK Polling dãy 5A 12 34 56 78 9A BC DE (0x20..0x27) + 0xA5 (0x28)"
- "• Đọc lại 8 byte bằng Repeated START kiểm khớp dữ liệu"
- "• Thử lỗi NACK địa chỉ trống (0x51) -> hồi phục bus gọi _IT đọc 0x5A"
- "• Chặn tham số sai (NULL) -> trả ngay MYI2C_BAD_ARG"

**Đề xuất:**
- "• Ghi theo page + ACK Polling: 2 lần ghi (0x20..0x27 và 0xA5 tại 0x28)"
- "• Đọc lại **9 byte** bằng Repeated START, kiểm khớp cả 0x28"
- "• Thử lỗi NACK địa chỉ trống (0x51) -> ErrorCode `AF` -> reinit/hồi phục bus -> gọi _IT đọc 0x5A"
- "• Chặn tham số sai (NULL) -> `HAL_ERROR` + `MYI2C_ERROR_INVALID_PARAM` (0x200)"
- Thêm: "• Khởi động: gỡ bus (xung SCL + STOP, tối đa 5 vòng) và thử lại Bare-metal 1 lần"

**Nguồn:** `Core/Src/myI2C_demo.c` (`Demo_RunBareMetal`); `tests/test_testcases.c` (TC-N1…N6, TC-B).

## B.6. Slide 6 "Kết quả Testcase Nền (Bare-Metal)"

**Hiện tại:**
- Hình 7: "Đọc 8 byte (5A 12 34 56 78 9A BC DE) -> Thử lỗi W[0x51] NACK -> Tự phục hồi đọc lại 0x5A".
- Khung UART:
  ```
  === myI2C Bare-Metal Test ===
  Scan ACK addr: 0x50
  probe=OK write=OK read=OK
  received: 5A 12 34 56 78 9A BC DE
  nack(0x51)=NACK after_err=OK invalid=BAD_ARG
  RESULT: PASS (pass=1, last_isr=0x00008011)
  Giải mã last_isr = 0x00008011:
  • bit 15 (BUSY) | bit 4 (NACKF) | bit 0 (TXE)
  -> Ghi nhận đúng NACK ở 0x51 rồi reset_peripheral() để giao dịch kế tiếp OK!
  ```

**Đề xuất:** thay khung bằng log thật từ mạch, định dạng v3 (đây là output mô phỏng, **thay bằng ảnh/log thật sau khi đo**):
```
=== myI2C Bare-Metal Test ===
Scan ACK addr: 0x50
probe=OK write=OK read=OK
received: 5A 12 34 56 78 9A BC DE
nack(0x51)=ERROR(err=0x04) after_err=OK invalid=ERROR(err=0x200) res=OK
RESULT: PASS (pass=1)
```
Giải mã mới (thay khối `last_isr`): "err=0x04 = `MYI2C_ERROR_AF` (NACK ở 0x51); err=0x200 = `MYI2C_ERROR_INVALID_PARAM` (NULL bị từ chối trước khi phát xung); after_err=OK: bus tự phục hồi (thư viện xóa NACKF, chờ STOP, State về READY)." Xóa `last_isr` và `reset_peripheral()` (không tồn tại trong v3). Sửa Hình 7 thành "Đọc 9 byte". Dòng `received:` thực tế in 8 byte (xem A.3 mục 2); nếu đổi `main` in 9 byte thì thêm ` A5`.

**Nguồn:** `Core/Src/main_user_code.c.txt` (`print_demo_report`); khối "UART gia lap" trong output `tests/run_tests.py`.

## B.7. Slide 9 "Bảng tổng kết số liệu thực nghiệm & Câu hỏi bảo vệ"

**Hiện tại (hàng Bare-Metal):** "Polling + _IT recovery | Chuẩn W/R + Sr + NAK (~1.05 ms) | RESULT: PASS (pass=1), last_isr=0x00008011 | Đọc/ghi đúng 0x5A..0xDE, NACK tự phục hồi".

**Đề xuất:** "Ghi page + ACK polling, đọc Sr, _IT | Chuẩn W/R + Sr + NAK (~1.05 ms, đo lại) | RESULT: PASS (pass=1) | Đọc/ghi đúng 0x5A..0xDE + 0xA5, NACK (AF) tự phục hồi". Bỏ `last_isr`. Hàng A–D: **giữ nguyên chỉ khi đo lại trên v3** (mục 0).

**Hiện tại (Q&A):** Q1–Q4 (USART2, TIM6, Repeated START, Task_High vs Task_Low).

**Đề xuất thêm hai câu** (nếu còn chỗ, hoặc thay bớt Q1):
- "Q5: Bấm reset giữa lúc đọc có hỏng không? Không: lúc khởi động có `Demo_BusRecover` (xung SCL + STOP, tối đa 5 vòng, open-drain), Bare-metal FAIL thì gỡ bus và chạy lại 1 lần."
- "Q6: Vì sao 100 kHz mà không 400 kHz? Xem mục A.5 của tài liệu này (câu hỏi 400 kHz): 400 kHz chỉ đạt chuẩn nhờ tSYNC, nên mặc định 100 kHz."

Sửa Q3 nếu trả lời "đọc 8 byte": đọc **9 byte**.

**Nguồn:** `tests/test_testcases.c`, `tests/prove_invariants.c` (I3).

## B.8. Slide 10 "Đóng gói Source Code, Hướng dẫn Demo & Kết luận"

**Hiện tại:**
- "File cốt lõi tự viết nằm trong Core/ (0.11 MB): Driver & ngắt: Core/Inc/myI2C.h, Core/Src/myI2C.c, Core/Src/stm32g0xx_it.c; Testcase: Core/Inc/myI2C_demo.h/.c, Core/Inc/myI2C_rtos_demo.h/.c; Khởi tạo & Log UART: Core/Src/main.c, Core/Inc/stm32g0xx_hal_conf.h"
- "Đạt được: • Hoàn thiện thư viện thanh ghi myI2C tách rời hoàn toàn ST HAL I2C."
- "Hạn chế & Hướng phát triển: • Hỗ trợ khối truyền >255 byte (CR2.RELOAD) & tích hợp truyền DMA. • Bổ sung địa chỉ 10-bit và hàm GPIO Bus Recovery (phát 9 xung SCL tự nhả SDA nếu slave bị treo)."

**Đề xuất:**
- Cấu trúc nộp: "`myI2C.c/.h` (và `myI2C_ex.c/.h`) là **ST HAL I2C V1.6.3 đổi tên**, không tính là code nhóm tự viết; phần nhóm tự viết: `myI2C_demo.c/.h`, `myI2C_rtos_demo.c/.h`, `myI2C_MspInit` trong `stm32g0xx_hal_msp.c`, các khối USER CODE của `main.c` và `stm32g0xx_it.c`". Thêm `tests/` và `verification/` (kiểm thử PC) nếu nộp kèm.
- "Đạt được": "Đổi tên toàn bộ ST HAL I2C thành myI2C, tắt module gốc, chứng minh bằng diff/.map"; thêm "Demo ổn định: bấm reset bất kỳ lúc nào vẫn Bare-metal PASS (gỡ bus xung SCL + STOP, thử lại 1 lần); kiểm thử PC: property, mutation 11/11, chứng minh bất biến I1–I5".
- **Chuyển "GPIO Bus Recovery" từ Hướng phát triển sang Đạt được** (đã làm: `Demo_BusRecover`). Bỏ khỏi hướng phát triển; giữ ">255 byte, DMA, địa chỉ 10-bit". Thêm hướng phát triển: "watchdog và kiểm tra stack (phương án C)".

**Nguồn:** `Core/Src/myI2C_demo.c`; `docs/superpowers/specs/2026-12-11-demo-on-dinh-design.md`; `README.md`.

## B.9. Các slide không cần đổi chữ (chỉ đo lại)

Slide 3 (đấu nối), 7 (A vs B), 8 (C vs D): nội dung không phụ thuộc thư viện, **giữ nguyên nếu số đo lại cho kết quả tương đương**; nếu khác thì sửa theo số mới. Footer của các slide này vẫn phải đổi theo B.1.
