/*
  CHALLENGE - Level 2 (Menengah)
  Sistem Kontrol Jarak Jauh: Node-RED + EMQX + Wokwi (ESP32)

  Tambahan dari Level 1:
  - Subscribe iot/[NIM]/aktuator/pwm (0-255) -> kecerahan LED GPIO 2 (PWM/LEDC)
  - Publish alarm ke iot/[NIM]/alarm/suhu ketika suhu > 35 C

  Catatan: LED GPIO 2 dikendalikan lewat PWM.
    * switch ON  -> LED menyala pada kecerahan terakhir (awal: 255)
    * switch OFF -> LED mati (duty 0)
    * slider PWM -> duty langsung diubah; duty > 0 berarti status LED "ON"

  Broker : broker.emqx.io:1883 (publik, tanpa TLS)
  Library: PubSubClient, DHT sensor library, Adafruit Unified Sensor
*/

#include <WiFi.h>
#include <PubSubClient.h>
#include <DHT.h>

// ================= KONFIGURASI =================
const char* NIM = "2410020050";          // ganti dengan NIM kamu

const char* WIFI_SSID = "Wokwi-GUEST";
const char* WIFI_PASS = "";
const int   WIFI_CHANNEL = 6;

const char* MQTT_BROKER = "broker.emqx.io";
const int   MQTT_PORT = 1883;

#define DHT_PIN  15
#define DHT_TYPE DHT22
#define LED_PIN  2

const unsigned long INTERVAL_PUBLISH = 5000;   // 5 detik
const float BATAS_ALARM = 35.0;                // derajat Celsius

// PWM (LEDC)
const int PWM_FREQ = 5000;
const int PWM_RES  = 8;                        // 8 bit -> 0..255
const int PWM_CH   = 0;                        // dipakai pada core ESP32 versi 2.x

// ================= OBJEK & VARIABEL =================
WiFiClient espClient;
PubSubClient client(espClient);
DHT dht(DHT_PIN, DHT_TYPE);

char TOPIC_SUHU[64];
char TOPIC_LED[64];
char TOPIC_STATUS_LED[64];
char TOPIC_PWM[64];
char TOPIC_STATUS_PWM[64];
char TOPIC_ALARM[64];

int  ledDuty = 0;            // 0..255 (duty saat ini)
int  lastDuty = 255;         // kecerahan terakhir yang > 0
bool alarmAktif = false;
unsigned long lastPublish = 0;

// ================= PWM (kompatibel core 2.x dan 3.x) =================
void pwmSetup() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(LED_PIN, PWM_FREQ, PWM_RES);
#else
  ledcSetup(PWM_CH, PWM_FREQ, PWM_RES);
  ledcAttachPin(LED_PIN, PWM_CH);
#endif
}

void pwmWrite(int duty) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(LED_PIN, duty);
#else
  ledcWrite(PWM_CH, duty);
#endif
}

// ================= FUNGSI BANTU =================
void publishStatus() {
  const char* status = (ledDuty > 0) ? "ON" : "OFF";
  char buf[8];
  snprintf(buf, sizeof(buf), "%d", ledDuty);
  client.publish(TOPIC_STATUS_LED, status);
  client.publish(TOPIC_STATUS_PWM, buf);
  Serial.printf("[MQTT] Publish status: %s -> %s | %s -> %s\n",
                TOPIC_STATUS_LED, status, TOPIC_STATUS_PWM, buf);
}

void applyLed(int duty) {
  ledDuty = constrain(duty, 0, 255);
  if (ledDuty > 0) lastDuty = ledDuty;
  pwmWrite(ledDuty);
  Serial.printf("[AKTUATOR] LED GPIO %d -> duty %d/255 (%d%%)\n",
                LED_PIN, ledDuty, (ledDuty * 100) / 255);
  publishStatus();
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
    if (message == "ON") {
      applyLed(lastDuty);
    } else if (message == "OFF") {
      applyLed(0);
    } else {
      Serial.printf("[AKTUATOR] Perintah LED tidak dikenal: %s\n", message.c_str());
    }
  } else if (t == TOPIC_PWM) {
    applyLed(message.toInt());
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
      Serial.printf("[MQTT] Subscribe ke topik: %s dan %s\n", TOPIC_LED, TOPIC_PWM);
      publishStatus();
    } else {
      Serial.printf("[MQTT] Gagal, rc=%d. Coba lagi 2 detik...\n", client.state());
      delay(2000);
    }
  }
}

// ================= SETUP & LOOP =================
void setup() {
  Serial.begin(115200);
  pwmSetup();
  pwmWrite(0);
  dht.begin();

  snprintf(TOPIC_SUHU, sizeof(TOPIC_SUHU), "iot/%s/sensor/suhu", NIM);
  snprintf(TOPIC_LED, sizeof(TOPIC_LED), "iot/%s/aktuator/led", NIM);
  snprintf(TOPIC_STATUS_LED, sizeof(TOPIC_STATUS_LED), "iot/%s/status/led", NIM);
  snprintf(TOPIC_PWM, sizeof(TOPIC_PWM), "iot/%s/aktuator/pwm", NIM);
  snprintf(TOPIC_STATUS_PWM, sizeof(TOPIC_STATUS_PWM), "iot/%s/status/pwm", NIM);
  snprintf(TOPIC_ALARM, sizeof(TOPIC_ALARM), "iot/%s/alarm/suhu", NIM);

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
    char buf[16];
    dtostrf(suhu, 1, 1, buf);
    client.publish(TOPIC_SUHU, buf);
    Serial.printf("[SENSOR] Publish suhu: %s -> %s C\n", TOPIC_SUHU, buf);

    // Kirim ulang status tiap siklus agar dashboard selalu sinkron
    publishStatus();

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
  }
}
