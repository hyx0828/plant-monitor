#include <Arduino.h>
#include <Preferences.h>
#include "Sensors.h"
#include "Hotspot.h"
#include "Cloud.h"
#include "Pump.h"

constexpr uint32_t kPeriodMs = 2000;
constexpr uint32_t kConversionMs = 200;
Preferences storage;
bool storageReady = false;
Calibration calibration = {0, 0};
int pendingDry = 0;
int lastPct = -1;

void handleCommand(const char *cmd) {
  if (hotspot.command(cmd)) return;
  if (strcmp(cmd, "pump") == 0 || strcmp(cmd, "pump status") == 0) {
    pump.report();
    return;
  }
  if (strcmp(cmd, "pump auto") == 0) {
    pump.setAuto(true);
    return;
  }
  if (strcmp(cmd, "pump manual") == 0) {
    pump.setAuto(false);
    return;
  }
  if (strcmp(cmd, "pump reset") == 0) {
    pump.resetCooldown();
    return;
  }
  if (strcmp(cmd, "pump on") == 0) {
    pump.manualOn();
    return;
  }
  if (strcmp(cmd, "pump off") == 0) {
    pump.manualOff();
    return;
  }
  if (strncmp(cmd, "pump test ", 10) == 0) {
    const int seconds = atoi(cmd + 10);
    if (seconds < 1 || seconds > 10) {
      Serial.println("{\"error\":\"pump_test_1_to_10_seconds\"}");
      return;
    }
    pump.test(static_cast<uint32_t>(seconds));
    return;
  }
  if (strncmp(cmd, "pump", 4) == 0) {
    Serial.println("{\"error\":\"use_pump_auto_manual_on_off_test_status\"}");
    return;
  }
  if (strcmp(cmd, "status") == 0) {
    Serial.printf("{\"type\":\"status\",\"dry\":%d,\"wet\":%d,\"pending_dry\":%d,\"storage_ok\":%s,\"pump\":\"%s\",\"pump_mode\":\"%s\"}\n",
                  calibration.dry, calibration.wet, pendingDry, storageReady ? "true" : "false",
                  pump.running() ? "on" : "off", pump.autoEnabled() ? "auto" : "manual");
    return;
  }
  const bool dry = strcmp(cmd, "dry") == 0;
  if (!dry && strcmp(cmd, "wet") != 0) {
    Serial.println("{\"error\":\"use_dry_wet_or_status\"}");
    return;
  }
  if (!storageReady) {
    Serial.println("{\"error\":\"storage_unavailable\"}");
    return;
  }
  if (!dry && !pendingDry) {
    Serial.println("{\"error\":\"dry_first\"}");
    return;
  }
  const int raw = readSoil();
  if (!usableAdc(raw)) {
    Serial.println("{\"error\":\"adc_at_limit\"}");
    return;
  }
  if (dry) {
    pendingDry = raw;
    Serial.printf("{\"type\":\"dry_recorded\",\"raw\":%d}\n", raw);
    return;
  }
  const Calibration next = {pendingDry, raw};
  if (!next.valid()) {
    Serial.println("{\"error\":\"span_too_small\"}");
    return;
  }
  // Commit both endpoints in one NVS write, only after validation.
  if (storage.putBytes("soil_v1", &next, sizeof(next)) != sizeof(next)) {
    Serial.println("{\"error\":\"save_failed\"}");
    return;
  }
  calibration = next;
  pendingDry = 0;
  Serial.printf("{\"type\":\"saved\",\"dry\":%d,\"wet\":%d}\n", next.dry, next.wet);
}

void pollSerial() {
  static char line[104];
  static size_t length = 0;
  static bool overflow = false;
  while (Serial.available()) {
    const char c = Serial.read();
    if (c == '\n' || c == '\r') {
      line[length] = '\0';
      if (overflow) Serial.println("{\"error\":\"invalid_command\"}");
      else if (length) handleCommand(line);
      memset(line, 0, sizeof(line));
      length = 0;
      overflow = false;
      return;
    }
    if (length < sizeof(line) - 1 && c != '\0') line[length++] = c;
    else overflow = true;
  }
}

void reportSample(int raw, float lux) {
  const int pct = calibration.percent(raw);
  lastPct = pct;
  cloudPublish(raw, lux, pct);
  Serial.printf("{\"type\":\"sample\",\"ms\":%lu,\"soil_raw\":%d,\"soil_pct\":", millis(), raw);
  if (pct < 0) Serial.print("null");
  else Serial.print(pct);
  Serial.print(",\"lux\":");
  if (lux < 0) Serial.print("null");
  else Serial.print(lux, 1);
  Serial.printf(",\"calibrated\":%s}\n", calibration.valid() ? "true" : "false");
}

void setup() {
  Serial.begin(115200);
  pump.begin();
  beginSensors();
  storageReady = storage.begin("plant", false);
  if (storageReady && storage.isKey("soil_v1")) {
    Calibration saved = {};
    if (storage.getBytes("soil_v1", &saved, sizeof(saved)) == sizeof(saved) && saved.valid()) {
      calibration = saved;
    }
  }
  hotspot.begin(storageReady ? &storage : nullptr);
  cloudBegin();
}

void loop() {
  static uint32_t started = millis() - kPeriodMs;
  static bool sampling = false;
  static bool lightStarted = false;
  pollSerial();
  hotspot.tick();
  cloudTick();
  pump.tick(lastPct);
  const uint32_t elapsed = millis() - started;
  if (!sampling && elapsed >= kPeriodMs) {
    lightStarted = startLight();
    started = millis();
    sampling = true;
  } else if (sampling && elapsed >= kConversionMs) {
    const float lux = lightStarted ? readLight() : -1.0f;
    reportSample(readSoil(), lux);
    sampling = false;
  }
  delay(2);
}
