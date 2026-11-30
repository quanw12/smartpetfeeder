#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>

using byte = unsigned char;
constexpr int LOW = 0, HIGH = 1, INPUT = 0, OUTPUT = 1;
constexpr int WIFI_STA = 1, WL_CONNECTED = 3;
inline const auto bootTime = std::chrono::steady_clock::now();
inline std::uint32_t clockOffset = 0;
inline double sensorDistance = 12.0;
inline bool brokerConnected = true;

inline std::uint32_t millis() {
  return clockOffset + std::chrono::duration_cast<std::chrono::milliseconds>(
    std::chrono::steady_clock::now() - bootTime).count();
}
inline void delay(unsigned long ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
inline void delayMicroseconds(unsigned int) {}
inline void pinMode(int, int) {}
inline void digitalWrite(int, int) {}
inline unsigned long pulseIn(int, int, unsigned long timeout) {
  const auto echo = std::lround(sensorDistance * 2.0 / 0.0343);
  return echo > 0 && static_cast<unsigned long>(echo) <= timeout ? echo : 0;
}

inline struct {
  void begin(int) {}
  int available() { return 0; }
  char read() { return 0; }
  template<typename T> void print(const T& value) { line << value; }
  template<typename T> void println(const T& value) {
    line << value;
    std::cout << "LOG\t" << line.str() << std::endl;
    line.str({});
    line.clear();
  }
private:
  std::ostringstream line;
} Serial;

inline struct {
  void mode(int) {}
  void setAutoReconnect(bool) {}
  void begin(const char*, const char*) {}
  int status() { return WL_CONNECTED; }
} WiFi;

inline struct { std::uint64_t getEfuseMac() { return 0x010203040506; } } ESP;

struct WiFiClient {};
struct WiFiClientSecure : WiFiClient { void setInsecure() {} };

class PubSubClient {
  using Callback = void (*)(char*, byte*, unsigned int);
  Callback callback = nullptr;
public:
  explicit PubSubClient(WiFiClient&) {}
  void setServer(const char*, int) {}
  void setKeepAlive(int) {}
  void setCallback(Callback fn) { callback = fn; }
  int state() { return brokerConnected ? 0 : -1; }
  bool connected() { return brokerConnected && joined; }
  bool connect(const char*, const char*, const char*, const char*, int, bool, const char*) {
    return joined = brokerConnected;
  }
  void loop() { if (!brokerConnected) joined = false; }
  void subscribe(const char*) {}
  bool publish(const char* topic, const char* payload, bool retained = false) {
    if (!connected()) return false;
    std::cout << "MQTT\t" << topic << '\t' << retained << '\t' << payload << std::endl;
    return true;
  }
  void receive(std::string topic, std::string payload) {
    if (connected() && callback) callback(topic.data(), reinterpret_cast<byte*>(payload.data()), payload.size());
  }
private:
  bool joined = false;
};

class Servo {
public:
  void setPeriodHertz(int) {}
  void attach(int, int, int) {}
  void write(int angle) { std::cout << "SERVO\t" << angle << std::endl; }
};
