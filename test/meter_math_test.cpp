#include <cassert>
#include <cmath>
#include "meter_math.h"

int main() {
  assert(std::fabs(ev100(1000.0f) - std::log2(400.0f)) < 0.001f);
  assert(std::fabs(exposureSeconds(1000.0f, 4.0f, 100) - 0.04f) < 0.0001f);
  assert(std::fabs(exposureSeconds(1000.0f, 4.0f, 200) - 0.02f) < 0.0001f);
  assert(std::fabs(vemlLux(100) - 184.32f) < 0.01f);
  assert(vemlLux(1000) > 1843.2f);
  assert(selectSensor(Sensor::None, true, 999, true, 999) == Sensor::Tsl);
  assert(selectSensor(Sensor::Tsl, true, 1001, true, 1001) == Sensor::Veml);
  assert(selectSensor(Sensor::Veml, true, 750, true, 750) == Sensor::Veml);
  assert(selectSensor(Sensor::Veml, true, 499, true, 499) == Sensor::Tsl);
  assert(selectSensor(Sensor::Tsl, false, 0, true, 10) == Sensor::Veml);
  assert(selectSensor(Sensor::Veml, true, 10, false, 0) == Sensor::Tsl);
  assert(selectSensor(Sensor::None, false, 0, false, 0) == Sensor::None);
}
