> Đã thay bằng docs/superpowers/plans/2026-12-11-demo-on-dinh.md

# EGM Lite Checklist: myI2C v3, tối ưu an toàn + làm cứng kiểm thử

Phạm vi: Phương án B trong [egm_lite_alternatives.md](egm_lite_alternatives.md). Chỉ sửa code nhóm.
Thư viện `myI2C.c/.h` (ST HAL đổi tên) giữ nguyên.

## Thay đổi code sản phẩm

- [ ] [Core/Src/myI2C_demo.c:204-221](Core/Src/myI2C_demo.c) `wait_write_done()`: không dựa vào
  bit `AF` nữa. Coi EEPROM là "đang ghi nội" khi `IsDeviceReady` trả `HAL_ERROR` **và** không có
  `BERR`/`ARLO`/`OVR` (`(err & (BERR|ARLO|OVR)) == 0`). Dừng ngay khi gặp lỗi bus thật hoặc khi
  hàm trả `HAL_BUSY`. Lý do: ST HAL `IsDeviceReady` có thể báo `TIMEOUT` thay vì `AF` khi bị NACK
  (`[⚠️ UNVERIFIED]` ở dưới). Cách này đúng với cả hai hành vi.
- [ ] [Core/Inc/myI2C_demo.h](Core/Inc/myI2C_demo.h): thêm mặt nạ `DEMO_I2C_BUS_FAULT`, dựng từ các
  mã lỗi `MYI2C_ERROR_BERR/ARLO/OVR` (giá trị ST: `0x01/0x02/0x08`).
- [ ] [Core/Src/myI2C_demo.c:138](Core/Src/myI2C_demo.c) `Demo_MemRead_IT_Wait`: chặn thêm
  `buf == NULL`, `len == 0` và `mem_addr + len > 256`. Lý do: trước đây đây là bất biến ngầm, việc
  đọc quay vòng sẽ trả về dữ liệu sai chỗ mà không báo lỗi. Các lời gọi hiện tại (0x20 + 9, 0x28 + 1)
  vẫn nằm trong giới hạn.

## Mock / stub (khớp với thư viện thật)

- [ ] [tests/mock/myI2C.h](tests/mock/myI2C.h) và [verification/stub/myI2C.h](verification/stub/myI2C.h):
  thêm `MYI2C_ERROR_BERR 0x01`, `ARLO 0x02`, `OVR 0x08`, `TIMEOUT 0x20` (giá trị của ST HAL).
- [ ] [tests/sim.c:150-158](tests/sim.c) `myI2C_IsDeviceReady`: thêm `sim.ready_err`, mã lỗi được
  gán khi bị NACK (mặc định `TIMEOUT`, giống ST). Thêm `sim.bus_fault` để giả lập lỗi `BERR`.

## Property test mới

- [ ] [tests/test_properties.c](tests/test_properties.c) **P2b**: chạy lại P2 với cả hai mã lỗi NACK
  (`AF` và `TIMEOUT`). Kết quả phải giống nhau. Ca này phải **FAIL** trên code chưa sửa: đó là bằng
  chứng cho lỗi P0.
- [ ] **P2c**: gặp lỗi bus `BERR` khi đang hỏi trạng thái thì `Demo_EepromWrite` trả lỗi ngay, không hỏi
  lại (đếm số lần gọi `IsDeviceReady` ≤ 1 sau khi lỗi xuất hiện).
- [ ] **P1c**: `Demo_MemRead_IT_Wait` với `buf = NULL`, `len = 0`, `addr + len > 256` trả `HAL_ERROR` và
  không khởi động giao dịch (`sim.it_started == 0`).

## Mutation test (chứng minh "bug đã sửa thì test bắt được")

- [ ] Tạo [tests/mutation_test.py](tests/mutation_test.py): chép `myI2C_demo.c`/`.h` vào `build/mut/`,
  áp từng đột biến bằng thay chuỗi, biên dịch và chạy `test_properties.c`. Mỗi đột biến phải làm test
  **FAIL**. Không sửa file gốc. Danh sách đột biến:
  1. bỏ `Demo_EepromChunk` (ghi cả `len` một lần, không chia page)
  2. `Demo_MsToTicks` → `pdMS_TO_TICKS`
  3. bỏ lời gọi `ulTaskNotifyTake(pdTRUE, 0U)` dọn notification sau khi đọc xong
  4. bỏ guard `it_done != 0U` trong `it_finish`
  5. bỏ `DeInit/Init` khi timeout
  6. `wait_write_done` bỏ điều kiện dừng khi gặp lỗi bus
  7. bỏ kiểm tra `addr + len > 256` trong `Demo_EepromWrite`
  8. bỏ kiểm tra tham số mới của `Demo_MemRead_IT_Wait`
- [ ] [tests/run_tests.py](tests/run_tests.py): gọi `mutation_test.py` và in tỷ lệ đột biến bị bắt.

## Tài liệu

- [ ] [README.md](README.md): thêm bảng **truy vết bug → property/đột biến/kiểm trên mạch**, cập nhật số
  dòng code và thời gian P3 nếu thay đổi, ghi lại kết quả mutation test.

## Lệnh kiểm chứng

```powershell
python tests\run_tests.py
python verification\verify_build.py
```

Cả hai phải báo PASS. Mutation test phải bắt đủ 8/8 đột biến.

## Rủi ro / thử nghiệm hoãn / loại trừ

- `[⚠️ UNVERIFIED]` Mã lỗi thật mà `myI2C_IsDeviceReady` (ST HAL G0 V1.6.3) gán khi bị NACK: không có
  source trong máy. Thay đổi ở `wait_write_done` được thiết kế để đúng với cả `AF` lẫn `TIMEOUT`, nên rủi
  ro còn lại chỉ là trường hợp thư viện báo một mã thứ ba. Cách xác minh: grep `myI2C.c` trong project
  `myI2C_Test`, hoặc chạy TC-03 trên mạch (`myI2C_demo.pass == 1`).
- `[⏳ ACK]` Thời gian P3 và R(Task_High) của I4 là số liệu từ mô hình. Phải đo lại trên NUCLEO-G0B1RE
  bằng logic analyzer (D7/D8) sau khi nạp code.
- `[⏳ ACK]` Chạy thật đa luồng `myI2C_rtos_demo.c` (Phương án C): loại khỏi phạm vi, chỉ kiểm bằng
  biên dịch `-Werror`.
- Loại trừ (đã thống nhất): không đổi thư viện myI2C; không đuổi theo mục tiêu "100×" hay "xóa 50%"
  bằng cách bỏ các lớp bảo vệ; không mô phỏng SDA bị kẹt hay cấu hình NVIC/CubeMX.

---

### 🔍 Assumption Lifecycle Legend:

- `[⚠️ UNVERIFIED]`: Hợp đồng bên ngoài chưa kiểm chứng được. Cần bằng chứng không thể chối cãi để xác nhận.
- `[⏳ ACK]`: Giả định đã được chấp nhận. Chưa có bằng chứng thực tế; rủi ro được chấp nhận và một thử
  nghiệm kiểu hộp đen đã được lên lịch bắt buộc.
