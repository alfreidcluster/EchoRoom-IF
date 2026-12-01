/*
 * EchoRoom Diagnostic 05: All 4 Sensors + Active WiFi Radio Stress Test
 *
 * Verifies that BH1750 (I2C 21/22), DHT22 (GPIO 4), HC-SR501 (GPIO 13),
 * and MQ-135 (GPIO 32 / ADC1_CH4) all read cleanly together while the
 * ESP32 WiFi radio is powered on and actively scanning (no ADC2 conflict,
 * no USB power brownout).
 */

#include <WiFi.h>
#include <Wire.h>
#include <DHT.h>
#include <ArduinoJson.h>

static const int I2C_SDA_PIN  = 21;
static const int I2C_SCL_PIN  = 22;
static const uint8_t BH_ADDR  = 0x23;
static const uint8_t DHT_PIN  = 4;
static const uint8_t PIR_PIN  = 13;
static const uint8_t MQ_PIN   = 32;

DHT dht(DHT_PIN, DHT22);

bool bhReady = false;
bool motionLatched = false;
unsigned long lastPirMs = 0;
unsigned long lastSampleMs = 0;
unsigned long lastWifiScanMs = 0;
int lastWifiCount = -1;

bool initBH1750Raw() {
  Wire.beginTransmission(BH_ADDR);
  return (Wire.endTransmission() == 0);
}

float readBH1750Lux() {
  for (int attempt = 0; attempt < 2; attempt++) {
    Wire.beginTransmission(BH_ADDR);
    Wire.write(0x01); // POWER_ON
    if (Wire.endTransmission() != 0) { delay(10); continue; }
    delay(5);
    Wire.beginTransmission(BH_ADDR);
    Wire.write(0x20); // ONE_TIME_HIGH_RES_MODE
    if (Wire.endTransmission() != 0) { delay(10); continue; }
    delay(190);
    if (Wire.requestFrom(BH_ADDR, (size_t)2) == 2) {
      uint16_t raw = ((uint16_t)Wire.read() << 8) | (uint16_t)Wire.read();
      return raw / 1.2f;
    }
    delay(10);
  }
  return -1.0f;
}

void setup() {
  Serial.begin(115200);
  delay(800);
  Serial.println("\n============================================================");
  Serial.println(" EchoRoom Test 05: All 4 Sensors + Active WiFi Radio Check");
  Serial.println("============================================================");

  pinMode(PIR_PIN, INPUT);
  analogSetPinAttenuation(MQ_PIN, ADC_11db);

  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN, 50000UL);
  Wire.setTimeOut(100);
  bhReady = initBH1750Raw();
  Serial.printf("[INIT] BH1750 (0x23): %s\n", bhReady ? "OK" : "NOT FOUND");

  dht.begin();
  Serial.println("[INIT] DHT22 (GPIO 4): started");

  WiFi.mode(WIFI_STA);
  WiFi.disconnect(true);
  delay(100);
  WiFi.scanNetworks(true); // async scan exercises 2.4 GHz radio current draw & ADC coexistence
  Serial.println("[INIT] WiFi STA radio active (async network scan started)\n");
}

void loop() {
  unsigned long now = millis();

  // Poll PIR every 100 ms
  if (now - lastPirMs >= 100) {
    lastPirMs = now;
    if (digitalRead(PIR_PIN) == HIGH) {
      motionLatched = true;
    }
  }

  // Check async WiFi scan completion and re-trigger every 15 s
  int scanRes = WiFi.scanComplete();
  if (scanRes >= 0) {
    lastWifiCount = scanRes;
    WiFi.scanDelete();
  }
  if (now - lastWifiScanMs >= 15000 && WiFi.scanComplete() == WIFI_SCAN_FAILED) {
    lastWifiScanMs = now;
    WiFi.scanNetworks(true);
  }

  // Sample all sensors every 5 seconds
  if (now - lastSampleMs >= 5000) {
    lastSampleMs = now;

    float temp = dht.readTemperature();
    float hum  = dht.readHumidity();
    float lux  = readBH1750Lux();

    uint32_t mvSum = 0;
    for (int i = 0; i < 16; i++) {
      mvSum += analogReadMilliVolts(MQ_PIN);
      delay(2);
    }
    float vPin = (mvSum / 16) / 1000.0f;

    JsonDocument doc;
    doc["uptime_s"] = now / 1000;
    if (!isnan(temp)) doc["temp"] = serialized(String(temp, 1)); else doc["temp"] = nullptr;
    if (!isnan(hum))  doc["hum"]  = serialized(String(hum, 1));  else doc["hum"]  = nullptr;
    if (lux >= 0.0f)  doc["lux"]  = serialized(String(lux, 1));  else doc["lux"]  = nullptr;
    doc["mq_v_pin"] = serialized(String(vPin, 2));
    doc["mq_v_ao"]  = serialized(String(vPin * 2.0f, 2));
    doc["pir_now"]  = (digitalRead(PIR_PIN) == HIGH);
    doc["pir_5s"]   = motionLatched;
    doc["wifi_aps"] = lastWifiCount;

    serializeJson(doc, Serial);
    Serial.println();

    motionLatched = (digitalRead(PIR_PIN) == HIGH);
  }
}
