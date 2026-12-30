#include <cassert>
#include <cmath>
#include <cstring>
#include "meter_math.h"
#include "shutter_display.h"

int main() {
  ShutterDisplay shutter;
  assert(std::strcmp(shutter.update(.5f), "1/2 s") == 0);
  shutter.reset();
  assert(std::strcmp(shutter.update(.4f), "1/2.5 s") == 0);
  shutter.reset();
  assert(std::strcmp(shutter.update(1.f), "1 s") == 0);
  shutter.reset();
  assert(std::strcmp(shutter.update(1.f/247), "1/250 s") == 0);
  assert(shutter.offsetStops(1.f/247) < 0); // Faster displayed shutter underexposes.
  assert(std::fabs(shutter.offsetStops(1.f/247) - std::log2(247.f/250)) < .00001f);
  assert(std::strcmp(shutter.update(1.f/253), "1/250 s") == 0);
  assert(shutter.offsetStops(1.f/253) > 0);
  float boundary = std::sqrt((1.f/250) * (1.f/200));
  assert(std::strcmp(shutter.update(boundary * std::exp2(.04f)), "1/250 s") == 0);
  assert(std::fabs(shutter.offsetStops(boundary * std::exp2(.04f)) -
    std::log2((1.f/250)/(boundary * std::exp2(.04f)))) < .00001f);
  assert(std::strcmp(shutter.update(boundary * std::exp2(.10f)), "1/200 s") == 0);
  assert(std::strcmp(shutter.update(boundary * std::exp2(-.04f)), "1/200 s") == 0);
  assert(std::strcmp(shutter.update(boundary * std::exp2(-.10f)), "1/250 s") == 0);
  assert(std::strcmp(shutter.update(8), "8 s") == 0); // Immediate large change.
  assert(std::strcmp(shutter.update(31), "> 30 s (Bulb)") == 0);
  assert(std::isnan(shutter.offsetStops(31)));
  assert(std::strcmp(shutter.update(1.f/9000), "< 1/8000 s") == 0);
  assert(std::strcmp(shutter.update(NAN), "--") == 0);
  assert(std::strcmp(shutter.update(0), "--") == 0);
  assert(std::isnan(shutter.offsetStops(0)));
  for (const auto &step : shutterSteps) {
    shutter.reset();
    assert(std::strcmp(shutter.update(step.seconds), step.label) == 0);
  }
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
