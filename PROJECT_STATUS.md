# SURDEC — Tiến độ chuyển giao

## Hiện tại
Đang chuẩn bị test giai đoạn 1 (Modbus RTU). V1 đã được mô tả trong hội thoại; V2 được đề xuất, chưa xác minh nội dung firmware hay kết quả build/upload/test thực tế. Người dùng đã có Codex trên VS Code, có sẵn tụ và nút nhấn, muốn giữ nguyên phần cứng nếu an toàn.

Ngày 04/12/2026, PlatformIO báo build thành công cho `main_node` và `remote_node`. Đã tạo cấu hình IntelliSense cho cả hai project. Remote đã cài Adafruit AHTX0 2.0.6 và Adafruit INA219 1.2.3. Chưa xác nhận upload hoặc kiểm thử phần cứng.

## Lộ trình
1. Modbus RTU — đang chuẩn bị kiểm thử.
2. FreeRTOS 5 task Main + 3 task Remote.
3. Fault management, state machine và recovery an toàn.
4. Web dashboard SCADA.
5. Kiểm thử PID, timing, fault và stress.
6. Báo cáo LaTeX.

## Checklist giai đoạn 1
- [x] Build Remote
- [x] Build Main
- [ ] Upload Remote
- [ ] Upload Main
- [ ] RS485 ONLINE
- [ ] Transaction counter tăng (nếu firmware có)
- [ ] CRC error = 0 trong điều kiện bình thường
- [ ] Timeout = 0 trong điều kiện bình thường
- [ ] Nhiệt độ và độ ẩm hợp lý
- [ ] Điện áp và dòng điện hợp lý
- [ ] Xoay biến trở, ADC thay đổi
- [ ] Ngắt RS485 có kiểm soát, báo OFFLINE
- [ ] Nối lại RS485, tự phục hồi truyền thông ONLINE (không đồng nghĩa tự chạy motor)
- [ ] Recovery counter tăng nếu có
- [ ] PWM thuận
- [ ] PWM ngược
- [ ] PID 100 RPM
- [ ] PID 150 RPM
- [ ] PID 200 RPM
- [ ] STOP

## Bước tiếp theo cho Codex
Đọc cây thư mục, AGENTS.md, firmware hai node, platformio.ini, dashboard và đề bài nếu có. Đối chiếu GPIO, Modbus register map và UART, kiểm tra khả năng build. Báo sai khác và lỗi trước khi sửa. Không tự chuyển sang giai đoạn 2. Không tự nạp code hay điều khiển motor. Ghi kết quả test thực tế, không đánh dấu checklist dựa trên giả định.

## IntelliSense VS Code (04/12/2026)

Đã bỏ ba đường dẫn SDK ESP32-S3 không tồn tại khỏi cấu hình IntelliSense của mỗi node. Đã kiểm tra các đường dẫn còn lại và chạy thành công PlatformIO build cho Main Node và Remote Node.

## Log qua USB CDC (04/12/2026)

Đã bật USB CDC khi khởi động cho Main Node và Remote Node. PlatformIO build thành công cả hai node. Chưa nạp firmware mới hoặc xác nhận log qua USB trên phần cứng.

Sau khi xác nhận lại cổng của từng board, đã nạp và xác minh flash Main COM7 và Remote COM9. Đã đọc được log USB CDC từ Main với trạng thái RS485:OFF tại thời điểm kiểm tra. Chưa xác nhận log khởi động Remote.

## Chẩn đoán RS485

Đã build và nạp bản có bộ đếm qua USB (Main COM7, Remote COM9). Quan sát Main TX=75, Timeout=74, CRC=0, Exception=0; Remote rx_bytes=0, rejected=0, replies=0. Chưa xác định điểm mất tín hiệu vật lý trên chiều Main → Remote.

Ảnh monitor sau khi kiểm tra dây cho thấy RS485:ON và số phản hồi Remote tăng đều. Đã thêm hiển thị độ ẩm vào log USB của Main và build thành công. Chưa nạp bản thay đổi log này.

## Kết quả kiểm thử giai đoạn 1 (04/12/2026)

- Mục 1 và 2 PASS theo xác nhận của người dùng. Main COM7, Remote COM9.
- Mục 3 PASS kiểm tra chức năng. ADC tăng từ 0 lên khoảng 3,3 V. Dashboard hiển thị AHT10 29,7 °C và 36,8% RH. INA219 báo 0,55 V và 0,0 mA khi ngắt nguồn 12 V, 12,15 V và 26,3 mA khi cấp nguồn.
- Mục 4 PASS theo ảnh monitor. Main chuyển RS485:OFF khi Remote mất nguồn và tự trở lại RS485:ON tại TX 1308. Timeout giữ ở 17 sau phục hồi, CRC=0. Remote trả lời lại, bộ đếm replies tăng từ 6 lên 10.
- Mục 5 đạt theo log điều khiển. PWM thuận 80/80, tốc độ khoảng 56–75 RPM. STOP đưa PWM và RPM về 0, dòng sau dừng khoảng 25–28 mA. PWM ngược -80/-80 có xung encoder, tốc độ hiển thị khoảng -56 đến -66 RPM; dấu suy ra từ PWM, cần đối chiếu chiều quay trục bằng quan sát.
- Mục 6: PID 100 RPM đạt 100,9–101,5 RPM ở hai mẫu cuối. PID 150 RPM đạt 151,0 RPM ở mẫu cuối, PWM 233/255. PID 200 RPM không đạt mức đặt, tốc độ khoảng 156,6–159,9 RPM khi PWM bão hòa 255/255; RS485 ONLINE, Timeout giữ 17 và CRC=0. Các ảnh xác nhận đáp ứng chức năng, chưa đo độ ổn định dài hạn.

- Thử lại PID 200 RPM: tốc độ đo vượt mức đặt, đạt 201,4 rồi lên 238,4 RPM (+19,2%) trong đoạn log. PWM giảm từ 255 xuống 189/255. Chưa thấy tốc độ ổn định quanh 200 RPM; khác với lần trước dừng ở khoảng 157–160 RPM khi PWM tối đa. RS485 giữ ON, Timeout=17, CRC tăng từ 0 lên 1.

## Giai đoạn 2 — FreeRTOS

- Main: MotorControl (100 ms, core 1, priority 3), Modbus (mỗi tick, core 1, priority 2), WiFiTelemetry (20 ms giữa các lượt xử lý, core 0, priority 1), FaultMonitor (100 ms, core 0, priority 1), Supervisor đọc lệnh USB (20 ms, core 0, priority 1). WiFiTelemetry sở hữu MQTT. MotorControl nhận lệnh qua queue và dùng thời gian đo thực tế cho encoder và PID.
- Remote: Sensor (500 ms, core 0, priority 1), ModbusServer (mỗi tick, core 1, priority 2), HealthMonitor (2 giây, core 0, priority 1). Cảm biến, trạng thái Modbus và dữ liệu điều khiển được chia sẻ qua queue bản ghi.
- Main báo JitterMax (độ lệch chu kỳ lớn nhất, µs) và Missed (số chu kỳ đầy đủ bị bỏ lỡ). FaultMonitor hiện báo chuyển trạng thái RS485 và chu kỳ bị bỏ lỡ.
- PlatformIO build và nạp USB thành công Main COM7, Remote COM9. Quan sát 12 giây khi PWM=0 và nguồn động cơ ngắt: Main RS485:ON, TX 49→72, Timeout giữ 9, CRC=0, Exception=0; JitterMax=344 µs, Missed=0. Remote replies 32→52, rejected=0. Đọc được T=29,2 °C, H khoảng 36%. Chưa kiểm thử motor hoặc tải mạng trên firmware giai đoạn 2.
- Kiểm thử khi động cơ chạy, theo ảnh monitor: lệnh PID 200 RPM, tốc độ khoảng 159,7–163,9 RPM khi PWM=255/255 (Main TX 116–126). RS485 ON, Timeout=0, CRC=0, Exception=0, Remote rejected=0 và replies tiếp tục tăng. JitterMax tích lũy giữ 597 µs như trước khi chạy, Missed=0. Mốc 200 RPM chưa đạt trong lần thử này. Đã thử gián đoạn và phục hồi mạng ở lượt riêng khi ngắt nguồn động cơ (xem kết quả dưới).
- Bài thử gián đoạn 4G của hotspot SURDEC PASS khi nguồn 12 V ngắt. Trong lúc tắt 4G, Main RS485:ON, TX tăng 101→120, Timeout=0, CRC=0, Missed=0 và JitterMax giữ 337 µs. Khi khôi phục mạng, log xác nhận Wi-Fi kết nối lại, các bộ đếm không tăng lỗi và người dùng xác nhận dashboard online trở lại.

## Giai đoạn 3 — Trạng thái và phục hồi lỗi

- Main dùng INIT → READY → RUN và FAULT → SAFE_STATE. STOP hoặc lỗi kích hoạt đưa PWM về 0 ở lượt điều khiển kế tiếp; lỗi được chốt. Phục hồi cần nhấn r tại COM7 khi dữ liệu hợp lệ và encoder đã dừng, sau đó mới gửi lệnh chạy mới.
- Mã lỗi: 0x01 Modbus mất kết nối hoặc dữ liệu cũ, 0x02 cờ lỗi cảm biến, 0x04 không có xung encoder trong 1 giây khi |PWM| từ 80 trở lên, 0x08 quá dòng (chưa bật), 0x10 vòng điều khiển bỏ lỡ chu kỳ khi đang RUN. Không có xung có thể do kẹt trục hoặc mất tín hiệu encoder. Ngưỡng PWM và thời gian cần xác nhận trên board.
- MOTOR_OVERCURRENT_LIMIT_MA mặc định 0 vì chưa xác định ngưỡng dòng an toàn. INA219 lấy mẫu mỗi 500 ms, nên nếu bật ngưỡng firmware, nó chỉ giám sát theo mẫu.
- Serial và MQTT có trạng thái và mã lỗi. PlatformIO build thành công cả Main lẫn Remote. Đã nạp giai đoạn 3 lên Main COM7. Xác nhận khởi động State:READY, Fault:0x00, PWM 0/0, RS485:ON, Timeout=0, CRC=0, Missed=0. PASS bài thử chốt lỗi truyền thông và phục hồi khi nguồn motor 12 V ngắt: rút Remote dẫn đến SAFE_STATE/0x01; cắm lại tại TX:192 khôi phục RS485:ON nhưng vẫn khóa PWM 0/0; nhấn r tại TX:252 đưa hệ về READY/0x00, PWM 0/0. Timeout giữ 69 sau phục hồi, CRC=0. Ở mẫu đầu sau khi Remote khởi động, Serial in mã dữ liệu cảm biến chưa hợp lệ thành số đo; mẫu kế tiếp trở lại bình thường. Chưa thử mất encoder hoặc dừng do lỗi khi động cơ đang quay.
- Bài thử mất xung giả lập khi ngắt nguồn 12 V PASS: PWM 80/80, encoder 0/s, Main chốt lỗi 0x04, đưa PWM về 0/0 và phục hồi READY bằng r. Một lần thử sau Remote vẫn trả lời RS485 nhưng cả hai cảm biến trả mã không hợp lệ, nên r bị từ chối. Đã build và nạp log chẩn đoán vào Remote COM9. Kết quả: AHT10 INIT_FAIL, INA219 INIT_FAIL, ADC OK, sample 28→36, replies 28→36, rejected=0. Cần kiểm tra nguồn và đường I²C chung trước khi reset Main.
- Đã nạp thử Remote COM9 bằng firmware trước khi thêm log định kỳ cảm biến; Main vẫn chạy giai đoạn 3. Sau lần nạp, Main ghi RS485 ON, READY/0x00, PWM 0/0, T 28,5 °C, H 35,9%, U 0,55 V khi 12 V ngắt. Mã nguồn Remote vẫn giữ log chẩn đoán để dùng khi cần; firmware đang trên board là bản cũ. Lần thử này chưa xác định nguyên nhân hai cảm biến từng INIT_FAIL.
- Bài rút Remote khi motor đang chạy: log xác nhận Main khóa SAFE_STATE/0x01, PWM và RPM về 0. Khi cắm lại, RS485:ON từ TX:1114 và khóa vẫn giữ. Sau thao tác r, tại TX:1193 Main về READY/0x00, PWM 0/0, CRC=0, Missed=0. Chưa có xác nhận bằng mắt về thời điểm trục dừng. Thử quá dòng vẫn để mở vì chưa có ngưỡng đã xác minh.

## Giai đoạn 4 — Dashboard SCADA

- Dashboard đọc motor_state/motor_fault, hiển thị trạng thái và nguyên nhân lỗi, sai lệch PID và các bộ đếm Modbus.
- Chỉ cho gửi lệnh chạy khi dữ liệu mới và hợp lệ, RS485 online, Main READY/RUN và không có lỗi. Nút STOP vẫn gửi được khi trình duyệt còn kết nối MQTT. Reset giữ thao tác r qua COM7. Đổi thanh trượt hoặc chế độ chỉ chọn mức, người dùng bấm nút quay để áp dụng.
- Dữ liệu hết hạn và cảm biến báo lỗi hoặc ngoài miền hợp lệ hiển thị dấu gạch. Giữ số đo hợp lệ từ cảm biến còn hoạt động.
- Kiểm tra JavaScript với telemetry và broker giả lập đạt: READY, khóa SAFE_STATE, STOP, dữ liệu lỗi/cũ, gói retained và mất kết nối. Đã mở bản HTML trên máy; chưa kiểm thử giao diện từ telemetry thật sau thay đổi và chưa xuất bản GitHub Pages.
- Đã thêm nút Xác nhận xóa lỗi bằng MQTT RESET. Main dùng cùng điều kiện phục hồi như r trên COM7; yêu cầu đủ điều kiện chỉ đưa về READY/PWM=0. Kiểm tra giao diện giả lập và build Main thành công. Chưa nạp Main hoặc xuất bản dashboard có nút mới.
- Đã nạp firmware MQTT RESET vào Main COM7 và mở dashboard cục bộ. Log khởi động xác nhận RS485:ON, READY/0x00, PWM 0/0. Người dùng xác nhận nút Xác nhận xóa lỗi trên dashboard hoạt động trên board. Kiểm thử RESET qua giao diện: PASS theo xác nhận người dùng.

## Giai đoạn 5 — Kiểm thử PID (05/12/2026)

- PID đặt 100 RPM: đồ thị cho thấy tốc độ tăng từ 0 và dao động quanh mức đặt. Mẫu được trỏ là 95,5 RPM; mẫu mới nhất hiển thị 105,1 RPM (sai lệch +5,1 RPM), PWM 126/255. Chưa xác định đỉnh, thời gian đạt 90 RPM, dải 5 giây cuối hoặc bộ đếm lỗi từ ảnh này.
- Log COM7 PID 100 RPM: mẫu đầu trên 90 RPM là 91,0 tại TX:1434, sau 4 khoảng log 500 ms kể từ mẫu đầu sau lệnh (ước tính 2–2,5 giây từ lúc nhận lệnh). Đoạn khoảng 5 giây cuối TX:1441–1451 nằm trong 96,1–102,5 RPM. Đỉnh trong ảnh COM7 là 103,0 RPM; ảnh dashboard riêng ghi nhận mẫu 105,1 RPM. RS485 ON, Timeout giữ 52, CRC=0, Exception=0, Missed=0, JitterMax tích lũy 497 µs.
- STOP sau lượt PID 100 RPM: tại TX:1558 tốc độ 102,7 RPM, PWM 125/125. Sau STOP, PWM về 0/0 ngay ở mẫu kế tiếp (TX:1559), tốc độ hiển thị 25,7 → 3,0 → 0,0 RPM tại TX:1561. Main về READY/0x00, RS485 ON, Timeout giữ 52, CRC=0, Missed=0.
- PID 150 RPM: mẫu đầu trên 135 RPM là 136,2 tại TX:2068, ước tính 2,5–3 giây từ lệnh. Trong khoảng 5 giây TX:2070–2080, tốc độ 145,1–151,4 RPM và PWM 220–233/255. Trước STOP tại TX:2092, tốc độ 150,4 RPM. Sau STOP, PWM 0/0 ngay tại TX:2093, có một mẫu bất thường 204,8 RPM với Enc 1910/s, sau đó 24,4 → 2,8 → 0 RPM. Không tính mẫu sau STOP vào vượt tốc khi bám mức 150 RPM; chưa xác định nguyên nhân. Timeout giữ 52, CRC=0, Exception=0, Missed=0, JitterMax 497 µs.
- PID 200 RPM: PWM chạm 255/255 từ TX:2558, sau khoảng 2–2,5 giây tính từ lệnh theo nhịp log 500 ms. Khi bão hòa, tốc độ 169,4–180,1 RPM trong đoạn COM7 TX:2558–2572; sai lệch thiếu 19,9–30,6 RPM. Mẫu đầu đạt 90% là 180,1 RPM tại TX:2564 (ước tính 5–5,5 giây từ lệnh), sau đó lại dưới 180 RPM. Chưa đạt mức đặt trong lượt này. RS485 ON, Timeout giữ 52, CRC=0, Exception=0, Missed=0, JitterMax 497 µs. Dashboard xác nhận PWM và RPM về 0 sau STOP.
- Lượt PWM không tải, mức cố định 125/255: TX:3047–3057 (khoảng 5 giây) ghi 80,4–81,9 RPM, dòng 53,7–122,8 mA. Dashboard ghi một mẫu 80,9 RPM; 147,1 RPM là giá trị quy đổi của chế độ PWM. RS485 ON, Timeout giữ 52, CRC=0, Missed=0, JitterMax 497 µs. Mức PWM 125 chưa cho tốc độ nền gần 100 RPM trong lượt này.
- So sánh không tải gần 100 RPM: PWM cố định 150/255 cho 95,8–97,8 RPM và 59,6–107,6 mA trong đoạn khoảng 5 giây TX:3235–3245. Dashboard ghi mẫu 97,0 RPM. RS485 ON, Timeout giữ 52, CRC=0, Missed=0, JitterMax 497 µs.
- Lượt đối chiếu PID 100 RPM không tải: TX:3645–3655 (khoảng 5 giây) đo 98,5–100,5 RPM, PWM tự điều chỉnh 154–156/255 và dòng 47,2–106,7 mA. RS485 ON, Timeout giữ 52, CRC=0, Missed=0, JitterMax 497 µs. Đồ thị ghi PWM và RPM về 0 sau STOP. So với PWM cố định 150/255 (95,8–97,8 RPM), PID bám gần 100 RPM hơn trong hai đoạn được đo. Chưa so sánh khi thay đổi tải.
- Giai đoạn 5, gián đoạn 4G: xác nhận ít nhất một lượt phục hồi. Sau khi bật lại, COM7 RS485 ON, TX 4069→4092, READY/PWM 0, JitterMax giữ 497 µs, Missed=0, Timeout giữ 52, CRC=0. Người dùng xác nhận ADC trên dashboard tăng khi xoay biến trở. Người dùng xác nhận hai lượt còn lại cho kết quả tương tự. Bài thử lặp 3 lượt PASS theo xác nhận người dùng; các số đo COM7 kể trên lấy từ ảnh của lượt có minh chứng.
- Thử lại PID 200 RPM không tải lúc khoảng 14:06: PWM chạm 255/255 ở TX:5205 và giữ đến hết log. Trong khoảng 5 giây TX:5213–5223, tốc độ 162,2–168,4 RPM, thấp hơn mức đặt 31,6–37,8 RPM. RS485 ON, Timeout giữ 52, CRC=0, Missed=0 và JitterMax=498 µs. Dashboard xác nhận PWM và RPM về 0 sau STOP. Mốc 200 RPM tiếp tục chưa đạt trong lượt này.

- Theo quyết định của người dùng, bỏ qua bài thay đổi tải cơ học trong đợt thử này. Đề có yêu cầu kiểm thử thay đổi tải và so sánh PWM/PID dưới cùng điều kiện tải; kết quả hiện có chỉ ở điều kiện không tải. Trạng thái: chưa kiểm thử có tải.

- Kiểm thử truyền thông 14:16–14:31 ngày 05/12/2026 (khoảng 15 phút theo ảnh): TX 6417→8164 (+1747 truy vấn); Timeout giữ 52, CRC=0, Exception=0, Missed=0; JitterMax tích lũy 498→499 µs. Hai ảnh đều có RS485:ON, READY/0x00, PWM=0 và điện áp nhánh động cơ khoảng 12,3 V. Kết quả đạt theo bộ đếm COM7; người dùng xác nhận ADC trên dashboard thay đổi khi xoay biến trở ở cuối lượt. Bài thử 15 phút PASS.

- Đã chỉnh dashboard cục bộ sang giao diện sáng, bố trí nút điều khiển trước đồ thị và gom cập nhật đồ thị vào một khung hình. Kiểm tra giả lập đạt cho telemetry, khóa lệnh quay, STOP, RESET, dữ liệu cũ và cửa sổ 50 mẫu.
