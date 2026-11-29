/*
  CHALLENGE - Level 1 (Dasar)
  Sistem Kontrol Jarak Jauh: Node-RED + EMQX + Wokwi (ESP32)

  - DHT22 (GPIO 15) -> publish suhu tiap 5 detik ke  iot/[NIM]/sensor/suhu
  - Subscribe       -> iot/[NIM]/aktuator/led  ("ON"/"OFF") mengendalikan LED GPIO 2
  - Feedback        -> publish status LED ke   iot/[NIM]/status/led

  Broker : broker.emqx.io:1883 (publik, tanpa TLS)
  Library: PubSubClient, DHT sensor library, Adafruit Unified Sensor
*/

#include <WiFi.h>
#include <PubSubClient.h>
#include <DHT.h>

// ================= KONFIGURASI =================
const char* NIM = "2410020050";          // ganti dengan NIM kamu

const char* WIFI_SSID = "Wokwi-GUEST";   // WiFi bawaan Wokwi
const char* WIFI_PASS = "";
const int   WIFI_CHANNEL = 6;

const char* MQTT_BROKER = "broker.emqx.io";
const int   MQTT_PORT = 1883;

#define DHT_PIN  15
#define DHT_TYPE DHT22
#define LED_PIN  2

const unsigned long INTERVAL_PUBLISH = 5000;   // 5 detik

// ================= OBJEK & VARIABEL =================
WiFiClient espClient;
PubSubClient client(espClient);
DHT dht(DHT_PIN, DHT_TYPE);

char TOPIC_SUHU[64];
char TOPIC_LED[64];
char TOPIC_STATUS_LED[64];

bool ledState = false;
unsigned long lastPublish = 0;

// ================= FUNGSI BANTU =================
void publishStatusLed() {
  const char* status = ledState ? "ON" : "OFF";
  client.publish(TOPIC_STATUS_LED, status);
  Serial.printf("[MQTT] Publish status: %s -> %s\n", TOPIC_STATUS_LED, status);
}

void setLed(bool on) {
  ledState = on;
  digitalWrite(LED_PIN, on ? HIGH : LOW);
  Serial.printf("[AKTUATOR] LED GPIO %d -> %s\n", LED_PIN, on ? "ON" : "OFF");
  publishStatusLed();                    // feedback ke broker
}

// ================= CALLBACK MQTT =================
void callback(char* topic, byte* payload, unsigned int length) {
  String message;
  for (unsigned int i = 0; i < length; i++) {
    message += (char)payload[i];
  }
  message.trim();
  Serial.printf("[MQTT] Pesan masuk [%s]: %s\n", topic, message.c_str());

  if (String(topic) == TOPIC_LED) {
    if (message == "ON") {
      setLed(true);
    } else if (message == "OFF") {
      setLed(false);
    } else {
      Serial.printf("[AKTUATOR] Perintah tidak dikenal: %s\n", message.c_str());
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
      client.subscribe(TOPIC_LED);       // subscribe di sini agar aktif lagi setelah reconnect
      Serial.printf("[MQTT] Subscribe ke topik: %s\n", TOPIC_LED);
      publishStatusLed();                // status awal
    } else {
      Serial.printf("[MQTT] Gagal, rc=%d. Coba lagi 2 detik...\n", client.state());
      delay(2000);
    }
  }
}

// ================= SETUP & LOOP =================
void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);
  dht.begin();

  snprintf(TOPIC_SUHU, sizeof(TOPIC_SUHU), "iot/%s/sensor/suhu", NIM);
  snprintf(TOPIC_LED, sizeof(TOPIC_LED), "iot/%s/aktuator/led", NIM);
  snprintf(TOPIC_STATUS_LED, sizeof(TOPIC_STATUS_LED), "iot/%s/status/led", NIM);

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
    // (misalnya setelah halaman dashboard dibuka atau Node-RED di-Deploy)
    publishStatusLed();
  }
}
