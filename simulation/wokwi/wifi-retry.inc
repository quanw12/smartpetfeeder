// Keep retrying when the public gateway is late starting or loses the link.
constexpr unsigned long WIFI_ATTEMPT_MS = 10000;
constexpr unsigned long WIFI_RADIO_RESET_MS = 300;
unsigned long wifiPhaseAt = 0;
enum class WifiPhase { RadioOff, Connecting, Connected };
WifiPhase wifiPhase = WifiPhase::RadioOff;
bool wifiScanAllChannels = false;

void giuKetNoiWifi() {
  const unsigned long now = millis();
  if (WiFi.status() == WL_CONNECTED) {
    if (wifiPhase != WifiPhase::Connected) {
      wifiPhase = WifiPhase::Connected;
      lanThuMqttCuoi = 0;
      Serial.print("[WiFi] OK IP ");
      Serial.println(WiFi.localIP());
    }
    return;
  }

  if (wifiPhase == WifiPhase::Connecting && now - wifiPhaseAt < WIFI_ATTEMPT_MS) return;
  if (wifiPhase == WifiPhase::RadioOff && now - wifiPhaseAt < WIFI_RADIO_RESET_MS) return;
  if (trangThaiCua != CUA_DONG) return;

  if (wifiPhase != WifiPhase::RadioOff) {
    Serial.println(wifiPhase == WifiPhase::Connected ? "[WiFi] Lost connection" : "[WiFi] Timed out; retrying");
    net.stop();
    WiFi.mode(WIFI_OFF);
    wifiPhase = WifiPhase::RadioOff;
    wifiPhaseAt = now;
    return;
  }

  const int channel = wifiScanAllChannels ? 0 : 6;
  wifiScanAllChannels = !wifiScanAllChannels;
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(false);
  WiFi.setMinSecurity(WIFI_AUTH_OPEN);
  WiFi.begin(WIFI_SSID, WIFI_PASS, channel);
  wifiPhase = WifiPhase::Connecting;
  wifiPhaseAt = now;
  Serial.printf("[WiFi] Connecting to Wokwi-GUEST (%s)\n", channel == 6 ? "channel 6" : "all channels");
}
