# Hộp cho thú cưng ăn trên máy tính

Mở [bản mô phỏng](http://127.0.0.1:4880). Khung bên trái chỉnh HC-SR04 và hiển thị góc SG90 do firmware điều khiển. Khung bên phải chạy Dashboard Node-RED của đồ án.

Để điều khiển trực tiếp ESP32 và servo trong Wokwi từ Dashboard, chạy `npm.cmd start -- --wokwi` và xem [hướng dẫn chạy mạch Wokwi](wokwi/README.md).

## Chạy lại

Cần Node.js 22.13 trở lên và Visual Studio C++ Build Tools hoặc `g++` trên Windows. Từ thư mục `simulation`, chạy PowerShell:

```powershell
npm.cmd ci
.\build.ps1
npm.cmd start
```

Nếu sửa `firmware/smart_pet_feeder/smart_pet_feeder.ino`, dừng bản đang chạy, chạy lại `.\build.ps1` rồi `npm.cmd start`. Nếu sửa flow, khởi động lại demo để nạp JSON nguồn. Bản chạy dùng cổng cục bộ `4880` cho web, `4883` cho MQTT và `4885` cho SMTP.

## Thử từ đầu đến cuối

1. Đăng nhập bằng `demo` / `anthu2026`. Mức ban đầu ở 12 cm là 50%.
2. Đổi cảm biến sang 18 cm, bấm **Đến kỳ gửi tiếp theo**. Dashboard, biểu đồ và lịch sử nhận khoảng 12%, đồng thời hộp thông báo nhận cảnh báo dưới 20%.
3. Bấm **CHO ĂN** ở thời gian mặc định 1,5 giây. Góc servo chuyển từ 0° đến 90° rồi về 0°. Nhật ký MQTT hiện `opening` và `done`. Lịch sử thêm lần cho ăn, sau đó có một số đo mới.
4. Bấm **Gửi thử email**. Báo cáo hiện ở **Thông báo và email thử**. Hỏi số lần cho ăn trong khung hỏi đáp để kiểm tra phản hồi đọc dữ liệu vừa lưu.

## Phạm vi mô phỏng

- Bản demo biên dịch trực tiếp mã `.ino` gốc với lớp mô phỏng Arduino chạy trên Windows. Firmware tính mức, xử lý lệnh và điều khiển góc servo. Cầu nối chuyển gói giữa firmware và broker MQTT cục bộ.
- Node-RED, broker MQTT, giao diện và đăng nhập SQLite chạy thật trên máy. Supabase, ntfy, Gemini và đầu nhận SMTP chạy thử cục bộ. Lịch sử giả lập bắt đầu lại mỗi khi máy chủ khởi động. Mức thức ăn do thanh khoảng cách đặt, nên bấm cho ăn không tự làm giảm mức.
- Nút **Đến kỳ gửi tiếp theo** đưa đồng hồ mô phỏng tới lần gửi định kỳ của firmware. Biểu đồ trong bản demo đọc lại dữ liệu mỗi 2 giây để dễ xem. Hai flow nguồn dành cho sản phẩm thật nằm trong thư mục `node-red`.
- Bản chạy này mô phỏng hành vi chương trình trên máy tính. Xem [sơ đồ breadboard trong Wokwi](wokwi/diagram.json) để dò cách nối dây. Kiểm tra nguồn servo và cơ khí trên mạch thật.
