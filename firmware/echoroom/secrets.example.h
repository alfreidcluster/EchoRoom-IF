#pragma once

// ============================================================================
// EchoRoom Credentials Template
// Copy this file to `secrets.h` (which is git-ignored) and fill in values.
// Leave strings empty ("") to run in local Serial/calibration mode.
// ============================================================================

#define SECRET_WIFI_SSID          ""
#define SECRET_WIFI_PASSWORD      ""

// Firebase Realtime Database host WITHOUT "https://" or trailing slash
// Example: "echoroom-xxxxx-default-rtdb.asia-southeast1.firebasedatabase.app"
#define SECRET_FIREBASE_HOST      ""
#define SECRET_FIREBASE_AUTH      ""

// Telegram Bot API (from @BotFather and your chat ID)
#define SECRET_TELEGRAM_BOT_TOKEN ""
#define SECRET_TELEGRAM_CHAT_ID   ""

// Optional ArduinoOTA password (leave "" to disable OTA)
#define SECRET_OTA_HOSTNAME       "echoroom-esp32"
#define SECRET_OTA_PASSWORD       ""
