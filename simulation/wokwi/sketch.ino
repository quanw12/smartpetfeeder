#include <Arduino.h>
#include <esp_arduino_version.h>

// Same pins and angles as the feeder firmware.
constexpr int TRIG_PIN = 5;
constexpr int ECHO_PIN = 18;
constexpr int SERVO_PIN = 13;
constexpr int SERVO_HZ = 50;
constexpr int PWM_BITS = 14;
constexpr int PWM_CHANNEL = 0;
constexpr int OPEN_ANGLE = 90;
constexpr int CLOSED_ANGLE = 0;
constexpr unsigned long FEED_MS = 1500;

bool doorOpen = false;
bool initialDemoDone = false;
unsigned long openedAt = 0;
unsigned long lastMeasure = 0;
float lastPrintedDistance = -1;

void setDoorAngle(int angle) {
  const int pulseUs = 500 + (2400 - 500) * angle / 180;
  const uint32_t duty = (uint32_t)pulseUs * (1U << PWM_BITS) / 20000;
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(SERVO_PIN, duty);
#else
  ledcWrite(PWM_CHANNEL, duty);
#endif
}

void openDoor(unsigned long now) {
  if (doorOpen) return;
  openedAt = now;
  doorOpen = true;
  setDoorAngle(OPEN_ANGLE);
  Serial.println("Servo: OPEN 90 deg (1.5 s)");
}

void printDistance() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  const unsigned long echoUs = pulseIn(ECHO_PIN, HIGH, 25000);
  if (echoUs == 0) {
    Serial.println("HC-SR04: no echo");
    return;
  }
  const float cm = echoUs * 0.0343f / 2;
  if (lastPrintedDistance >= 0 && fabsf(cm - lastPrintedDistance) < 0.3f) return;
  lastPrintedDistance = cm;
  const int level = constrain((int)lroundf((20.0f - cm) * 100.0f / 16.0f), 0, 100);
  Serial.printf("HC-SR04: %.1f cm | Muc thuc an: %d%%\n", cm, level);
}

void setup() {
  Serial.begin(115200);
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(SERVO_PIN, SERVO_HZ, PWM_BITS);
#else
  ledcSetup(PWM_CHANNEL, SERVO_HZ, PWM_BITS);
  ledcAttachPin(SERVO_PIN, PWM_CHANNEL);
#endif
  setDoorAngle(CLOSED_ANGLE);
  Serial.println("SMART PET FEEDER | f + Enter = cho an");
}

void loop() {
  const auto now = millis();
  if (!initialDemoDone && now >= 3000) {
    initialDemoDone = true;
    openDoor(now);
  }
  while (Serial.available()) {
    const int key = Serial.read();
    if (key == 'f' || key == 'F') {
      initialDemoDone = true;
      openDoor(now);
    }
  }
  if (doorOpen && now - openedAt >= FEED_MS) {
    doorOpen = false;
    setDoorAngle(CLOSED_ANGLE);
    Serial.println("Servo: CLOSED 0 deg");
  }
  if (now - lastMeasure >= 500) {
    lastMeasure = now;
    printDistance();
  }
  delay(5);
}
