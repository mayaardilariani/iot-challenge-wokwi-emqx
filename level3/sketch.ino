/*
  CHALLENGE - Level 3 (Lanjutan / Bonus)
  Sistem Kontrol Multi-Aktuator dengan mode AUTO / MANUAL
  Node-RED + EMQX + Wokwi (ESP32)

  Tambahan dari Level 2:
  - Buzzer  GPIO 4   : iot/[NIM]/aktuator/buzzer  ("ON"/"OFF")
  - Servo   GPIO 13  : iot/[NIM]/aktuator/servo   (0-180 derajat)
  - Mode             : iot/[NIM]/mode             ("AUTO"/"MANUAL")
  - Status           : iot/[NIM]/status/mode, status/buzzer, status/servo

  Mode AUTO   : suhu > 35 C  -> buzzer ON dan servo 90 derajat
                suhu <= 35 C -> buzzer OFF dan servo 0 derajat
                (perintah manual buzzer/servo diabaikan)
  Mode MANUAL : buzzer dan servo dikontrol penuh dari dashboard

  Broker : broker.emqx.io:1883 (publik, tanpa TLS)
  Library: PubSubClient, DHT sensor library, Adafruit Unified Sensor, ESP32Servo
*/

#include <WiFi.h>
#include <PubSubClient.h>
#include <DHT.h>
#include <ESP32Servo.h>

// ================= KONFIGURASI =================
const char* NIM = "2410020050";          // ganti dengan NIM kamu

const char* WIFI_SSID = "Wokwi-GUEST";
const char* WIFI_PASS = "";
const int   WIFI_CHANNEL = 6;

const char* MQTT_BROKER = "broker.emqx.io";
const int   MQTT_PORT = 1883;

#define DHT_PIN    15
#define DHT_TYPE   DHT22
#define LED_PIN    2
#define BUZZER_PIN 4
#define SERVO_PIN  13

const unsigned long INTERVAL_PUBLISH = 5000;   // 5 detik
const float BATAS_ALARM = 35.0;                // derajat Celsius

// PWM (LEDC) untuk LED dan buzzer
const int PWM_FREQ_LED = 5000;
const int PWM_RES      = 8;                    // 8 bit -> 0..255
const int PWM_CH_LED   = 0;                    // dipakai pada core ESP32 versi 2.x
const int BUZZER_FREQ  = 2000;
const int PWM_CH_BUZ   = 1;                    // dipakai pada core ESP32 versi 2.x

// ================= OBJEK & VARIABEL =================
WiFiClient espClient;
PubSubClient client(espClient);
DHT dht(DHT_PIN, DHT_TYPE);
Servo servo;

char TOPIC_SUHU[64];
char TOPIC_LED[64];
char TOPIC_STATUS_LED[64];
char TOPIC_PWM[64];
char TOPIC_STATUS_PWM[64];
char TOPIC_ALARM[64];
char TOPIC_MODE[64];
char TOPIC_STATUS_MODE[64];
char TOPIC_BUZZER[64];
char TOPIC_STATUS_BUZZER[64];
char TOPIC_SERVO[64];
char TOPIC_STATUS_SERVO[64];

int   ledDuty = 0;
int   lastDuty = 255;
bool  autoMode = false;       // awal: MANUAL
bool  buzzerOn = false;
int   servoAngle = 0;
float lastTemp = 0;
bool  alarmAktif = false;
unsigned long lastPublish = 0;

// ================= PWM (kompatibel core 2.x dan 3.x) =================
void pwmSetup() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(LED_PIN, PWM_FREQ_LED, PWM_RES);
  ledcAttach(BUZZER_PIN, BUZZER_FREQ, PWM_RES);
#else
  ledcSetup(PWM_CH_LED, PWM_FREQ_LED, PWM_RES);
  ledcAttachPin(LED_PIN, PWM_CH_LED);
  ledcSetup(PWM_CH_BUZ, BUZZER_FREQ, PWM_RES);
  ledcAttachPin(BUZZER_PIN, PWM_CH_BUZ);
#endif
}

void ledPwmWrite(int duty) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(LED_PIN, duty);
#else
  ledcWrite(PWM_CH_LED, duty);
#endif
}

void buzzerPwmWrite(int duty) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(BUZZER_PIN, duty);
#else
  ledcWrite(PWM_CH_BUZ, duty);
#endif
}

// ================= PUBLISH STATUS (feedback) =================
void publishLedStatus() {
  const char* status = (ledDuty > 0) ? "ON" : "OFF";
  char buf[8];
  snprintf(buf, sizeof(buf), "%d", ledDuty);
  client.publish(TOPIC_STATUS_LED, status);
  client.publish(TOPIC_STATUS_PWM, buf);
  Serial.printf("[MQTT] Status LED: %s | PWM: %s\n", status, buf);
}

void publishModeStatus() {
  const char* m = autoMode ? "AUTO" : "MANUAL";
  client.publish(TOPIC_STATUS_MODE, m);
  Serial.printf("[MQTT] Status mode: %s\n", m);
}

void publishBuzzerStatus() {
  const char* b = buzzerOn ? "ON" : "OFF";
  client.publish(TOPIC_STATUS_BUZZER, b);
  Serial.printf("[MQTT] Status buzzer: %s\n", b);
}

void publishServoStatus() {
  char buf[8];
  snprintf(buf, sizeof(buf), "%d", servoAngle);
  client.publish(TOPIC_STATUS_SERVO, buf);
  Serial.printf("[MQTT] Status servo: %s derajat\n", buf);
}

void publishAllStatus() {
  publishLedStatus();
  publishModeStatus();
  publishBuzzerStatus();
  publishServoStatus();
}

// ================= AKTUATOR =================
void applyLed(int duty) {
  ledDuty = constrain(duty, 0, 255);
  if (ledDuty > 0) lastDuty = ledDuty;
  ledPwmWrite(ledDuty);
  Serial.printf("[AKTUATOR] LED GPIO %d -> duty %d/255\n", LED_PIN, ledDuty);
  publishLedStatus();
}

void setBuzzer(bool on) {
  buzzerOn = on;
  buzzerPwmWrite(on ? 128 : 0);
  Serial.printf("[AKTUATOR] Buzzer GPIO %d -> %s\n", BUZZER_PIN, on ? "ON" : "OFF");
  publishBuzzerStatus();
}

void setServo(int angle) {
  servoAngle = constrain(angle, 0, 180);
  servo.write(servoAngle);
  Serial.printf("[AKTUATOR] Servo GPIO %d -> %d derajat\n", SERVO_PIN, servoAngle);
  publishServoStatus();
}

// Logika mode AUTO: suhu > 35 -> buzzer ON + servo 90; selain itu OFF + 0
void applyAuto() {
  bool panas = (lastTemp > BATAS_ALARM);
  if (buzzerOn != panas) setBuzzer(panas);
  int target = panas ? 90 : 0;
  if (servoAngle != target) setServo(target);
}

// ================= CALLBACK MQTT =================
void callback(char* topic, byte* payload, unsigned int length) {
  String message;
  for (unsigned int i = 0; i < length; i++) {
    message += (char)payload[i];
  }
  message.trim();
  Serial.printf("[MQTT] Pesan masuk [%s]: %s\n", topic, message.c_str());

  String t = String(topic);

  if (t == TOPIC_LED) {
    if (message == "ON") applyLed(lastDuty);
    else if (message == "OFF") applyLed(0);
    else Serial.printf("[AKTUATOR] Perintah LED tidak dikenal: %s\n", message.c_str());

  } else if (t == TOPIC_PWM) {
    applyLed(message.toInt());

  } else if (t == TOPIC_MODE) {
    if (message == "AUTO") {
      autoMode = true;
      publishModeStatus();
      applyAuto();
    } else if (message == "MANUAL") {
      autoMode = false;
      publishModeStatus();
    } else {
      Serial.printf("[MODE] Perintah mode tidak dikenal: %s\n", message.c_str());
    }

  } else if (t == TOPIC_BUZZER) {
    if (autoMode) {
      Serial.println("[MODE] AUTO aktif: perintah buzzer manual diabaikan");
      publishBuzzerStatus();               // kembalikan tampilan dashboard
    } else if (message == "ON") {
      setBuzzer(true);
    } else if (message == "OFF") {
      setBuzzer(false);
    } else {
      Serial.printf("[AKTUATOR] Perintah buzzer tidak dikenal: %s\n", message.c_str());
    }

  } else if (t == TOPIC_SERVO) {
    if (autoMode) {
      Serial.println("[MODE] AUTO aktif: perintah servo manual diabaikan");
      publishServoStatus();
    } else {
      setServo(message.toInt());
    }
  }
}

// ================= KONEKSI =================
void connectWifi() {
  Serial.printf("[WIFI] Menghubungkan ke %s ", WIFI_SSID);
  WiFi.begin(WIFI_SSID, WIFI_PASS, WIFI_CHANNEL);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println(" terhubung");
}

void connectMqtt() {
  while (!client.connected()) {
    String clientId = String("ESP32-") + NIM + "-" + String(random(0xffff), HEX);
    Serial.printf("[MQTT] Menghubungkan ke %s:%d ...\n", MQTT_BROKER, MQTT_PORT);
    if (client.connect(clientId.c_str())) {
      Serial.println("[MQTT] Terhubung ke broker");
      client.subscribe(TOPIC_LED);
      client.subscribe(TOPIC_PWM);
      client.subscribe(TOPIC_MODE);
      client.subscribe(TOPIC_BUZZER);
      client.subscribe(TOPIC_SERVO);
      Serial.println("[MQTT] Subscribe: led, pwm, mode, buzzer, servo");
      publishAllStatus();
    } else {
      Serial.printf("[MQTT] Gagal, rc=%d. Coba lagi 2 detik...\n", client.state());
      delay(2000);
    }
  }
}

// ================= SETUP & LOOP =================
void setup() {
  Serial.begin(115200);

  // Alokasi timer untuk servo (disarankan oleh library ESP32Servo)
  ESP32PWM::allocateTimer(2);
  ESP32PWM::allocateTimer(3);

  pwmSetup();
  ledPwmWrite(0);
  buzzerPwmWrite(0);

  servo.setPeriodHertz(50);
  servo.attach(SERVO_PIN, 500, 2400);
  servo.write(0);

  dht.begin();

  snprintf(TOPIC_SUHU, sizeof(TOPIC_SUHU), "iot/%s/sensor/suhu", NIM);
  snprintf(TOPIC_LED, sizeof(TOPIC_LED), "iot/%s/aktuator/led", NIM);
  snprintf(TOPIC_STATUS_LED, sizeof(TOPIC_STATUS_LED), "iot/%s/status/led", NIM);
  snprintf(TOPIC_PWM, sizeof(TOPIC_PWM), "iot/%s/aktuator/pwm", NIM);
  snprintf(TOPIC_STATUS_PWM, sizeof(TOPIC_STATUS_PWM), "iot/%s/status/pwm", NIM);
  snprintf(TOPIC_ALARM, sizeof(TOPIC_ALARM), "iot/%s/alarm/suhu", NIM);
  snprintf(TOPIC_MODE, sizeof(TOPIC_MODE), "iot/%s/mode", NIM);
  snprintf(TOPIC_STATUS_MODE, sizeof(TOPIC_STATUS_MODE), "iot/%s/status/mode", NIM);
  snprintf(TOPIC_BUZZER, sizeof(TOPIC_BUZZER), "iot/%s/aktuator/buzzer", NIM);
  snprintf(TOPIC_STATUS_BUZZER, sizeof(TOPIC_STATUS_BUZZER), "iot/%s/status/buzzer", NIM);
  snprintf(TOPIC_SERVO, sizeof(TOPIC_SERVO), "iot/%s/aktuator/servo", NIM);
  snprintf(TOPIC_STATUS_SERVO, sizeof(TOPIC_STATUS_SERVO), "iot/%s/status/servo", NIM);

  connectWifi();
  client.setServer(MQTT_BROKER, MQTT_PORT);
  client.setCallback(callback);
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) connectWifi();
  if (!client.connected()) connectMqtt();
  client.loop();

  unsigned long now = millis();
  if (now - lastPublish >= INTERVAL_PUBLISH) {
    lastPublish = now;
    float suhu = dht.readTemperature();
    if (isnan(suhu)) {
      Serial.println("[SENSOR] Gagal membaca DHT22");
      return;
    }
    lastTemp = suhu;

    char buf[16];
    dtostrf(suhu, 1, 1, buf);
    client.publish(TOPIC_SUHU, buf);
    Serial.printf("[SENSOR] Publish suhu: %s -> %s C\n", TOPIC_SUHU, buf);

    // Kirim ulang semua status tiap siklus agar dashboard selalu sinkron
    publishAllStatus();

    // ----- alarm suhu -----
    if (suhu > BATAS_ALARM) {
      char msg[64];
      snprintf(msg, sizeof(msg), "ALARM: suhu %s C melebihi %.0f C", buf, BATAS_ALARM);
      client.publish(TOPIC_ALARM, msg);
      Serial.printf("[ALARM] Publish: %s -> %s\n", TOPIC_ALARM, msg);
      alarmAktif = true;
    } else if (alarmAktif) {
      client.publish(TOPIC_ALARM, "NORMAL");
      Serial.printf("[ALARM] Publish: %s -> NORMAL\n", TOPIC_ALARM);
      alarmAktif = false;
    }

    // ----- logika mode AUTO -----
    if (autoMode) applyAuto();
  }
}
