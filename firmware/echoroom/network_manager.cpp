#include "network_manager.h"
#include "secrets.h"

#include <WiFi.h>
#include <NetworkClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoOTA.h>
#include <time.h>

static const time_t MIN_VALID_EPOCH = 1700000000; // 2023-11-14 UTC

CloudSyncManager::CloudSyncManager()
  : wasConnected_(false),
    ntpRequested_(false),
    otaStarted_(false),
    lastAttemptMs_(0),
    backoffMs_(WIFI_BACKOFF_MIN_MS) {}

bool CloudSyncManager::wifiConfigured() const {
  return strlen(SECRET_WIFI_SSID) > 0;
}

bool CloudSyncManager::cloudConfigured() const {
  return strlen(SECRET_FIREBASE_HOST) > 0;
}

bool CloudSyncManager::telegramConfigured() const {
  return (strlen(SECRET_TELEGRAM_BOT_TOKEN) > 0) && (strlen(SECRET_TELEGRAM_CHAT_ID) > 0);
}

bool CloudSyncManager::isWifiConnected() const {
  return WiFi.status() == WL_CONNECTED;
}

int16_t CloudSyncManager::currentRssi() const {
  return isWifiConnected() ? (int16_t)WiFi.RSSI() : -127;
}

void CloudSyncManager::begin() {
  if (!wifiConfigured()) {
    WiFi.mode(WIFI_OFF);
    Serial.println("[NET] WIFI_SSID is empty in secrets.h -> running in local Serial/calibration mode.");
    return;
  }

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(false); // Managed explicitly by our non-blocking exponential backoff
  startWifiAttempt(millis());
}

void CloudSyncManager::startWifiAttempt(uint32_t nowMs) {
  lastAttemptMs_ = nowMs;
  Serial.printf("[NET] Connecting to WiFi SSID '%s' (next backoff=%lu s)...\n",
                SECRET_WIFI_SSID, (unsigned long)(backoffMs_ / 1000));
  WiFi.disconnect(false);
  WiFi.begin(SECRET_WIFI_SSID, SECRET_WIFI_PASSWORD);
}

void CloudSyncManager::onWifiConnected() {
  backoffMs_ = WIFI_BACKOFF_MIN_MS;
  Serial.printf("[NET] WiFi connected! IP=%s, RSSI=%d dBm\n",
                WiFi.localIP().toString().c_str(), WiFi.RSSI());

  if (!ntpRequested_) {
    configTime(NTP_GMT_OFFSET_SEC, NTP_DAYLIGHT_OFFSET_SEC,
               "pool.ntp.org", "time.google.com", "id.pool.ntp.org");
    ntpRequested_ = true;
    Serial.println("[NET] NTP sync started (WIB UTC+7).");
  }

  if (!otaStarted_ && strlen(SECRET_OTA_PASSWORD) > 0) {
    ArduinoOTA.setHostname(SECRET_OTA_HOSTNAME);
    ArduinoOTA.setPassword(SECRET_OTA_PASSWORD);
    ArduinoOTA.begin();
    otaStarted_ = true;
    Serial.printf("[OTA] Ready at %s.local\n", SECRET_OTA_HOSTNAME);
  }
}

void CloudSyncManager::update(uint32_t nowMs) {
  if (!wifiConfigured()) return;

  bool connected = isWifiConnected();
  if (connected && !wasConnected_) {
    wasConnected_ = true;
    onWifiConnected();
  } else if (!connected && wasConnected_) {
    wasConnected_ = false;
    lastAttemptMs_ = nowMs;
    Serial.println("[NET] WiFi connection lost. Entering non-blocking backoff...");
  }

  if (!connected && (nowMs - lastAttemptMs_ >= backoffMs_)) {
    startWifiAttempt(nowMs);
    backoffMs_ = min(backoffMs_ * 2UL, WIFI_BACKOFF_MAX_MS);
  }

  if (connected && otaStarted_) {
    ArduinoOTA.handle();
  }
}

uint32_t CloudSyncManager::currentTimestamp(uint32_t nowMs, bool& outSynced) const {
  time_t nowEpoch = time(nullptr);
  if (nowEpoch >= MIN_VALID_EPOCH) {
    outSynced = true;
    return (uint32_t)nowEpoch;
  }
  outSynced = false;
  return nowMs / 1000UL;
}

int CloudSyncManager::currentHourWib() const {
  time_t nowEpoch = time(nullptr);
  if (nowEpoch < MIN_VALID_EPOCH) return -1;
  struct tm timeinfo{};
  localtime_r(&nowEpoch, &timeinfo);
  return timeinfo.tm_hour;
}

void CloudSyncManager::serializeTelemetryJson(const TelemetryRecord& rec, bool isBuffered, String& outJson) {
  JsonDocument doc;
  doc["ts"]        = rec.ts;
  doc["ts_synced"] = (bool)(rec.flags & TFLAG_TS_SYNCED);

  if (rec.validMask & TVALID_TEMP) doc["temp"] = serialized(String(rec.temp, 1));
  else                             doc["temp"] = nullptr;

  if (rec.validMask & TVALID_HUM)  doc["hum"]  = serialized(String(rec.hum, 1));
  else                             doc["hum"]  = nullptr;

  if (rec.validMask & TVALID_LUX)  doc["lux"]  = (int)roundf(rec.lux);
  else                             doc["lux"]  = nullptr;

  if (rec.validMask & TVALID_AQ)   doc["aq_index"] = serialized(String(rec.aqIndex, 2));
  else                             doc["aq_index"] = nullptr;

  doc["occupied"]       = (bool)(rec.flags & TFLAG_OCCUPIED);
  doc["light_on_empty"] = (bool)(rec.flags & TFLAG_LIGHT_ON_EMPTY);
  doc["aq_alarm"]       = (bool)(rec.flags & TFLAG_AQ_ALARM);
  doc["temp_alarm"]     = (bool)(rec.flags & TFLAG_TEMP_ALARM);

  if (rec.validMask & TVALID_RSSI) doc["rssi"] = rec.rssi;
  else                             doc["rssi"] = nullptr;

  doc["buffered"] = isBuffered;

  outJson = "";
  serializeJson(doc, outJson);
}

bool CloudSyncManager::sendTelemetryToCloud(const TelemetryRecord& rec, bool isBuffered) {
  if (!isWifiConnected() || !cloudConfigured()) {
    return false;
  }

  // Require valid clock before verifying TLS certificates cleanly when NTP is expected;
  // Mozilla CA bundle verifies expiry dates if system clock is set.
  String payload;
  serializeTelemetryJson(rec, isBuffered, payload);

  String authSuffix = "";
  if (strlen(SECRET_FIREBASE_AUTH) > 0) {
    authSuffix = String("?auth=") + urlEncode(String(SECRET_FIREBASE_AUTH));
  }

  NetworkClientSecure client;
  client.useBuiltinCACertBundle(); // Full Mozilla Root CA verification (never setInsecure!)
  client.setHandshakeTimeout(10);

  HTTPClient https;
  https.setTimeout(8000);

  String readingsUrl = String("https://") + SECRET_FIREBASE_HOST + "/readings.json" + authSuffix;
  if (!https.begin(client, readingsUrl)) {
    return false;
  }
  https.addHeader("Content-Type", "application/json");
  int code = https.POST(payload);
  https.end();

  if (code < 200 || code >= 300) {
    Serial.printf("[CLOUD] POST /readings.json failed (HTTP %d)\n", code);
    return false;
  }

  // Update /latest.json only for live telemetry so historical buffer drains never overwrite current status
  if (!isBuffered) {
    String latestUrl = String("https://") + SECRET_FIREBASE_HOST + "/latest.json" + authSuffix;
    if (https.begin(client, latestUrl)) {
      https.addHeader("Content-Type", "application/json");
      https.PUT(payload);
      https.end();
    }
  }

  return true;
}

String CloudSyncManager::urlEncode(const String& value) {
  static const char hex[] = "0123456789ABCDEF";
  String encoded;
  encoded.reserve(value.length() * 2);

  for (size_t i = 0; i < value.length(); i++) {
    uint8_t c = (uint8_t)value[i];
    if ((c >= 'a' && c <= 'z') ||
        (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') ||
        c == '-' || c == '_' || c == '.' || c == '~') {
      encoded += (char)c;
    } else {
      encoded += '%';
      encoded += hex[(c >> 4) & 0x0F];
      encoded += hex[c & 0x0F];
    }
  }
  return encoded;
}

bool CloudSyncManager::sendTelegramAlert(const String& plainMessage) {
  if (!isWifiConnected() || !telegramConfigured()) {
    return false;
  }

  NetworkClientSecure client;
  client.useBuiltinCACertBundle(); // Full Mozilla Root CA verification for api.telegram.org
  client.setHandshakeTimeout(10);

  HTTPClient https;
  https.setTimeout(8000);

  String url = String("https://api.telegram.org/bot") + SECRET_TELEGRAM_BOT_TOKEN +
               "/sendMessage?chat_id=" + urlEncode(String(SECRET_TELEGRAM_CHAT_ID)) +
               "&text=" + urlEncode(plainMessage);

  if (!https.begin(client, url)) {
    return false;
  }
  int code = https.GET();
  https.end();

  if (code >= 200 && code < 300) {
    Serial.println("[TELEGRAM] Rising-edge alert delivered.");
    return true;
  }

  Serial.printf("[TELEGRAM] Alert HTTP error: %d\n", code);
  return false;
}
