# Thiết kế: demo myI2C v3 ổn định trên mạch (hướng B)

Kích thước: thay đổi nhỏ, nên đây là bản thiết kế ngắn.

## Mục đích

Demo trên NUCLEO-G0B1RE + AT24C02 phải chạy được ngay, không hỏng giữa chừng, kể cả khi bấm
reset bất cứ lúc nào. Chỉ sửa code nhóm. Thư viện `myI2C` (ST HAL đổi tên) giữ nguyên.

## Mục tiêu

1. **Ghi EEPROM không phụ thuộc vào mã lỗi NACK.** `wait_write_done` sẽ hỏi lại khi
   `IsDeviceReady` trả `HAL_ERROR` mà không có lỗi bus thật (`BERR`/`ARLO`/`OVR`), bất kể thư viện
   báo `AF` hay `TIMEOUT`. Gặp lỗi bus thật hoặc `HAL_BUSY` thì dừng ngay.
2. **Tự gỡ bus kẹt.** Thêm hàm mới `Demo_BusRecover()`:
   - Chuyển PB8 (SCL) và PB9 (SDA) sang GPIO **open-drain**.
   - Phát tối đa 9 xung SCL, dừng sớm khi SDA đã lên mức 1.
   - Phát một lệnh STOP (SDA từ 0 lên 1 trong khi SCL đang ở mức 1).
   - Trả `HAL_OK` nếu cả hai đường đều ở mức 1, ngược lại trả `HAL_ERROR` (thiếu điện trở kéo lên
     hoặc chập dây).

   Hàm được gọi ở ba chỗ:
   - trong `main`, trước `MyI2C1_Init()`;
   - trong nhánh timeout của `Demo_MemRead_IT_Wait`, sau `DeInit` và trước `Init`;
   - trong `main`, khi Bare-metal FAIL: gỡ bus, khởi tạo lại, chạy lại **một lần**. Lần chạy lại vẫn
     FAIL thì nhấp nháy LED như hiện tại.
3. **Chặn tham số sai** trong `Demo_MemRead_IT_Wait`: `buf == NULL`, `len == 0`,
   `mem_addr + len > 256`.
4. **Bằng chứng trên PC:**
   - Mock trả lỗi NACK giống ST (`TIMEOUT`).
   - Mock GPIO mô phỏng AT24C02 giữ SDA ở mức 0 với mọi số bit còn dở (0..8).
   - Property test mới:
     - gỡ bus luôn thành công trong ≤ 9 xung và kết thúc bằng STOP;
     - ghi EEPROM đúng với cả `AF` lẫn `TIMEOUT`;
     - gặp lỗi bus thì dừng ngay.
   - Mutation test để chứng minh test bắt được từng lỗi cũ nếu nó quay lại.
   - `verify_build.py` vẫn PASS.

## Không làm

Không thêm watchdog. Không kiểm tra stack. Không đổi cấu hình CubeMX (`.ioc`). Không đổi tốc độ bus
hay các số đo kịch bản A–D.

## Phải tránh

- **Không bao giờ đẩy SCL/SDA lên mức 1 kiểu push-pull.** Chỉ dùng open-drain: nhả chân ra và để điện
  trở kéo lên làm việc. Đẩy chủ động có thể chập với slave đang kéo xuống.
- Không gỡ bus khi I2C1 còn đang giữ chân (phải `DeInit` trước).
- Đường chạy bình thường không được chậm đi. Gỡ bus chỉ chạy lúc khởi động và khi có lỗi, nên không
  làm lệch số đo của kịch bản C/D.

## Các hướng đã cân nhắc

- **A, sửa tối thiểu:** ít code, nhưng nếu bấm reset giữa lúc đọc thì vẫn phải rút nguồn.
- **B, A cộng tự gỡ bus (đã chọn):** xử lý đúng hai lỗi hay gặp nhất khi demo, khoảng 30 dòng, không
  đổi CubeMX.
- **C, B cộng watchdog và kiểm tra stack:** phải đổi CubeMX, mạch có thể tự reset trước mặt người chấm,
  số đo có thể bị ảnh hưởng.

## Để người làm tự quyết

- Độ dài nửa chu kỳ xung SCL khi gỡ bus: dùng vòng lặp trễ, miễn ≥ 5 µs. Chậm hơn vẫn an toàn vì
  AT24C02 không có giới hạn tần số tối thiểu.
- Tên và vị trí cụ thể của mock GPIO trong `tests/`.
- Cách bổ sung các hàm GPIO HAL vào `verification/stub/` để biên dịch được.

## Kiểm tra trên mạch (sau khi nạp)

1. Bấm reset liên tục khoảng 20 lần, trong đó có những lần bấm đúng lúc kịch bản B đang đọc. Lần nào
   khởi động lại cũng phải ra `Bare-metal PASS`.
2. Đo lại D7/D8 bằng logic analyzer. Số đo của kịch bản C/D phải không đổi so với bản báo cáo.
