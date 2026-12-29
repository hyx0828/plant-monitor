#pragma once

#include <Arduino.h>

// Manual-test pump driver. Change kActiveHigh if the MOSFET module is active-low.
class Pump {
 public:
  static constexpr uint8_t kPin = 26;
  static constexpr bool kActiveHigh = true;
  static constexpr uint32_t kManualMaxMs = 10000;

  void begin() {
    pinMode(kPin, OUTPUT);
    off();
  }

  void on(uint32_t maxMs = kManualMaxMs) {
    digitalWrite(kPin, kActiveHigh ? HIGH : LOW);
    running_ = true;
    startedAt_ = millis();
    maxRunMs_ = maxMs;
  }

  void off() {
    digitalWrite(kPin, kActiveHigh ? LOW : HIGH);
    running_ = false;
    startedAt_ = 0;
    maxRunMs_ = 0;
  }

  void tick() {
    if (!running_ || maxRunMs_ == 0) return;
    if (uint32_t(millis() - startedAt_) < maxRunMs_) return;
    off();
    Serial.println("{\"type\":\"pump\",\"state\":\"off\",\"reason\":\"timeout\"}");
  }

  bool running() const { return running_; }
  uint32_t remainingMs() const {
    if (!running_ || maxRunMs_ == 0) return 0;
    const uint32_t elapsed = millis() - startedAt_;
    return elapsed >= maxRunMs_ ? 0 : maxRunMs_ - elapsed;
  }

  void report(const char *reason = nullptr) const {
    Serial.printf("{\"type\":\"pump\",\"state\":\"%s\",\"pin\":%u,\"active_high\":%s,\"remaining_ms\":%lu",
                  running_ ? "on" : "off", kPin, kActiveHigh ? "true" : "false",
                  static_cast<unsigned long>(remainingMs()));
    if (reason) Serial.printf(",\"reason\":\"%s\"", reason);
    Serial.println("}");
  }

 private:
  bool running_ = false;
  uint32_t startedAt_ = 0;
  uint32_t maxRunMs_ = 0;
};

static Pump pump;
