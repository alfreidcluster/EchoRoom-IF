#include "sensor_manager.h"
#include <Wire.h>
#include <math.h>

SensorManager::SensorManager()
  : dht_(PIN_DHT22, DHT22),
    reading_{},
    bootMs_(0),
    lastPirPollMs_(0),
    lastSampleMs_(0),
    bhTriggered_(false),
    bhTriggerMs_(0),
    lastPirState_(false),
    baselineInitialized_(false),
    dhtFailStreak_(0) {}

void SensorManager::begin() {
  bootMs_ = millis();

  pinMode(PIN_PIR, INPUT);
  lastPirState_ = (digitalRead(PIN_PIR) == HIGH);

  analogSetPinAttenuation(PIN_MQ135_ADC, ADC_11db);

  // 50 kHz I2C with one-shot high-res mode verified on MB-102 + ESP32 Core 4.0.0
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 50000UL);
  Wire.setTimeOut(80);

  dht_.begin();

  // Kick off initial BH1750 conversion shortly after boot
  bhTriggered_ = triggerBH1750OneShot();
  bhTriggerMs_ = bootMs_;
  lastSampleMs_ = bootMs_;
}

uint32_t SensorManager::gasWarmupRemainingSec(uint32_t nowMs) const {
  uint32_t elapsed = nowMs - bootMs_;
  if (elapsed >= GAS_WARMUP_MS) return 0;
  return (GAS_WARMUP_MS - elapsed) / 1000;
}

uint32_t SensorManager::pirWarmupRemainingSec(uint32_t nowMs) const {
  uint32_t elapsed = nowMs - bootMs_;
  if (elapsed >= PIR_WARMUP_MS) return 0;
  return (PIR_WARMUP_MS - elapsed) / 1000;
}

bool SensorManager::triggerBH1750OneShot() {
  for (int attempt = 0; attempt < 2; attempt++) {
    Wire.beginTransmission(BH1750_I2C_ADDR);
    Wire.write(0x01); // POWER_ON
    if (Wire.endTransmission() != 0) {
      delayMicroseconds(2000);
      continue;
    }
    Wire.beginTransmission(BH1750_I2C_ADDR);
    Wire.write(0x20); // ONE_TIME_HIGH_RES_MODE (resets framing every sample)
    if (Wire.endTransmission() == 0) {
      return true;
    }
    delayMicroseconds(2000);
  }
  return false;
}

bool SensorManager::collectBH1750Lux(float& outLux) {
  if (Wire.requestFrom(BH1750_I2C_ADDR, (size_t)2) != 2) {
    return false;
  }
  uint16_t raw = ((uint16_t)Wire.read() << 8) | (uint16_t)Wire.read();
  outLux = raw / 1.2f;
  return true;
}

float SensorManager::readMQ135PinVolts() {
  uint32_t mvSum = 0;
  for (int i = 0; i < 16; i++) {
    mvSum += analogReadMilliVolts(PIN_MQ135_ADC);
    delayMicroseconds(200);
  }
  return (mvSum / 16.0f) / 1000.0f;
}

bool SensorManager::update(uint32_t nowMs, bool& outPirRisingEdge) {
  outPirRisingEdge = false;

  // 1. Poll PIR every 100 ms
  if (nowMs - lastPirPollMs_ >= PIR_POLL_INTERVAL_MS) {
    lastPirPollMs_ = nowMs;
    bool curPir = (digitalRead(PIN_PIR) == HIGH);
    bool pirWarm = ((nowMs - bootMs_) >= PIR_WARMUP_MS);

    if (pirWarm && !reading_.pirWarmupDone) {
      // Transitioning out of 60s PIR warm-up: sync state cleanly
      reading_.pirWarmupDone = true;
      lastPirState_ = curPir;
      if (curPir) {
        outPirRisingEdge = true;
      }
    } else if (pirWarm) {
      if (curPir && !lastPirState_) {
        outPirRisingEdge = true;
      }
      lastPirState_ = curPir;
    }
    reading_.pirRawHigh = curPir;
  }

  // 2. Non-blocking BH1750 pre-trigger ~250 ms before the 5 s sample tick
  uint32_t sinceSample = nowMs - lastSampleMs_;
  if (!bhTriggered_ && sinceSample >= (SENSOR_SAMPLE_INTERVAL_MS - BH1750_CONVERSION_WAIT_MS - 50)) {
    bhTriggered_ = triggerBH1750OneShot();
    bhTriggerMs_ = nowMs;
  }

  // 3. Collect all sensors every 5000 ms
  if (sinceSample < SENSOR_SAMPLE_INTERVAL_MS) {
    return false;
  }
  lastSampleMs_ = nowMs;

  // Read BH1750 (if pre-trigger didn't fire or wasn't ready yet, fallback cleanly)
  float luxVal = 0.0f;
  if (bhTriggered_ && (nowMs - bhTriggerMs_) >= BH1750_CONVERSION_WAIT_MS && collectBH1750Lux(luxVal)) {
    reading_.lux = luxVal;
    reading_.luxValid = true;
  } else {
    reading_.luxValid = false;
  }
  bhTriggered_ = false;

  // Read DHT22 (tolerate up to 2 transient 1-wire checksum misses before invalidating)
  float t = dht_.readTemperature();
  float h = dht_.readHumidity();
  if (!isnan(t) && !isnan(h)) {
    reading_.tempC = t;
    reading_.humPct = h;
    reading_.tempValid = true;
    reading_.humValid = true;
    dhtFailStreak_ = 0;
  } else {
    dhtFailStreak_++;
    if (dhtFailStreak_ >= 3) {
      reading_.tempValid = false;
      reading_.humValid = false;
    }
  }

  // Read MQ-135 via 10k/10k divider on GPIO 32 (ADC1_CH4)
  reading_.mqPinVolts = readMQ135PinVolts();
  reading_.mqAoVolts  = reading_.mqPinVolts * MQ135_DIVIDER_RATIO;

  if ((nowMs - bootMs_) < GAS_WARMUP_MS) {
    reading_.aqReady = false;
    reading_.aqIndex = 0.0f;
  } else {
    float cleanFloorAo = (reading_.mqAoVolts < 0.05f) ? 0.05f : reading_.mqAoVolts;
    if (!baselineInitialized_) {
      reading_.mqBaselineVolts = cleanFloorAo;
      baselineInitialized_ = true;
    } else {
      // Asymmetric baseline: instant drop to new minimum, slow upward drift (0.0005 / sample)
      if (cleanFloorAo < reading_.mqBaselineVolts) {
        reading_.mqBaselineVolts = cleanFloorAo;
      } else {
        reading_.mqBaselineVolts += (cleanFloorAo - reading_.mqBaselineVolts) * GAS_BASELINE_UP_ALPHA;
      }
    }
    reading_.aqIndex = cleanFloorAo / reading_.mqBaselineVolts;
    reading_.aqReady = true;
  }

  return true;
}
