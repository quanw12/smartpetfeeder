# Mạch hộp cho thú cưng ăn trên Wokwi

## Chạy cùng Dashboard qua MQTT

Từ thư mục `simulation`, chạy `npm.cmd ci` một lần rồi chạy `npm.cmd start -- --wokwi`. Mở [Dashboard mô phỏng](http://127.0.0.1:4890/dashboard/feeder) và dùng tài khoản `demo` với mật khẩu `anthu2026`.

- Mở [mạch Wokwi ghép với Dashboard](https://wokwi.com/projects/482122165480662017). Link này dùng cùng topic demo đã lưu trong `.run/wokwi/wokwi.json` của máy hiện tại. Khi dựng lại trên máy khác, dùng tệp sinh của máy đó để sơ đồ và Dashboard dùng chung topic.
- Nếu dựng lại mạch trên Wokwi, dùng các tệp sinh trong `.run/wokwi/circuit` hoặc lấy từ máy chủ cục bộ gồm [sketch.ino](http://127.0.0.1:4890/wokwi-source/sketch.ino), [diagram.json](http://127.0.0.1:4890/wokwi-source/diagram.json) và [libraries.txt](http://127.0.0.1:4890/wokwi-source/libraries.txt). Cài `PubSubClient` và `ESP32Servo` qua Library Manager nếu Wokwi chưa nhận hai thư viện.
- Bấm **Start** trên Wokwi và chờ Serial báo `[MQTT] ... OK`. Giữ Wokwi đang chạy, tốt nhất cạnh Dashboard. Bấm **CHO ĂN** trên Dashboard để servo mở, đóng và gửi xác nhận vào lịch sử.
- ESP32 tự thử lại nếu kết nối Wi-Fi hết thời gian chờ. Dashboard chỉ gửi lệnh khi nhận trạng thái Online từ mạch.
- Bấm HC-SR04 trên Wokwi rồi kéo **Distance**. Mức trên Dashboard đổi sau kỳ gửi gần nhất, khoảng 5 giây theo đồng hồ mô phỏng. Wokwi đặt khoảng cách thủ công nên servo quay sẽ không tự thay đổi mức thức ăn.
- Chế độ này chạy ESP32 trong Wokwi, với firmware được tạo từ bản gốc và một topic thử riêng trên broker EMQX công khai. Node-RED và SQLite chạy trên máy. Kho dữ liệu, thông báo, email và chatbot vẫn dùng dịch vụ thử cục bộ. Khi làm hộp thật, dùng firmware và cấu hình MQTT dành cho sản phẩm.

## Thử mạch độc lập bằng Serial

1. Mở [mẫu ESP32 của Wokwi](https://wokwi.com/projects/new/esp32), chép nội dung `diagram.json` và `sketch.ino` vào hai tab tương ứng rồi bấm **Start**. Chọn **Fit** ở menu dấu ba chấm để thấy toàn mạch.
2. Nhấn vào HC-SR04 rồi đổi thanh **Distance**. Serial Monitor hiện khoảng cách đo và phần trăm thức ăn. Mốc mô phỏng là 4 cm đầy và 20 cm rỗng.
3. Servo tự mở rồi đóng một lần sau khi khởi động. Gõ `f` rồi Enter trong Serial Monitor để thử lại. Góc mô phỏng là 0° khi đóng và 90° khi mở, giữ mở 1,5 giây.

Tệp `sketch.ino` trong thư mục này là chương trình kiểm tra mạch độc lập. Firmware đầy đủ có MQTT nằm trong `firmware/smart_pet_feeder`.

## Đấu dây trên breadboard

| Dây | Từ | Đến |
| --- | --- | --- |
| Xanh lá | GPIO5 | TRIG của HC-SR04 |
| Xanh dương | ECHO của HC-SR04 | Cột 12 nửa trên, đầu vào của điện trở 1 kΩ |
| Xanh dương | GPIO18 | Cột 12 nửa dưới, điểm giữa của cầu chia áp |
| Xanh dương ngắn | Cột 12 nửa dưới | Cột 18 nửa dưới, nối hai điện trở |
| Đen ngắn | Cột 18 nửa trên | Thanh − trên |
| Cam | GPIO13 | Dây tín hiệu servo SG90 |
| Đỏ | Chân ghi 5V trên ESP32 | Thanh + trên, cùng VCC của cảm biến |
| Đỏ | V+ của servo | Thanh + dưới |
| Đen | GND của ESP32, HC-SR04 và servo | Hai thanh −, có dây nối chung ở bên phải |

- Điện trở **1 kΩ** bắc qua khe giữa ở cột 12. Điện trở **1,8 kΩ** bắc qua khe giữa ở cột 18. Hai đầu phía dưới nối với nhau bằng dây xanh dương. Điện áp tại điểm nối vào GPIO18 xấp xỉ **3,2 V** khi Echo lên 5 V. Phiên bản này dùng 1,8 kΩ ở nhánh xuống GND để có thêm dư địa điện áp so với giá trị 2,2 kΩ trong README firmware cũ.
- Trong Wokwi, dây đỏ bên phải nối hai thanh + để cấp nguồn cho cả hai linh kiện. Khi dùng **nguồn 5 V riêng cho servo**, tháo dây đỏ nối hai thanh +, đưa cực dương nguồn riêng vào thanh + dưới và cực âm vào thanh −. Giữ dây đen nối chung GND với ESP32. Dùng chân 5V cho HC-SR04 và nguồn 5 V cho servo.
- Sơ đồ dùng ESP32 DevKitC V4 38 chân. Khi lắp trên bo 30 chân, dò theo chữ **GPIO5, GPIO18, GPIO13, 5V/VIN, GND** in trên bo. Xác nhận chân 5V/VIN có 5 V khi bo được cấp USB, vì cách nối chân này phụ thuộc vào bo.
- Wokwi kiểm tra đường tín hiệu và chuyển động mô phỏng. Khi gắn cửa gạt thật, kiểm tra nguồn servo dưới tải và chỉnh lại góc để cánh cửa không chạm chặn cơ khí.
