# SURDEC — Hướng dẫn cho Codex

## Mục tiêu
Đồ án 2: hệ thống điều khiển công nghiệp nhúng phân tán sử dụng ESP32-S3, FreeRTOS và Modbus RTU trên RS485. Trao đổi bằng tiếng Việt. Đọc firmware, platformio.ini và đề bài thực tế trước khi sửa. Tài liệu này là bản chuyển giao ngữ cảnh hội thoại, không phải xác nhận mã nguồn đã được kiểm chứng.

## Phần cứng hiện tại
- Hai ESP32-S3, hai XY-485, L298N, động cơ GA25 12V 1:34 300 RPM, encoder Hall 11 PPR trục motor (374 xung/vòng đầu ra theo cách đếm C2 cạnh lên hiện tại; xác minh thực tế).
- Main: IN1 GPIO4, IN2 GPIO5, encoder C2 GPIO14, UART TX17 RX16.
- Remote: AHT10 và INA219 I2C SDA11 SCL12, biến trở 10k ADC GPIO1, UART TX17 RX16. INA219 shunt 0.1 ohm ở nhánh nguồn L298N.
- L298N jumper ENA và 5V-EN đang gắn theo mô tả V1; chung GND. Xác minh cấu hình thật trước khi cấp nguồn.
- Không tự ý đổi chân, mua linh kiện hoặc thay driver. Kiểm tra mức logic XY-485 và encoder trước khi nối ESP32; điện trở nối tiếp 1k không chuyển mức 5V xuống 3.3V. Kiểm tra termination/bias và chiều TX/RX theo module thật. Ngắt nguồn động cơ khi test truyền thông ban đầu.

## Firmware và giao tiếp
PlatformIO, Arduino framework, board esp32-s3-devkitc-1, monitor 115200. Main dùng PubSubClient; Remote dự kiến Adafruit AHTX0 và INA219. Tìm cấu trúc thư mục thật, không giả định tên file ngoài những gì đã xác minh.
V1: ASCII T=28.20,H=52.65,V=12.02,I=215.4,A=1.65, 9600 8N1, gửi 500ms. V2 mục tiêu Main master, Remote slave ID1, FC03, CRC16, poll 500ms, timeout 200ms, offline sau 3 lần lỗi; cấu hình UART hai đầu phải giống nhau, xem xét 8E1/8N2 theo chuẩn. Các giá trị V2 là thiết kế dự kiến, đối chiếu code.

Register map đề xuất (địa chỉ hiển thị 40001 tương ứng offset 0):
| Register | Ý nghĩa | Kiểu/scale |
|---|---|---|
|40001|Temperature|int16 x100|
|40002|Humidity|uint16 x100|
|40003|Voltage|uint16 x100|
|40004|Current mA|int16 x10|
|40005|Analog V|uint16 x1000|
|40006|Remote status|uint16|
|40007|Fault flags|uint16|
|40008|Sample counter|uint16|
Xác minh quyền đọc, đơn vị, giá trị invalid, signed decoding, CRC, exception, timeout, recovery và trạng thái VALID/STALE/INVALID.

PID V1 theo trao đổi: chu kỳ 100ms, Kp .85 Ki 1.60 Kd .02, PWM signed ±255, RPM signed ±300, ramp PWM 15/100ms, filter .65 cũ + .35 mới, integral clamp ±160, dead zone 55. Kiểm tra code trước khi sử dụng các thông số này. Encoder hiện suy luận chiều từ PWM; C1 là nâng cấp tùy chọn, chưa nối xác nhận.

MQTT: broker.hivemq.com TCP1883, web WSS8884 /mqtt (WS8000 nếu phù hợp); topic tung_esp32s3_rs485/telemetry và /control. Lệnh STOP, PWM:signed, RPM:signed. Telemetry V1: volt,curr,enc,temp,hum,adc,target_rpm,real_rpm,target_pwm,real_pwm,rs485; kiểm tra schema V2 thật. Web https://surdec.github.io/surdec/ dùng MQTT.js, Chart.js. Broker công cộng không an toàn cho điều khiển thực tế; không gửi lệnh motor tự động. Không ghi mật khẩu Wi-Fi vào tài liệu hoặc commit.

## Yêu cầu các giai đoạn sau
Main: MotorControlTask, ModbusTask, FaultMonitorTask, WiFi/TelemetryTask, SupervisorTask. Remote: SensorTask, ModbusServerTask, HealthMonitorTask. Thiết kế priority, period, queue/mutex, watchdog; mạng không được block motor loop; đo jitter, deadline miss. Fault encoder, overcurrent, timeout, sensor, communication, stall; INIT READY RUN FAULT SAFE_STATE; recovery có kiểm soát, không tự khởi động lại; PID local tiếp tục khi mất Wi-Fi nếu an toàn. Nút nhấn thường chỉ STOP/reset phần mềm, không phải E-stop độc lập. Dashboard hiển thị lỗi, PID error, Wi-Fi và trend. Đo rise time, settling time, overshoot, steady-state error; so sánh PWM/PID khi có tải, stress test. Báo cáo LaTeX theo mẫu giảng viên; đọc đề bài gốc để xác nhận đầy đủ.

## Quy tắc làm việc
Đọc code trước, báo khác biệt với tài liệu, sửa từng giai đoạn, build hai node và ghi kết quả thật. Không tuyên bố upload/test phần cứng thành công khi chưa có bằng chứng. Không tự upload, chạy motor hoặc thay đổi wiring nếu chưa được người dùng đồng ý. Giữ thay đổi nhỏ, cập nhật PROJECT_STATUS.md sau mỗi mốc.
