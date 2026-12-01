#pragma once
#include <Arduino.h>

// ============================================================================
// EchoRoom Hardware Pin Mapping (Verified on MB-102 Breadboard)
// ============================================================================
static const uint8_t PIN_DHT22       = 4;   // 3-pin DHT22 DATA
static const int     PIN_I2C_SDA     = 21;  // GY-302 BH1750 SDA
static const int     PIN_I2C_SCL     = 22;  // GY-302 BH1750 SCL
static const uint8_t BH1750_I2C_ADDR = 0x23;// ADDR tied to GND
static const uint8_t PIN_PIR         = 13;  // HC-SR501 OUT (3.3V logic)
static const uint8_t PIN_MQ135_ADC   = 32;  // ADC1_CH4 via 10k/10k voltage divider

// ============================================================================
// Sampling & Dispatch Intervals (CONTEXT.md Section 6)
// ============================================================================
static const uint32_t PIR_POLL_INTERVAL_MS       = 100;    // 100 ms continuous PIR poll
static const uint32_t SENSOR_SAMPLE_INTERVAL_MS  = 5000;   // 5 s sensor sample tick
static const uint32_t TELEMETRY_SEND_INTERVAL_MS = 60000;  // 10 s cloud JSON dispatch
static const uint32_t BH1750_CONVERSION_WAIT_MS  = 200;    // >180 ms max high-res conversion

// ============================================================================
// Sensor Warm-Up & Baseline Parameters
// ============================================================================
static const uint32_t PIR_WARMUP_MS              = 60000;  // 60 s HC-SR501 stabilization
static const uint32_t GAS_WARMUP_MS              = 180000; // 180 s MQ-135 heater warm-up
static const float    GAS_BASELINE_UP_ALPHA      = 0.0005f;// Slow upward baseline factor/sample
static const float    MQ135_DIVIDER_RATIO        = 2.0f;   // 10k / 10k voltage divider (x2)

// ============================================================================
// Occupancy & Room Inference Thresholds (Calibrate in Step 4!)
// ============================================================================
static const uint32_t OCCUPANCY_TIMEOUT_BASE_S   = 600;    // 10 min base timeout
static const uint32_t MOTION_HISTORY_WINDOW_S    = 1800;   // 30 min rolling motion window
static const uint8_t  HIGH_ACTIVITY_MOTION_COUNT = 5;      // >= 5 motions -> timeout x2
static const uint8_t  NIGHT_START_HOUR_WIB       = 22;     // 22:00 WIB -> timeout x2
static const uint8_t  NIGHT_END_HOUR_WIB         = 6;      // 06:00 WIB

static const uint32_t LIGHT_ON_EMPTY_DELAY_S     = 300;    // Empty > 300 s triggers check
static const float    LUX_EMPTY_THRESHOLD_DAY    = 50.0f;  // Calibrate in daytime (06:00-18:00)
static const float    LUX_EMPTY_THRESHOLD_NIGHT  = 50.0f;  // Calibrate at night (18:00-06:00)

// ============================================================================
// Alert Hysteresis Thresholds (Rising-Edge Notifications Only)
// ============================================================================
static const float    AQ_ALARM_SET_INDEX         = 1.50f;  // Trigger alarm at >= 1.50
static const float    AQ_ALARM_CLEAR_INDEX       = 1.30f;  // Reset alarm at <= 1.30

static const float    TEMP_ALARM_SET_C           = 35.0f;  // Trigger alarm at >= 35.0 C
static const float    TEMP_ALARM_CLEAR_C         = 33.0f;  // Reset alarm at <= 33.0 C

// ============================================================================
// Offline Buffer, WiFi Backoff, NTP, & Watchdog
// ============================================================================
static const size_t   OFFLINE_BUFFER_CAPACITY    = 120;    // 120 entries (2 hours @ 60 s)
static const bool     ENABLE_LITTLEFS_BUFFER     = true;   // Persist ring buffer across reboots

static const uint32_t WIFI_BACKOFF_MIN_MS        = 2000;   // 2 s initial reconnect delay
static const uint32_t WIFI_BACKOFF_MAX_MS        = 60000;  // 60 s max reconnect delay

static const long     NTP_GMT_OFFSET_SEC         = 7 * 3600; // WIB (UTC+7)
static const int      NTP_DAYLIGHT_OFFSET_SEC    = 0;

static const uint32_t WATCHDOG_TIMEOUT_MS        = 30000;  // 30 s hardware task WDT
