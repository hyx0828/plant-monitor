#pragma once

#include <Arduino.h>

// MOSFET pump driver with manual and automatic control.
class Pump {
 public:
  static constexpr uint8_t kPin = 26;
  static constexpr bool kActiveHigh = true;
  static constexpr int kOnPct = 25;
  static constexpr int kOffPct = 45;
  static constexpr uint32_t kMaxRunMs = 10000;
  static constexpr uint32_t kCooldownMs = 600000;

  void begin() {
    pinMode(kPin, OUTPUT);
    digitalWrite(kPin, kActiveHigh ? LOW : HIGH);
    running_ = false;
    autoEnabled_ = false;
    startedAt_ = 0;
    maxRunMs_ = 0;
    cooldownUntil_ = 0;
  }

  // Call often. pct < 0 means the soil reading is invalid/uncalibrated.
  void tick(int pct) {
    if (running_) {
      if (maxRunMs_ && uint32_t(millis() - startedAt_) >= maxRunMs_) {
        stopPump("timeout", true);
        return;
      }
      if (autoEnabled_) {
        if (pct < 0) {
          stopPump("sensor_invalid", true);
          return;
        }
        if (pct >= kOffPct) {
          stopPump("moisture_high", true);
          return;
        }
      }
      return;
    }

    if (!autoEnabled_) return;
    if (pct < 0 || pct > kOnPct) return;
    if (coolingDown()) return;
    startPump(kMaxRunMs, "auto");
  }

  void manualOn(uint32_t maxMs = kMaxRunMs) {
    autoEnabled_ = false;
    startPump(maxMs, "manual");
  }

  void manualOff() {
    autoEnabled_ = false;
    if (running_) stopPump("manual", true);
    else report("manual_off");
  }

  void setAuto(bool enabled) {
    autoEnabled_ = enabled;
    if (!enabled && running_) {
      stopPump("manual_mode", true);
    } else {
      report(enabled ? "auto_enabled" : "manual_mode");
    }
  }

  void resetCooldown() {
    cooldownUntil_ = 0;
    report("cooldown_reset");
  }

  void test(uint32_t seconds) {
    autoEnabled_ = false;
    startPump(seconds * 1000UL, "manual_test");
  }

  bool running() const { return running_; }
  bool autoEnabled() const { return autoEnabled_; }

  bool coolingDown() const {
    return cooldownUntil_ != 0 && int32_t(millis() - cooldownUntil_) < 0;
  }

  uint32_t remainingMs() const {
    if (!running_ || maxRunMs_ == 0) return 0;
    const uint32_t elapsed = millis() - startedAt_;
    return elapsed >= maxRunMs_ ? 0 : maxRunMs_ - elapsed;
  }

  uint32_t cooldownRemainingMs() const {
    if (!coolingDown()) return 0;
    return cooldownUntil_ - millis();
  }

  void report(const char *reason = nullptr) const {
    Serial.printf("{\"type\":\"pump\",\"state\":\"%s\",\"mode\":\"%s\",\"pin\":%u,\"active_high\":%s,"
                  "\"remaining_ms\":%lu,\"cooldown_ms\":%lu,\"on_pct\":%d,\"off_pct\":%d,"
                  "\"max_run_ms\":%lu",
                  running_ ? "on" : "off", autoEnabled_ ? "auto" : "manual",
                  static_cast<unsigned>(kPin), kActiveHigh ? "true" : "false",
                  static_cast<unsigned long>(remainingMs()),
                  static_cast<unsigned long>(cooldownRemainingMs()),
                  kOnPct, kOffPct, static_cast<unsigned long>(kMaxRunMs));
    if (reason) Serial.printf(",\"reason\":\"%s\"", reason);
    Serial.println("}");
  }

 private:
  void startPump(uint32_t maxMs, const char *reason) {
    digitalWrite(kPin, kActiveHigh ? HIGH : LOW);
    running_ = true;
    startedAt_ = millis();
    maxRunMs_ = maxMs;
    report(reason);
  }

  void stopPump(const char *reason, bool cooldown) {
    digitalWrite(kPin, kActiveHigh ? LOW : HIGH);
    running_ = false;
    startedAt_ = 0;
    maxRunMs_ = 0;
    cooldownUntil_ = cooldown ? millis() + kCooldownMs : 0;
    report(reason);
  }

  bool running_ = false;
  bool autoEnabled_ = false;
  uint32_t startedAt_ = 0;
  uint32_t maxRunMs_ = 0;
  uint32_t cooldownUntil_ = 0;
};

static Pump pump;
