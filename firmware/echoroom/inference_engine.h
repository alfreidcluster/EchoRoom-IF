#pragma once
#include <Arduino.h>
#include "config.h"
#include "types.h"

class InferenceEngine {
public:
  InferenceEngine();
  void begin(uint32_t bootMs);

  // Called immediately when PIR rising edge occurs or while PIR stays HIGH
  void notifyPirState(uint32_t nowMs, bool pirWarmupDone, bool pirRawHigh, bool pirRisingEdge);

  // Evaluates occupancy timeout, light_on_empty, and hysteresis alarms.
  // Clear rising-edge flags after consuming them via consumeAlertEdges().
  void evaluate(uint32_t nowMs, const SensorReading& s, bool timeSynced, int localHourWib);

  const InferenceState& state() const { return state_; }
  void consumeAlertEdges(bool& outAqEdge, bool& outTempEdge);

private:
  uint8_t countRecentMotions(uint32_t nowMs) const;
  bool isNightHour(int hourWib) const;

  static const size_t MOTION_RING_SIZE = 64;
  uint32_t motionRingMs_[MOTION_RING_SIZE];
  size_t   motionHead_;
  size_t   motionCount_;

  bool     everOccupied_;
  uint32_t lastMotionActiveMs_;
  uint32_t emptySinceMs_;

  bool     pendingAqEdge_;
  bool     pendingTempEdge_;

  InferenceState state_;
};
