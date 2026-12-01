/*
 * EchoRoom Diagnostic 01: I2C Scanner + GY-302 BH1750 Light Sensor Test
 *
 * Wiring (Top 3.3V Rail ONLY - unplug USB while wiring!):
 *   GY-302 VCC  -> ESP32 3V3
 *   GY-302 GND  -> ESP32 GND
 *   GY-302 SDA  -> ESP32 GPIO 21
 *   GY-302 SCL  -> ESP32 GPIO 22
 *   GY-302 ADDR -> ESP32 GND (locks I2C address to 0x23)
 */

#include <Wire.h>
#include "esp32-hal-i2c.h"

static const int I2C_SDA_PIN = 21;
static const int I2C_SCL_PIN = 22;
static const uint8_t BH1750_DEFAULT_ADDR = 0x23;
static const uint8_t BH1750_ALT_ADDR     = 0x5C;

bool sensorReady = false;
uint8_t activeAddr = BH1750_DEFAULT_ADDR;
uint8_t failStreak = 0;
unsigned long lastPollMs = 0;

uint8_t scanI2CBus() {
  Serial.println("\n--- Scanning I2C bus (SDA=21, SCL=22) ---");
  uint8_t foundCount = 0;
  uint8_t detectedBhAddr = 0;

  for (uint8_t addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    uint8_t err = Wire.endTransmission();
    if (err == 0) {
      foundCount++;
      Serial.printf("  [FOUND] I2C device at 0x%02X", addr);
      if (addr == BH1750_DEFAULT_ADDR) {
        Serial.print(" -> GY-302 BH1750 (expected default address!)");
        detectedBhAddr = addr;
      } else if (addr == BH1750_ALT_ADDR) {
        Serial.print(" -> GY-302 BH1750 (ADDR pin is HIGH; tie ADDR to GND for 0x23)");
        detectedBhAddr = addr;
      }
      Serial.println();
    }
  }

  if (foundCount == 0) {
    Serial.println("  [INFO] No I2C devices found yet.");
    Serial.println("         Check VCC->3V3, GND->GND, SDA->21, SCL->22.");
  }
  return detectedBhAddr;
}

void tryInitBH1750() {
  uint8_t addr = scanI2CBus();
  if (addr != 0) {
    activeAddr = addr;
    sensorReady = true;
    lastPollMs = millis();
    Serial.printf("[OK] BH1750 ready at 0x%02X (using ONE_TIME_HIGH_RES_MODE 0x20).\n\n", activeAddr);
  }
}

void setup() {
  Serial.begin(115200);
  delay(800);
  Serial.println("\n================================================");
  Serial.println(" EchoRoom Test 01: I2C Scanner + GY-302 BH1750");
  Serial.println("================================================");

  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN, 50000UL);
  Wire.setTimeOut(100);
  tryInitBH1750();
}

void loop() {
  unsigned long now = millis();

  if (!sensorReady) {
    if (now - lastPollMs >= 3000) {
      lastPollMs = now;
      tryInitBH1750();
    }
    return;
  }

  if (now - lastPollMs >= 1000) {
    lastPollMs = now;

    // Trigger fresh one-shot high-res measurement (resets byte framing every sample)
    Wire.beginTransmission(activeAddr);
    Wire.write(0x01); // POWER_ON
    uint8_t e1 = Wire.endTransmission();
    delay(5);

    Wire.beginTransmission(activeAddr);
    Wire.write(0x20); // ONE_TIME_HIGH_RES_MODE
    uint8_t e2 = Wire.endTransmission();

    if (e1 != 0 || e2 != 0) {
      failStreak++;
      Serial.printf("[WARN] BH1750 trigger NACK (e1=%u, e2=%u) #%u\n", e1, e2, failStreak);
      if (failStreak >= 3) {
        sensorReady = false;
        failStreak = 0;
      }
      return;
    }

    delay(190); // Max conversion time for high-res mode is 180 ms
    size_t got = Wire.requestFrom(activeAddr, (size_t)2);

    if (got != 2) {
      failStreak++;
      Serial.printf("[WARN] BH1750 read miss #%u (check loose jumper/solder if frequent)\n", failStreak);
      if (failStreak >= 3) {
        Serial.println("[WARN] 3 consecutive misses - re-scanning I2C bus...");
        sensorReady = false;
        failStreak = 0;
      }
      return;
    }

    failStreak = 0;
    uint16_t raw = ((uint16_t)Wire.read() << 8) | (uint16_t)Wire.read();
    float lux = raw / 1.2f;

    const char* level = "BRIGHT";
    if (lux < 5.0f)        level = "DARK (covered)";
    else if (lux < 50.0f)  level = "DIM";
    else if (lux < 300.0f) level = "INDOOR NORMAL";

    Serial.printf("[BH1750 0x%02X] Light: %7.1f lux  (raw=%5u)  |  %s\n", activeAddr, lux, raw, level);
  }
}
