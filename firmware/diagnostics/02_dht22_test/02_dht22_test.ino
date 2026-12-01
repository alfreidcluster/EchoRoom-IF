/*
 * EchoRoom Diagnostic 02: 3-Pin DHT22 (AM2302) Temperature & Humidity Test
 *
 * Wiring (Top 3.3V Rail ONLY - unplug USB while wiring!):
 *   Check the PCB silkscreen labels on your 3-pin DHT22 module carefully!
 *   DHT22 '+' or 'VCC'  -> ESP32 3V3
 *   DHT22 '-' or 'GND'  -> ESP32 GND
 *   DHT22 'OUT' / 'DAT' -> ESP32 GPIO 4
 *
 * Placement tip: Place DHT22 at the far cool end of the breadboard away from ESP32 & MQ-135.
 */

#include <DHT.h>

static const uint8_t DHT_PIN  = 4;
static const uint8_t DHT_TYPE = DHT22;

DHT dht(DHT_PIN, DHT_TYPE);
unsigned long lastReadMs = 0;
uint32_t okCount = 0;
uint32_t failCount = 0;

void setup() {
  Serial.begin(115200);
  delay(800);
  Serial.println("\n================================================");
  Serial.println(" EchoRoom Test 02: 3-Pin DHT22 (GPIO 4)");
  Serial.println("================================================");
  Serial.println("Sampling every 2.5 seconds (DHT22 max rate is 0.5 Hz)...");

  dht.begin();
}

void loop() {
  unsigned long now = millis();
  if (now - lastReadMs < 2500) {
    return;
  }
  lastReadMs = now;

  float hum  = dht.readHumidity();
  float temp = dht.readTemperature(); // Celsius

  if (isnan(hum) || isnan(temp)) {
    failCount++;
    Serial.printf("[ERROR #%lu] Failed to read from DHT22 on GPIO 4!\n", (unsigned long)failCount);
    Serial.println("  Check: 1) PCB labels (+, OUT, -) match 3V3, GPIO 4, GND");
    Serial.println("         2) Top power rail is connected to ESP32 3V3 and GND");
    return;
  }

  okCount++;
  float heatIdx = dht.computeHeatIndex(temp, hum, false);
  Serial.printf("[DHT22 #%lu] Temp: %5.1f C  |  Humidity: %5.1f %%RH  |  Feels like: %5.1f C\n",
                (unsigned long)okCount, temp, hum, heatIdx);
}
