#pragma once

#include <stdint.h>

inline bool usableAdc(int raw) {
  return raw > 0 && raw < 4095;
}

struct Calibration {
  int dry;
  int wet;

  bool valid() const {
    const int minSpan = 100;
    return usableAdc(dry) && usableAdc(wet) &&
           (dry - wet >= minSpan || wet - dry >= minSpan);
  }

  // Negative means no reliable percentage. Either sensor polarity is valid.
  int percent(int raw) const {
    if (!valid() || !usableAdc(raw)) return -1;
    const float pct = 100.0f * (raw - dry) / (wet - dry);
    if (pct <= 0) return 0;
    if (pct >= 100) return 100;
    return static_cast<int>(pct + 0.5f);
  }
};

inline float toLux(uint16_t raw) {
  // BH1750 high resolution mode, default measurement time (MTreg = 69).
  return raw == 0xffff ? -1.0f : raw / 1.2f;
}
