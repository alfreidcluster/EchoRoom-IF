/*
 * EchoRoom Diagnostic 03: HC-SR501 PIR Motion Sensor Test
 *
 * Wiring (Bottom 5V Rail for VCC - unplug USB while wiring!):
 *   Pop off the white plastic Fresnel dome briefly if needed to confirm VCC / OUT / GND labels!
 *   HC-SR501 VCC -> ESP32 VIN (5V from USB)
 *   HC-SR501 GND -> ESP32 GND
 *   HC-SR501 OUT -> ESP32 GPIO 13 (3.3V logic output - safe directly into ESP32)
 *
 * Recommended module settings:
 *   - Trigger jumper: H (Repeatable trigger)
 *   - Time delay pot (Tx): Turn fully counter-clockwise (~3 seconds minimum)
 *   - Sensitivity pot (Sx): Middle (~12 o'clock)
 */

static const uint8_t PIR_PIN = 13;
static const unsigned long WARMUP_DURATION_MS = 60000;
static const unsigned long POLL_INTERVAL_MS   = 100;

unsigned long bootMs = 0;
unsigned long lastPollMs = 0;
unsigned long lastWarmupPrintMs = 0;
unsigned long highStartMs = 0;
bool warmupDone = false;
int lastState = LOW;
uint32_t motionEvents = 0;

void setup() {
  Serial.begin(115200);
  delay(800);
  pinMode(PIR_PIN, INPUT);

  bootMs = millis();
  lastState = digitalRead(PIR_PIN);
  if (lastState == HIGH) {
    highStartMs = bootMs;
  }

  Serial.println("\n================================================");
  Serial.println(" EchoRoom Test 03: HC-SR501 PIR (GPIO 13)");
  Serial.println("================================================");
  Serial.println("Starting 60-second PIR warm-up. Point sensor away from movement...");
}

void loop() {
  unsigned long now = millis();
  if (now - lastPollMs < POLL_INTERVAL_MS) {
    return;
  }
  lastPollMs = now;

  int currentState = digitalRead(PIR_PIN);
  unsigned long elapsedMs = now - bootMs;

  if (!warmupDone) {
    if (now - lastWarmupPrintMs >= 5000) {
      lastWarmupPrintMs = now;
      unsigned long remSec = (WARMUP_DURATION_MS - elapsedMs) / 1000;
      Serial.printf("[WARM-UP] %2lu s remaining  |  Raw OUT pin: %s\n",
                    remSec, currentState == HIGH ? "HIGH" : "LOW");
    }
    if (elapsedMs >= WARMUP_DURATION_MS) {
      warmupDone = true;
      lastState = currentState;
      if (currentState == HIGH) {
        highStartMs = now;
      }
      Serial.println("\n[READY] Warm-up complete! Wave your hand in front of the PIR...");
    }
    return;
  }

  if (currentState != lastState) {
    if (currentState == HIGH) {
      motionEvents++;
      highStartMs = now;
      Serial.printf("[MOTION #%lu] RISING EDGE -> OUT = HIGH (motion detected!)\n",
                    (unsigned long)motionEvents);
    } else {
      float heldSec = (now - highStartMs) / 1000.0f;
      Serial.printf("[CLEAR]       FALLING EDGE -> OUT = LOW  (held HIGH for %.1f s)\n", heldSec);
    }
    lastState = currentState;
  }
}
