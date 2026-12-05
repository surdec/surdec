# SURDEC — Industrial IoT

## VS Code
1. Cài VS Code và extension PlatformIO IDE, Live Server.
2. Mở SURDEC.code-workspace bằng File > Open Workspace from File.
3. Điền Wi-Fi vào firmware/main_node/src/secrets.h (không commit file này). Nếu clone Git, sao chép secrets.example.h thành secrets.h.
4. Chọn đúng board ESP32-S3 nếu khác DevKitC-1. Cắm từng node, chọn Build/Upload trong PlatformIO Project Tasks tương ứng. Nếu cần, đặt upload_port trong platformio.ini theo Device Manager. Serial Monitor: 115200.
5. Mở web/index.html bằng Live Server. Web dùng MQTT broker công cộng, không có xác thực điều khiển. Thử nghiệm khi động cơ ở vị trí an toàn.
6. Để giữ URL GitHub Pages hiện tại, chép web/index.html vào thư mục gốc repository đang triển khai Pages.

Chưa build firmware hoặc kiểm thử phần cứng trong môi trường này. Cấu hình board là giả định.
