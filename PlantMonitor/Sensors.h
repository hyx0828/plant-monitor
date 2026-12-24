#pragma once

#include <Arduino.h>
#include <Wire.h>
#include <algorithm>
#include "Measurement.h"

#if !defined(CONFIG_IDF_TARGET_ESP32)
#error This pin layout requires a classic ESP32, not ESP32-C3/S2/S3.
#endif

constexpr uint8_t kSoilPin = 34;  // ADC1, available even when Wi-Fi is active.
constexpr uint8_t kSda = 21;
constexpr uint8_t kScl = 22;
constexpr uint8_t kLightAddress = 0x23;

inline void beginSensors() {
  analogReadResolution(12);
  analogSetPinAttenuation(kSoilPin, ADC_11db);
  Wire.begin(kSda, kScl, 100000);
  Wire.setTimeOut(50);
}

inline int readSoil() {
  constexpr int count = 15;
  int samples[count];
  for (int i = 0; i < count; ++i) {
    samples[i] = analogRead(kSoilPin);
    delay(3);
  }
  std::sort(samples, samples + count);
  return samples[count / 2];
}

inline bool lightCommand(uint8_t cmd) {
  Wire.beginTransmission(kLightAddress);
  Wire.write(cmd);
  return Wire.endTransmission() == 0;
}

inline bool startLight() {
  // Power on, then start one high-resolution conversion (180 ms max).
  return lightCommand(0x01) && lightCommand(0x20);
}

inline float readLight() {
  if (Wire.requestFrom(kLightAddress, static_cast<uint8_t>(2)) != 2) {
    return -1.0f;
  }
  const uint16_t high = Wire.read();
  return toLux((high << 8) | Wire.read());
}
