/*
 * EchoRoom - ESP32 Smart Room Monitor Firmware (Phase 2 Core)
 *
 * Implements CONTEXT.md Sections 4-7:
 *  - 100 ms continuous HC-SR501 PIR polling (GPIO 13) after 60 s stabilization
 *  - 5 s non-blocking sampling of GY-302 BH1750 (I2C 21/22), DHT22 (GPIO 4),
 *    and MQ-135 via 10k/10k divider on GPIO 32 (ADC1_CH4)
 *  - 180 s MQ-135 warm-up (aq_index = null) + asymmetric clean-air baseline
 *  - Adaptive occupancy timeout (600 s base, x2 high activity, x2 night WIB)
 *  - Automatic inference: light_on_empty (> 300 s empty & lux > threshold)
 *  - Rising-edge hysteresis alerts (AQ: 1.5/1.3, Temp: 35/33 C) -> Telegram
 *  - 60 s telemetry JSON push to Firebase RTDB (Mozilla Root CA TLS verified)
 *  - 120-entry FIFO offline ring buffer (RAM + LittleFS flash persistence)
 *  - Non-blocking WiFi exponential backoff (2 s..60 s), WIB NTP, OTA, & WDT
 */

#include <Arduino.h>
#include "esp_task_wdt.h"

#include "config.h"
#include "types.h"
#include "sensor_manager.h"
#include "inference_engine.h"
#include "offline_buffer.h"
#include "network_manager.h"

SensorManager   sensors;
InferenceEngine inference;
OfflineBuffer   offlineBuf;
CloudSyncManager  network;

uint32_t lastTelemetryMs     = 0;
uint32_t lastBufferDrainMs   = 0;
bool     lastReportedPirRaw  = false;

void printLiveMonitorJson(uint32_t nowMs) {
  const SensorReading& s   = sensors.latest();
  const InferenceState& st = inference.state();

  JsonDocument doc;
  doc["uptime_s"]       = nowMs / 1000UL;
  if (s.tempValid) doc["temp"] = serialized(String(s.tempC, 1));
  if (s.humValid)  doc["hum"]  = serialized(String(s.humPct, 1));
  if (s.luxValid)  doc["lux"]  = serialized(String(s.lux, 1));
  doc["mq_pin_v"]       = serialized(String(s.mqPinVolts, 2));
  doc["mq_ao_v"]        = serialized(String(s.mqAoVolts, 2));
  doc["mq_base_v"]      = serialized(String(s.mqBaselineVolts, 2));
  doc["aq_ready"]       = s.aqReady;
  doc["aq_warmup_s"]    = sensors.gasWarmupRemainingSec(nowMs);
  if (s.aqReady) doc["aq_index"] = serialized(String(s.aqIndex, 2));
  doc["pir_raw"]        = s.pirRawHigh;
  doc["pir_warmup_s"]   = sensors.pirWarmupRemainingSec(nowMs);
  doc["occupied"]       = st.occupied;
  doc["timeout_s"]      = st.activeTimeoutSec;
  doc["motions_30m"]    = st.recentMotionCount;
  doc["empty_s"]        = st.emptyDurationSec;
  doc["light_on_empty"] = st.lightOnEmpty;
  doc["aq_alarm"]       = st.aqAlarm;
  doc["temp_alarm"]     = st.tempAlarm;
  doc["wifi"]           = network.isWifiConnected();
  doc["rssi"]           = network.isWifiConnected() ? network.currentRssi() : 0;
  doc["buf_count"]      = offlineBuf.count();

  Serial.print("[LIVE_JSON] ");
  serializeJson(doc, Serial);
  Serial.println();
}

TelemetryRecord buildTelemetrySnapshot(uint32_t nowMs) {
  const SensorReading& s  = sensors.latest();
  const InferenceState& st = inference.state();

  bool synced = false;
  TelemetryRecord rec{};
  rec.ts = network.currentTimestamp(nowMs, synced);

  rec.flags = 0;
  if (synced)          rec.flags |= TFLAG_TS_SYNCED;
  if (st.occupied)     rec.flags |= TFLAG_OCCUPIED;
  if (st.lightOnEmpty) rec.flags |= TFLAG_LIGHT_ON_EMPTY;
  if (st.aqAlarm)      rec.flags |= TFLAG_AQ_ALARM;
  if (st.tempAlarm)    rec.flags |= TFLAG_TEMP_ALARM;

  rec.validMask = 0;
  if (s.tempValid) { rec.temp = s.tempC;     rec.validMask |= TVALID_TEMP; }
  if (s.humValid)  { rec.hum  = s.humPct;    rec.validMask |= TVALID_HUM;  }
  if (s.luxValid)  { rec.lux  = s.lux;       rec.validMask |= TVALID_LUX;  }
  if (s.aqReady)   { rec.aqIndex = s.aqIndex; rec.validMask |= TVALID_AQ;  }

  if (network.isWifiConnected()) {
    rec.rssi = network.currentRssi();
    rec.validMask |= TVALID_RSSI;
  }

  return rec;
}

void printSampleDiagnostic(uint32_t nowMs) {
  const SensorReading& s   = sensors.latest();
  const InferenceState& st = inference.state();
  uint32_t gasRem = sensors.gasWarmupRemainingSec(nowMs);
  uint32_t pirRem = sensors.pirWarmupRemainingSec(nowMs);

  Serial.printf("[5s SAMPLE t=%4lus] T=%sC H=%s%% Lux=%s | MQ_ao=%.2fV base=%.2fV AQ=%s | Occ=%s(to=%lus,m=%u,emp=%lus) LightEmpty=%s | Buf=%u\n",
                (unsigned long)(nowMs / 1000UL),
                s.tempValid ? String(s.tempC, 1).c_str() : "ERR",
                s.humValid  ? String(s.humPct, 1).c_str() : "ERR",
                s.luxValid  ? String(s.lux, 0).c_str() : "ERR",
                s.mqAoVolts,
                s.mqBaselineVolts,
                s.aqReady ? String(s.aqIndex, 2).c_str() : (String("warmup(") + gasRem + "s)").c_str(),
                pirRem > 0 ? (String("pir_wait(") + pirRem + "s)").c_str() : (st.occupied ? "YES" : "NO"),
                (unsigned long)st.activeTimeoutSec,
                (unsigned)st.recentMotionCount,
                (unsigned long)st.emptyDurationSec,
                st.lightOnEmpty ? "YES" : "no",
                (unsigned)offlineBuf.count());
}

void handleRisingEdgeAlerts() {
  bool aqEdge = false;
  bool tempEdge = false;
  inference.consumeAlertEdges(aqEdge, tempEdge);

  const SensorReading& s = sensors.latest();

  if (aqEdge) {
    String msg = String("[EchoRoom Alert] Gas/smoke level rose to ") +
                 String(s.aqIndex, 2) + "x baseline (threshold " + String(AQ_ALARM_SET_INDEX, 1) + "x).";
    Serial.println(msg);
    network.sendTelegramAlert(msg);
  }

  if (tempEdge) {
    String msg = String("[EchoRoom Alert] Room temperature reached ") +
                 String(s.tempC, 1) + " C (threshold " + String(TEMP_ALARM_SET_C, 1) + " C).";
    Serial.println(msg);
    network.sendTelegramAlert(msg);
  }
}

void setup() {
  Serial.begin(115200);
  delay(600);
  Serial.println("\n============================================================");
  Serial.println(" EchoRoom Smart Room Monitor - Core Firmware Starting");
  Serial.println("============================================================");

  // Reconfigure ESP-IDF Task Watchdog to 30 s (covers TLS handshakes) and watch loopTask
  esp_task_wdt_config_t wdtCfg = {
    .timeout_ms     = WATCHDOG_TIMEOUT_MS,
    .idle_core_mask = (1 << 0),
    .trigger_panic  = true
  };
  esp_task_wdt_reconfigure(&wdtCfg);
  enableLoopWDT();

  uint32_t bootMs = millis();
  bool fsOk = offlineBuf.begin();
  Serial.printf("[INIT] Offline ring buffer: capacity=%u, LittleFS=%s, restored=%u entries\n",
                (unsigned)OFFLINE_BUFFER_CAPACITY,
                fsOk ? "OK" : "RAM-only",
                (unsigned)offlineBuf.count());

  sensors.begin();
  inference.begin(bootMs);
  network.begin();

  lastTelemetryMs = bootMs;
  Serial.println("[INIT] Setup complete. Sampling every 5 s, telemetry JSON every 60 s.\n");
}

void loop() {
  uint32_t nowMs = millis();

  // 1. Maintain non-blocking WiFi, NTP, and OTA
  network.update(nowMs);

  // 2. Poll PIR (100 ms) and sample sensors (5 s)
  bool pirRisingEdge = false;
  bool newSample = sensors.update(nowMs, pirRisingEdge);

  const SensorReading& s = sensors.latest();
  if (pirRisingEdge || (s.pirWarmupDone && s.pirRawHigh)) {
    inference.notifyPirState(nowMs, s.pirWarmupDone, s.pirRawHigh, pirRisingEdge);
  }

  // Emit instant update on PIR pin edge so the local web monitor reacts in ~100 ms
  if (s.pirRawHigh != lastReportedPirRaw) {
    lastReportedPirRaw = s.pirRawHigh;
    bool synced = false;
    network.currentTimestamp(nowMs, synced);
    inference.evaluate(nowMs, s, synced, network.currentHourWib());
    printLiveMonitorJson(nowMs);
  }

  if (newSample) {
    bool synced = false;
    network.currentTimestamp(nowMs, synced);
    int hourWib = network.currentHourWib();

    inference.evaluate(nowMs, s, synced, hourWib);
    printSampleDiagnostic(nowMs);
    printLiveMonitorJson(nowMs);
    handleRisingEdgeAlerts();
  }

  // 3. Drain 1 oldest offline-buffered record every 1.5 s when WiFi + Cloud are online
  if (!offlineBuf.empty() &&
      network.isWifiConnected() &&
      network.cloudConfigured() &&
      (nowMs - lastBufferDrainMs >= 1500)) {
    lastBufferDrainMs = nowMs;
    TelemetryRecord oldest{};
    if (offlineBuf.peekOldest(oldest)) {
      feedLoopWDT();
      if (network.sendTelemetryToCloud(oldest, true)) {
        offlineBuf.popOldest();
        Serial.printf("[BUFFER] Drained 1 buffered record (ts=%lu, remaining=%u)\n",
                      (unsigned long)oldest.ts, (unsigned)offlineBuf.count());
      }
    }
  }

  // 4. Every 60 seconds: build telemetry JSON, print to Serial, and send (or buffer if offline)
  if (nowMs - lastTelemetryMs >= TELEMETRY_SEND_INTERVAL_MS) {
    lastTelemetryMs = nowMs;

    bool synced = false;
    network.currentTimestamp(nowMs, synced);
    inference.evaluate(nowMs, sensors.latest(), synced, network.currentHourWib());

    TelemetryRecord rec = buildTelemetrySnapshot(nowMs);
    String jsonLine;
    CloudSyncManager::serializeTelemetryJson(rec, false, jsonLine);
    Serial.print("[60s TELEMETRY] ");
    Serial.println(jsonLine);

    if (network.cloudConfigured()) {
      feedLoopWDT();
      if (!network.sendTelemetryToCloud(rec, false)) {
        offlineBuf.push(rec);
        Serial.printf("[BUFFER] Cloud unreachable -> stored in offline ring (count=%u/%u)\n",
                      (unsigned)offlineBuf.count(), (unsigned)OFFLINE_BUFFER_CAPACITY);
      } else {
        Serial.println("[CLOUD] Live telemetry delivered.");
      }
    }
  }
}
