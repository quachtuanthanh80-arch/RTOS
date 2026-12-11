## Alternatives Considered

> **BLUF:** Khuyến nghị **Phương án B**: giữ nguyên code sản phẩm, chỉ làm cứng bộ kiểm thử
> (mock đúng hợp đồng thư viện thật, mutation test, bảng truy vết lỗi → property). Bộ test hiện
> tại PASS hết nhưng chạy trên mock có thể "dễ dãi" hơn thư viện thật, nên PASS chưa chứng minh
> được gì cho mạch. Đánh đổi: tốn thêm ~3 file test, không đổi số dòng code nhóm.

### A. Chỉ kiểm chứng lại các tuyên bố trong README (báo cáo, không sửa gì)

- Chạy lại `tests/run_tests.py`, `verification/verify_build.py`, đối chiếu từng con số README.
- Ưu: nhanh, không động vào repo. Nhược: kế thừa nguyên điểm mù của mock (xem B1),
  nên kết luận "đạt yêu cầu" có thể sai trên mạch thật.

### B. Làm cứng bộ kiểm thử (khuyến nghị)

1. **Hợp đồng mock ↔ thư viện thật:** mock `myI2C_IsDeviceReady` hiện đặt `ErrorCode = AF` khi
   NACK; ST HAL gốc (theo trí nhớ, chưa kiểm) đặt `HAL_I2C_ERROR_TIMEOUT` sau khi hết số lần thử.
   Nếu đúng vậy, `wait_write_done()` trả lỗi ngay lần hỏi đầu → `Demo_EepromWrite` hỏng trên
   mạch dù P2/P3 PASS. Sửa mock theo source thật + thêm test hợp đồng.
2. **Mutation test:** cố ý làm hỏng từng chỗ đã sửa (bỏ dọn notification, bỏ chia page,
   đổi `Demo_MsToTicks` về `pdMS_TO_TICKS`, bỏ kiểm `AF`…) và xác nhận test bắt được từng lỗi.
   Đây là bằng chứng duy nhất cho yêu cầu "mọi bug đã sửa thành property test".
3. **Bảng truy vết bug → property:** liệt kê đủ lỗi từng sửa (README, AUDIT-REPORT, FAQ 7.3,
   `extern hi2c1`, torn read, `I2C1SEL`, `configTICK_RATE_HZ`), đánh dấu cái nào có test, cái
   nào chỉ kiểm được trên mạch.

### C. Mô phỏng RTOS đầy đủ trên PC (FreeRTOS POSIX/Win32 port)

- Chạy thật `myI2C_rtos_demo.c` 4 kịch bản trên port Win32, đo đảo ngược ưu tiên.
- Ưu: phủ phần README thừa nhận chưa test. Nhược: lớn (cần kernel FreeRTOS, mock ISR
  bất đồng bộ), vượt quá phạm vi "lite"; I4/I5 đã có mô hình RTA thay thế.
