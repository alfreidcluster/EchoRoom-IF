/*
 * EchoRoom Diagnostic 04: Two-Stage No-Multimeter Divider Check + MQ-135 ADC Test
 *
 * IMPORTANT - DO STAGE A FIRST BEFORE TOUCHING 5V OR MQ-135!
 *
 * STAGE A (Safe 3.3V Voltage-Divider Self-Test - NO MQ-135 connected yet):
 *   1. Visually confirm both resistors are 10 kOhm:
 *      - 4-band (tan):  Brown - Black - Orange - Gold
 *      - 5-band (blue): Brown - Black - Black - Red - Brown
 *   2. With USB unplugged, wire on breadboard:
 *      - Node A <- jumper wire from ESP32 3V3 (Top 3.3V rail)
 *      - R1 (10 kOhm) between Node A and Node B
 *      - R2 (10 kOhm) between Node B and GND rail
 *      - ESP32 GPIO 32 -> Node B (midpoint)
 *   3. Plug in USB and verify Serial prints:
 *      "[STAGE A PASS] ~1.65V detected! 10k/10k divider is verified safe."
 *
 * STAGE B (Connect MQ-135 AO after Stage A passes):
 *   1. Unplug USB. DO NOT touch R1, R2, GND, or GPIO 32!
 *   2. Wire MQ-135 VCC -> VIN (5V Bottom rail), MQ-135 GND -> GND rail (leave DO unconnected).
 *   3. Move ONLY the input jumper end from 3V3 to MQ-135 AO (keeping its other end in Node A).
 *   4. Plug in USB and confirm V_pin stays well below 3.1V (typically 0.3V - 2.2V).
 */

static const uint8_t MQ_ADC_PIN = 32; // ADC1_CH4 (works even when WiFi is active)
static const unsigned long WARMUP_MS = 180000;

unsigned long bootMs = 0;
unsigned long lastSampleMs = 0;

uint32_t readCalibratedMilliVolts() {
  uint32_t sum = 0;
  for (int i = 0; i < 16; i++) {
    sum += analogReadMilliVolts(MQ_ADC_PIN);
    delay(2);
  }
  return sum / 16;
}

void setup() {
  Serial.begin(115200);
  delay(800);
  analogSetPinAttenuation(MQ_ADC_PIN, ADC_11db);
  bootMs = millis();

  Serial.println("\n============================================================");
  Serial.println(" EchoRoom Test 04: 10k/10k Divider Self-Test + MQ-135 (G32)");
  Serial.println("============================================================");
  Serial.println("Stage A (input=3V3): Expect V_pin ~ 1.55V - 1.75V (~1.65V)");
  Serial.println("Stage B (input=AO):  Expect V_pin < 2.50V (safe ceiling 3.1V)\n");
}

void loop() {
  unsigned long now = millis();
  if (now - lastSampleMs < 1500) {
    return;
  }
  lastSampleMs = now;

  uint32_t mv = readCalibratedMilliVolts();
  float vPin = mv / 1000.0f;
  float vSourceEst = vPin * 2.0f;
  unsigned long elapsedSec = (now - bootMs) / 1000;

  const char* statusMsg = "Normal analog range (Stage B / MQ-135)";
  if (mv >= 3000) {
    statusMsg = "[DANGER/CHECK] Pin >= 3.0V! R2 to GND may be loose! DO NOT connect 5V!";
  } else if (mv >= 1530 && mv <= 1770) {
    statusMsg = "[STAGE A PASS] ~1.65V midpoint! 10k/10k divider & GND verified (or MQ-135 ~3.3V)";
  } else if (mv < 80) {
    statusMsg = "[LOW/OPEN] Near 0V - check input jumper or R1 connection";
  }

  Serial.printf("[t=%4lus%s] GPIO32 V_pin: %4lu mV (%.2f V) | Est Source (x2): %.2f V | %s\n",
                elapsedSec,
                elapsedSec < (WARMUP_MS / 1000) ? " warmup" : " ready ",
                (unsigned long)mv,
                vPin,
                vSourceEst,
                statusMsg);
}
