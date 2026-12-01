#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "config.h"
#include "types.h"

class CloudSyncManager {
public:
  CloudSyncManager();
  void begin();
  void update(uint32_t nowMs);

  bool wifiConfigured() const;
  bool cloudConfigured() const;
  bool telegramConfigured() const;

  bool isWifiConnected() const;
  int16_t currentRssi() const;

  // Returns Unix timestamp if NTP is synced (> 2023-11-14), otherwise uptime seconds.
  uint32_t currentTimestamp(uint32_t nowMs, bool& outSynced) const;
  int currentHourWib() const; // -1 if NTP not synced yet

  // Formats exact CONTEXT.md Section 5 JSON payload into `outJson`.
  static void serializeTelemetryJson(const TelemetryRecord& rec, bool isBuffered, String& outJson);

  // Sends JSON payload over TLS (verified via Mozilla Root CA bundle) to Firebase RTDB.
  bool sendTelemetryToCloud(const TelemetryRecord& rec, bool isBuffered);

  // Sends RFC 3986 URL-encoded message over TLS to Telegram Bot API (live only, never buffered).
  bool sendTelegramAlert(const String& plainMessage);

  static String urlEncode(const String& value);

private:
  void startWifiAttempt(uint32_t nowMs);
  void onWifiConnected();

  bool     wasConnected_;
  bool     ntpRequested_;
  bool     otaStarted_;
  uint32_t lastAttemptMs_;
  uint32_t backoffMs_;
};
