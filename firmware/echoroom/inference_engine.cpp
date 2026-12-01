#include "inference_engine.h"

InferenceEngine::InferenceEngine()
  : motionRingMs_{},
    motionHead_(0),
    motionCount_(0),
    everOccupied_(false),
    lastMotionActiveMs_(0),
    emptySinceMs_(0),
    pendingAqEdge_(false),
    pendingTempEdge_(false),
    state_{} {
  state_.activeTimeoutSec = OCCUPANCY_TIMEOUT_BASE_S;
}

void InferenceEngine::begin(uint32_t bootMs) {
  emptySinceMs_ = bootMs;
}

void InferenceEngine::notifyPirState(uint32_t nowMs, bool pirWarmupDone, bool pirRawHigh, bool pirRisingEdge) {
  if (!pirWarmupDone) return;

  if (pirRisingEdge) {
    motionRingMs_[motionHead_] = nowMs;
    motionHead_ = (motionHead_ + 1) % MOTION_RING_SIZE;
    if (motionCount_ < MOTION_RING_SIZE) {
      motionCount_++;
    }
  }

  if (pirRawHigh || pirRisingEdge) {
    everOccupied_ = true;
    lastMotionActiveMs_ = nowMs;
    state_.occupied = true;
  }
}

uint8_t InferenceEngine::countRecentMotions(uint32_t nowMs) const {
  const uint32_t windowMs = MOTION_HISTORY_WINDOW_S * 1000UL;
  uint8_t count = 0;
  for (size_t i = 0; i < motionCount_; i++) {
    size_t idx = (motionHead_ + MOTION_RING_SIZE - 1 - i) % MOTION_RING_SIZE;
    if ((nowMs - motionRingMs_[idx]) <= windowMs) {
      count++;
    }
  }
  return count;
}

bool InferenceEngine::isNightHour(int hourWib) const {
  if (hourWib < 0) return false;
  return (hourWib >= NIGHT_START_HOUR_WIB || hourWib < NIGHT_END_HOUR_WIB);
}

void InferenceEngine::evaluate(uint32_t nowMs, const SensorReading& s, bool timeSynced, int localHourWib) {
  // 1. Adaptive occupancy timeout calculation
  uint8_t recentMotions = countRecentMotions(nowMs);
  uint32_t timeoutSec = OCCUPANCY_TIMEOUT_BASE_S;

  if (recentMotions >= HIGH_ACTIVITY_MOTION_COUNT) {
    timeoutSec *= 2;
  }
  if (timeSynced && isNightHour(localHourWib)) {
    timeoutSec *= 2;
  }

  state_.recentMotionCount = recentMotions;
  state_.activeTimeoutSec  = timeoutSec;

  bool prevOccupied = state_.occupied;
  if (!everOccupied_) {
    state_.occupied = false;
  } else if (s.pirWarmupDone && s.pirRawHigh) {
    lastMotionActiveMs_ = nowMs;
    state_.occupied = true;
  } else {
    state_.occupied = ((nowMs - lastMotionActiveMs_) < (timeoutSec * 1000UL));
  }

  if (prevOccupied && !state_.occupied) {
    emptySinceMs_ = nowMs;
  }

  if (state_.occupied) {
    state_.emptyDurationSec = 0;
  } else {
    state_.emptyDurationSec = (nowMs - emptySinceMs_) / 1000UL;
  }

  // 2. "Light on while room is empty" inference (> 300s empty AND lux > calibrated threshold)
  float luxThresh = LUX_EMPTY_THRESHOLD_NIGHT;
  if (timeSynced && localHourWib >= 6 && localHourWib < 18) {
    luxThresh = LUX_EMPTY_THRESHOLD_DAY;
  }
  state_.lightOnEmpty = (!state_.occupied) &&
                        (state_.emptyDurationSec >= LIGHT_ON_EMPTY_DELAY_S) &&
                        s.luxValid &&
                        (s.lux > luxThresh);

  // 3. Air quality alarm with hysteresis (set >= 1.50, reset <= 1.30)
  bool prevAqAlarm = state_.aqAlarm;
  if (!s.aqReady) {
    state_.aqAlarm = false;
  } else if (!state_.aqAlarm && s.aqIndex >= AQ_ALARM_SET_INDEX) {
    state_.aqAlarm = true;
  } else if (state_.aqAlarm && s.aqIndex <= AQ_ALARM_CLEAR_INDEX) {
    state_.aqAlarm = false;
  }
  if (!prevAqAlarm && state_.aqAlarm) {
    pendingAqEdge_ = true;
    state_.aqAlarmRisingEdge = true;
  } else {
    state_.aqAlarmRisingEdge = false;
  }

  // 4. Temperature alarm with hysteresis (set >= 35.0 C, reset <= 33.0 C)
  bool prevTempAlarm = state_.tempAlarm;
  if (s.tempValid) {
    if (!state_.tempAlarm && s.tempC >= TEMP_ALARM_SET_C) {
      state_.tempAlarm = true;
    } else if (state_.tempAlarm && s.tempC <= TEMP_ALARM_CLEAR_C) {
      state_.tempAlarm = false;
    }
  }
  if (!prevTempAlarm && state_.tempAlarm) {
    pendingTempEdge_ = true;
    state_.tempAlarmRisingEdge = true;
  } else {
    state_.tempAlarmRisingEdge = false;
  }
}

void InferenceEngine::consumeAlertEdges(bool& outAqEdge, bool& outTempEdge) {
  outAqEdge = pendingAqEdge_;
  outTempEdge = pendingTempEdge_;
  pendingAqEdge_ = false;
  pendingTempEdge_ = false;
}
