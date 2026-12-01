#pragma once
#include <Arduino.h>

struct SensorReading {
  float tempC;
  bool  tempValid;

  float humPct;
  bool  humValid;

  float lux;
  bool  luxValid;

  float mqPinVolts;
  float mqAoVolts;
  float mqBaselineVolts;
  float aqIndex;
  bool  aqReady; // false during 180s warm-up

  bool  pirRawHigh;
  bool  pirWarmupDone;
};

struct InferenceState {
  bool     occupied;
  uint32_t activeTimeoutSec;
  uint8_t  recentMotionCount;
  uint32_t emptyDurationSec;

  bool     lightOnEmpty;
  bool     aqAlarm;
  bool     tempAlarm;

  // Rising-edge flags (true for a single evaluation cycle on false -> true transition)
  bool     aqAlarmRisingEdge;
  bool     tempAlarmRisingEdge;
};

// Compact POD struct (36 bytes) for the 120-entry RAM + LittleFS ring buffer
struct TelemetryRecord {
  uint32_t ts;
  float    temp;
  float    hum;
  float    lux;
  float    aqIndex;
  int16_t  rssi;
  uint8_t  flags; // bit0:ts_synced, bit1:occupied, bit2:light_on_empty, bit3:aq_alarm, bit4:temp_alarm
  uint8_t  validMask; // bit0:temp, bit1:hum, bit2:lux, bit3:aqIndex, bit4:rssi
};

enum TelemetryFlagBits : uint8_t {
  TFLAG_TS_SYNCED      = (1 << 0),
  TFLAG_OCCUPIED       = (1 << 1),
  TFLAG_LIGHT_ON_EMPTY = (1 << 2),
  TFLAG_AQ_ALARM       = (1 << 3),
  TFLAG_TEMP_ALARM     = (1 << 4),
};

enum TelemetryValidBits : uint8_t {
  TVALID_TEMP = (1 << 0),
  TVALID_HUM  = (1 << 1),
  TVALID_LUX  = (1 << 2),
  TVALID_AQ   = (1 << 3),
  TVALID_RSSI = (1 << 4),
};
