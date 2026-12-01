#pragma once
#include <Arduino.h>
#include <DHT.h>
#include "config.h"
#include "types.h"

class SensorManager {
public:
  SensorManager();
  void begin();

  // Call continuously in loop(); handles 100 ms PIR polling and non-blocking 5 s sampling.
  // Returns true whenever a new 5-second sensor sample has just completed.
  bool update(uint32_t nowMs, bool& outPirRisingEdge);

  const SensorReading& latest() const { return reading_; }
  uint32_t gasWarmupRemainingSec(uint32_t nowMs) const;
  uint32_t pirWarmupRemainingSec(uint32_t nowMs) const;

private:
  bool triggerBH1750OneShot();
  bool collectBH1750Lux(float& outLux);
  float readMQ135PinVolts();

  DHT dht_;
  SensorReading reading_;

  uint32_t bootMs_;
  uint32_t lastPirPollMs_;
  uint32_t lastSampleMs_;

  bool bhTriggered_;
  uint32_t bhTriggerMs_;

  bool lastPirState_;
  bool baselineInitialized_;
  uint8_t dhtFailStreak_;
};
