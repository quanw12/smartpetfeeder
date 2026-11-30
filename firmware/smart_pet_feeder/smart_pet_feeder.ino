/*
 * Smart Pet Feeder — chương trình ESP32 của sản phẩm thật.
 *   ID 1 (Thuận, 24127551): HC-SR04 đo mức thức ăn.
 *   ID 2 (Quân, 24127512): SG90 mở cửa theo lệnh từ xa.
 *
 * Đọc setup() và loop() ở cuối file trước để thấy thứ tự gọi từng phần.
 *
 * ID 1 — giống bài đo siêu âm: phát TRIG, đo ECHO bằng pulseIn(), chia hai
 * vì sóng đi và về. ESP32 đổi khoảng cách ra %, publish feeder/level.
 * Node-RED subscribe topic đó và đưa mức lên Dashboard.
 *
 * ID 2 — giống ví dụ web bật/tắt thiết bị qua MQTT: Dashboard publish
 * feeder/cmd/feed, ESP32 subscribe rồi nhận lệnh bằng khiNhanMqtt().
 * Servo mở rồi đóng, ESP32 publish xác nhận về feeder/status.
 *
 * Công thức: d (cm) = thời_gian_µs * 0,0343 / 2, vì sóng đi và về.
 * Board: ESP32 Dev Module. Thư viện: PubSubClient, ESP32Servo.
 * WiFi và MQTT điền trong secrets.h. Nối dây xem README.md cùng thư mục.
 * loop() dùng millis() để canh giờ mở cửa và gửi mức, nên vẫn đọc được
 * MQTT trong lúc đợi. delayMicroseconds() chỉ dùng để tạo xung TRIG.
 */

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <ESP32Servo.h>
#include "secrets.h"

// ---------------- Cấu hình phần cứng ----------------
// ID 1: HC-SR04
const int TRIG_PIN = 5;
const int ECHO_PIN = 18;
// Khoảng cách cảm biến -> mặt thức ăn (cm). Chỉnh theo phễu thật.
const float KHOANG_CACH_RONG_CM = 20.0;   // phễu rỗng: sóng chạm đáy
const float KHOANG_CACH_DAY_CM  = 4.0;    // phễu đầy: cách cảm biến 4 cm

// ID 2: SG90
const int SERVO_PIN = 13;     // dây cam (tín hiệu) của SG90
const int GOC_DONG  = 0;      // góc cửa gạt đóng — chỉnh khi lắp cơ cấu thật
const int GOC_MO    = 90;     // góc cửa gạt mở

// ---------------- Topic MQTT ----------------
const char* TOPIC_LEVEL  = "feeder/level";    // ESP32 gửi dữ liệu đo
const char* TOPIC_CMD    = "feeder/cmd/feed"; // ESP32 đăng ký nhận lệnh
const char* TOPIC_STATUS = "feeder/status";   // ESP32 gửi xác nhận cho Dashboard
const char* TOPIC_ONLINE = "feeder/online";   // broker lưu trạng thái gần nhất

// ---------------- Kết nối dùng chung ----------------
#if MQTT_USE_TLS
WiFiClientSecure net;   // HiveMQ Cloud bắt buộc TLS, cổng 8883
#else
WiFiClient net;         // broker công khai / Wokwi, cổng 1883
#endif
PubSubClient mqtt(net);

unsigned long lanThuMqttCuoi = 0;
char clientId[32];

// =====================================================================
// ID 1 — Đo mức thức ăn (Thuận)
// =====================================================================

// HC-SR04 đo tin cậy từ 2 cm đến 400 cm, ngoài khoảng này coi là nhiễu
const float DO_GAN_NHAT_CM = 2.0;
const float DO_XA_NHAT_CM  = 400.0;
// 25 ms đủ cho sóng đi về ~4 m; hết giờ thì pulseIn trả 0
const unsigned long HET_GIO_ECHO_US = 25000;
const float KHOANG_CACH_LOI_CM = -1.0f;

const unsigned long CHU_KY_DO_MS  = 200;    // mỗi 200 ms đo một lần
const unsigned long CHU_KY_GUI_MS = 120000; // mỗi 2 phút gửi một lần
const unsigned long CHO_MQTT_KHI_BAT_MS = 30000; // lúc bật máy chờ MQTT tối đa 30 s
const int SO_MAU = 5;                       // xét 5 lần đo gần nhất
const int SO_MAU_TOI_THIEU = 3;             // ít hơn thì chưa đủ tin để gửi

// Vòng tròn: lần đo mới ghi đè lần cũ nhất. Lần đo lỗi được ghi là -1, nên khi
// tuột dây cảm biến các số cũ bị đẩy ra sau khoảng 1 s và hộp ngừng gửi mức.
float mauKhoangCachCm[SO_MAU];
int viTriGhiMau = 0;
int soMauDaDo = 0;

unsigned long lanDoCuoiMs = 0;
unsigned long lanGuiMucCuoiMs = 0;
// true: gửi ngay khi có đủ 5 lần đo mới, không đợi hết 2 phút. Bật lúc khởi
// động (để gauge có số sớm) và sau mỗi lần cho ăn (để thấy mức đã giảm).
bool canGuiMucSom = true;
bool daHetChoMqttLucBat = false;   // đã qua 30 s đầu sau khi bật

// Bài HC-SR04 trên lớp có ba bước: kích TRIG, đọc ECHO, tính khoảng cách.
float docKhoangCachCm() {
  // 1. Bảo đảm TRIG đang LOW, phát xung HIGH 10 µs rồi kéo về LOW.
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  // 2. Đo số µs chân ECHO ở mức HIGH. Hết 25 ms thì kết thúc lần đo.
  const unsigned long thoiGianEchoUs = pulseIn(ECHO_PIN, HIGH, HET_GIO_ECHO_US);
  if (thoiGianEchoUs == 0) return KHOANG_CACH_LOI_CM;

  // 3. Vận tốc âm khoảng 0,0343 cm/µs. Chia 2 để lấy quãng đường một chiều.
  const float khoangCachCm = thoiGianEchoUs * 0.0343f / 2.0f;
  if (khoangCachCm < DO_GAN_NHAT_CM || khoangCachCm > DO_XA_NHAT_CM) {
    return KHOANG_CACH_LOI_CM;
  }
  return khoangCachCm;
}

// Ghi cả lần đo lỗi (-1) để biết trong 5 lần gần nhất có bao nhiêu lần hợp lệ
void ghiMauKhoangCach(float khoangCachCm) {
  mauKhoangCachCm[viTriGhiMau] = khoangCachCm;
  viTriGhiMau = (viTriGhiMau + 1) % SO_MAU;
  if (soMauDaDo < SO_MAU) soMauDaDo++;
}

// Trung vị của các lần đo hợp lệ; một lần đo sai (sóng dội vào thành phễu)
// không kéo lệch kết quả như trung bình. Trả -1 nếu không đủ lần hợp lệ.
float tinhTrungViCm() {
  float mauHopLeCm[SO_MAU];
  int soMauHopLe = 0;
  for (int i = 0; i < soMauDaDo; i++) {
    if (mauKhoangCachCm[i] > 0) mauHopLeCm[soMauHopLe++] = mauKhoangCachCm[i];
  }
  if (soMauHopLe < SO_MAU_TOI_THIEU) return KHOANG_CACH_LOI_CM;

  // Xếp tăng dần trên bản sao. Mảng gốc vẫn dùng để ghi đè mẫu cũ.
  for (int i = 1; i < soMauHopLe; i++) {
    const float mauDangChenCm = mauHopLeCm[i];
    int j = i - 1;
    while (j >= 0 && mauHopLeCm[j] > mauDangChenCm) {
      mauHopLeCm[j + 1] = mauHopLeCm[j];
      j--;
    }
    mauHopLeCm[j + 1] = mauDangChenCm;
  }

  // Ví dụ [8, 9, 10, 11, 40] thì lấy 10 cm. Nếu có số mẫu chẵn, lấy
  // trung bình của hai mẫu giữa.
  const int viTriGiua = soMauHopLe / 2;
  if (soMauHopLe % 2 == 1) return mauHopLeCm[viTriGiua];
  return (mauHopLeCm[viTriGiua - 1] + mauHopLeCm[viTriGiua]) / 2.0f;
}

// Cảm biến đặt trên nắp: khoảng cách nhỏ là phễu đầy. Với mốc 4 và 20 cm,
// đo được 12 cm thì mức = (20 - 12) / (20 - 4) × 100% = 50%.
int tinhPhanTramThucAn(float khoangCachCm) {
  const float phanTram = 100.0f * (KHOANG_CACH_RONG_CM - khoangCachCm)
                       / (KHOANG_CACH_RONG_CM - KHOANG_CACH_DAY_CM);
  const int muc = (int)lroundf(phanTram);
  if (muc < 0) return 0;
  if (muc > 100) return 100;
  return muc;
}

void guiMucThucAn(float khoangCachCm) {
  if (khoangCachCm < 0) {
    Serial.println("[ID1] Khong du lan do hop le, kiem tra day Trig/Echo");
    return;
  }
  const int muc = tinhPhanTramThucAn(khoangCachCm);

  // MQTT chở chuỗi JSON. Node-RED đọc level để hiển thị, distance_cm để đối chiếu.
  char banTin[64];
  snprintf(banTin, sizeof(banTin), "{\"level\":%d,\"distance_cm\":%.1f}", muc, khoangCachCm);
  Serial.print("[ID1] -> ");
  Serial.println(banTin);
  if (mqtt.connected()) mqtt.publish(TOPIC_LEVEL, banTin);
  else Serial.println("[ID1] Chua ket noi MQTT, bo qua lan gui nay");
}

// Gọi khi cửa vừa đóng xong. Xoá các lần đo cũ (đo lúc chưa cho ăn) rồi chờ
// đủ 5 lần đo mới, khoảng 1 s, mới gửi mức. Cho ăn tiếp trong 1 s đó thì bộ
// đếm bắt đầu lại: chỉ gửi một mức sau lần cuối, là mức thật sau cả loạt.
void doLaiMucSauKhiChoAn() {
  soMauDaDo = 0;
  viTriGhiMau = 0;
  canGuiMucSom = true;
}

void caiDatCamBien() {
  // ESP32 phát tín hiệu trên TRIG và chỉ đọc mức logic trên ECHO.
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  digitalWrite(TRIG_PIN, LOW);
}

void capNhatMucThucAn() {
  const unsigned long bayGioMs = millis();
  // Phép trừ unsigned vẫn đúng khi millis() tràn sau khoảng 49 ngày.
  if (bayGioMs - lanDoCuoiMs >= CHU_KY_DO_MS) {
    lanDoCuoiMs = bayGioMs;
    ghiMauKhoangCach(docKhoangCachCm());
  }
  // Lúc mới bật máy, chờ MQTT kết nối (tối đa 30 s) để lần gửi đầu không bị
  // bỏ qua; không có mạng thì sau 30 s vẫn in mức ra Serial. Dùng cờ để khi
  // millis() tràn về 0 thì không chờ lại lần nữa.
  if (!daHetChoMqttLucBat && bayGioMs >= CHO_MQTT_KHI_BAT_MS) daHetChoMqttLucBat = true;

  // Gửi ngay chỉ khi đã đủ 5 lần đo mới VÀ ra được mức hợp lệ. Cảm biến lỗi
  // thì giữ cờ, đo tiếp, cảm biến hết lỗi là gửi luôn, không đợi 2 phút.
  if (canGuiMucSom) {
    if (soMauDaDo < SO_MAU || (!mqtt.connected() && !daHetChoMqttLucBat)) return;
    const float khoangCachCm = tinhTrungViCm();
    if (khoangCachCm < 0) return;
    canGuiMucSom = false;
    lanGuiMucCuoiMs = bayGioMs;
    guiMucThucAn(khoangCachCm);
    return;
  }

  // Lượt định kỳ chỉ chạy khi không có lượt gửi sớm đang đợi ở trên.
  if (bayGioMs - lanGuiMucCuoiMs >= CHU_KY_GUI_MS) {
    lanGuiMucCuoiMs = bayGioMs;
    guiMucThucAn(tinhTrungViCm());
  }
}

// =====================================================================
// ID 2 — Cho ăn từ xa (Quân)
// =====================================================================

// Giới hạn thời gian mở: lệnh ngoài khoảng này bị kẹp lại, tránh xả hết phễu
const unsigned long MO_TOI_THIEU_MS = 200;
const unsigned long MO_TOI_DA_MS    = 5000;
// Thời gian chờ servo quay về góc đóng trước khi báo "done"
const unsigned long CHO_DONG_MS     = 400;

Servo cuaGat;

enum TrangThaiCua { CUA_DONG, CUA_MO, CUA_DANG_DONG };
TrangThaiCua trangThaiCua = CUA_DONG;
unsigned long batDauTrangThaiMs = 0;   // millis() lúc vào trạng thái hiện tại
unsigned long thoiGianMoMs = 0;           // duration_ms của lệnh đang chạy

// opening báo vừa mở, done báo cửa đã đóng, rejected báo lệnh bị từ chối.
// Node-RED chỉ ghi một lần cho ăn vào lịch sử khi nhận done.
void guiTrangThaiCua(const char* ketQua, unsigned long thoiGianMs, const char* lyDo) {
  char banTin[128];
  if (lyDo) {
    snprintf(banTin, sizeof(banTin),
             "{\"event\":\"feed\",\"result\":\"%s\",\"reason\":\"%s\"}", ketQua, lyDo);
  } else {
    snprintf(banTin, sizeof(banTin),
             "{\"event\":\"feed\",\"result\":\"%s\",\"duration_ms\":%lu}", ketQua, thoiGianMs);
  }
  Serial.print("[ID2] -> ");
  Serial.println(banTin);
  if (mqtt.connected()) mqtt.publish(TOPIC_STATUS, banTin);
}

// Nhận {"duration_ms":1500} hoặc chỉ số 1500. Trả về -1 nếu không đọc được.
// Payload rất ngắn nên tự tách, không cần thêm thư viện JSON.
long docThoiGianMoMs(const char* lenh) {
  const char* viTriSo = strstr(lenh, "duration_ms");
  if (viTriSo) {
    viTriSo = strchr(viTriSo, ':');
    if (!viTriSo) return -1;
    viTriSo++;
  } else {
    viTriSo = lenh;
  }
  while (*viTriSo == ' ' || *viTriSo == '"') viTriSo++;
  if (*viTriSo < '0' || *viTriSo > '9') return -1;

  // Ghép các chữ số của thời gian. Cắt sớm nếu vượt xa giới hạn của lệnh.
  long soMilliGiay = 0;
  while (*viTriSo >= '0' && *viTriSo <= '9') {
    soMilliGiay = soMilliGiay * 10 + (*viTriSo - '0');
    if (soMilliGiay > 600000) return -1;
    viTriSo++;
  }
  return soMilliGiay;
}

void xuLyLenhChoAn(const char* payload) {
  const long thoiGianYeuCauMs = docThoiGianMoMs(payload);
  if (thoiGianYeuCauMs < 0) {
    guiTrangThaiCua("rejected", 0, "invalid");
    return;
  }
  if (trangThaiCua != CUA_DONG) {          // đang mở thì bỏ lệnh mới, không cộng dồn
    guiTrangThaiCua("rejected", 0, "busy");
    return;
  }
  thoiGianMoMs = (unsigned long)thoiGianYeuCauMs;
  if (thoiGianMoMs < MO_TOI_THIEU_MS) thoiGianMoMs = MO_TOI_THIEU_MS;
  if (thoiGianMoMs > MO_TOI_DA_MS) thoiGianMoMs = MO_TOI_DA_MS;

  // Servo.write() ở đây nhận góc. Lưu mốc giờ mở để loop() tự đóng sau.
  cuaGat.write(GOC_MO);
  trangThaiCua = CUA_MO;
  batDauTrangThaiMs = millis();
  guiTrangThaiCua("opening", thoiGianMoMs, nullptr);
}

void caiDatServo() {
  cuaGat.setPeriodHertz(50);              // SG90: xung 50 Hz
  cuaGat.attach(SERVO_PIN, 500, 2400);    // độ rộng xung 0.5–2.4 ms ứng với 0–180°
  cuaGat.write(GOC_DONG);                 // khởi động luôn đóng cửa
  trangThaiCua = CUA_DONG;
}

void capNhatCuaGat() {
  const unsigned long bayGioMs = millis();
  const unsigned long daQuaMs = bayGioMs - batDauTrangThaiMs;
  // Ví dụ 1500 ms: giữ góc mở 1,5 s, rồi ra lệnh quay về 0°.
  if (trangThaiCua == CUA_MO && daQuaMs >= thoiGianMoMs) {
    cuaGat.write(GOC_DONG);
    trangThaiCua = CUA_DANG_DONG;
    batDauTrangThaiMs = bayGioMs;
  } else if (trangThaiCua == CUA_DANG_DONG && daQuaMs >= CHO_DONG_MS) {
    trangThaiCua = CUA_DONG;
    guiTrangThaiCua("done", thoiGianMoMs, nullptr);
    doLaiMucSauKhiChoAn();    // ID 1 bỏ số cũ và lấy mẫu sau khi cửa đã đóng
  }
}

// Test không cần MQTT: mở Serial Monitor 115200, gõ "1500" rồi Enter
void docLenhSerial() {
  static char buf[32];
  static unsigned int n = 0;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (n > 0) {
        buf[n] = '\0';
        xuLyLenhChoAn(buf);
        n = 0;
      }
    } else if (n < sizeof(buf) - 1) {
      buf[n++] = c;
    }
  }
}

// =====================================================================
// WiFi + MQTT dùng chung
// =====================================================================

// mqtt.loop() gọi hàm này khi broker chuyển tin đến topic ESP32 đã subscribe.
void khiNhanMqtt(char* topic, byte* payload, unsigned int doDai) {
  // PubSubClient trả mảng byte. Tự đặt '\0' để đọc được dưới dạng chuỗi C.
  char lenh[128];
  const unsigned int soByte = doDai < sizeof(lenh) - 1 ? doDai : sizeof(lenh) - 1;
  memcpy(lenh, payload, soByte);
  lenh[soByte] = '\0';
  Serial.print("[MQTT] <- ");
  Serial.print(topic);
  Serial.print(" ");
  Serial.println(lenh);

  if (strcmp(topic, TOPIC_CMD) == 0) xuLyLenhChoAn(lenh);
}

void ketNoiWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("[WiFi] Dang ket noi");
  unsigned long bd = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - bd < 15000) {
    delay(300);                     // chỉ chờ trong setup(), không nằm trong loop()
    Serial.print(".");
  }
  Serial.println(WiFi.status() == WL_CONNECTED ? " OK" : " that bai, se thu lai sau");
}

void giuKetNoiMqtt() {
  // Hai bước trước khi publish/subscribe: vào Wi-Fi rồi kết nối broker.
  if (WiFi.status() != WL_CONNECTED || mqtt.connected()) return;
  // mqtt.connect() có thể chặn vài giây (bắt tay TLS): chỉ thử khi cửa đang
  // đóng để không làm trễ việc đóng cửa.
  if (trangThaiCua != CUA_DONG) return;
  if (lanThuMqttCuoi != 0 && millis() - lanThuMqttCuoi < 5000) return;
  lanThuMqttCuoi = millis();

  Serial.print("[MQTT] Ket noi ");
  Serial.print(MQTT_HOST);
  // Last Will (LWT): broker gửi online:false khi phát hiện ESP32 mất kết nối.
  if (mqtt.connect(clientId, MQTT_USER, MQTT_PASS,
                   TOPIC_ONLINE, 0, true, "{\"online\":false}")) {
    Serial.println(" OK");
    mqtt.publish(TOPIC_ONLINE, "{\"online\":true}", true);  // retained để web mở sau vẫn biết
    mqtt.subscribe(TOPIC_CMD);  // đăng ký lại sau mỗi lần nối broker
  } else {
    Serial.print(" loi rc=");
    Serial.println(mqtt.state());
  }
}

void setup() {
  // Chạy đúng một lần: khai báo chân, đưa cửa về góc đóng, cấu hình mạng.
  Serial.begin(115200);
  caiDatCamBien();
  caiDatServo();                // đóng cửa ngay, trước khi chờ WiFi

  uint64_t mac = ESP.getEfuseMac();
  snprintf(clientId, sizeof(clientId), "feeder-%04X%08X",
           (unsigned int)(mac >> 32), (unsigned int)mac);

  ketNoiWifi();
#if MQTT_USE_TLS
  net.setInsecure();   // bỏ kiểm tra chứng chỉ cho đơn giản; vẫn mã hoá TLS
#endif
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(khiNhanMqtt);
  mqtt.setKeepAlive(30);
}

// Bốn việc chạy lặp: giữ mạng, nhận tin, đóng cửa đúng lúc và đo mức.
void loop() {
  giuKetNoiMqtt();
  mqtt.loop();
  docLenhSerial();
  capNhatCuaGat();                 // kiểm tra đóng cửa trước khi đo
  capNhatMucThucAn();
}
