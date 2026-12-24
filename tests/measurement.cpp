#include <cassert>
#include <cmath>
#include "../PlantMonitor/Measurement.h"

int main() {
  const Calibration typical = {3000, 1300};
  const Calibration reversed = {1300, 3000};
  const Calibration empty = {0, 0};
  const Calibration close = {2000, 2099};
  const Calibration limit = {4095, 1200};
  assert(empty.percent(2500) == -1);
  assert(!close.valid() && !limit.valid());
  assert(typical.percent(0) == -1 && typical.percent(4095) == -1);
  assert(typical.percent(3000) == 0 && typical.percent(1300) == 100);
  assert(typical.percent(2150) == 50);
  assert(typical.percent(3100) == 0 && typical.percent(1100) == 100);
  assert(reversed.percent(3000) == 100 && reversed.percent(1300) == 0);
  for (int i = 1; i < 4094; ++i) {
    assert(typical.percent(i) >= typical.percent(i + 1));
    assert(reversed.percent(i) <= reversed.percent(i + 1));
  }
  assert(toLux(0) == 0 && toLux(65535) < 0);
  assert(std::fabs(toLux(1200) - 1000) < 0.01f);
}
