#include <cassert>
#include <limits>
#include <initializer_list>
#include <cstring>
#include <cstddef>
#include "meter_settings.h"

int main() {
  MeterSettings s;
  assert(validSettings(s));
  static_assert(offsetof(MeterSettings, cameraIso) == 24, "Legacy settings layout changed");
  MeterSettings old;
  old.tslFactor = 2.5f;
  old.sleepSeconds = 60;
  MeterSettings migrated;
  std::memcpy(&migrated, &old, 24);
  assert(validSettings(migrated) && migrated.tslFactor == 2.5f && migrated.cameraSensor == 0);
  MeterSettings reference;
  reference.cameraSensor = 1;
  assert(!validSettings(reference));
  reference.cameraIso = 400;
  reference.cameraAperture = 2.8f;
  reference.cameraSeconds = 0.004f;
  assert(validSettings(reference));
  MeterSettings restored;
  std::memcpy(&restored, &reference, sizeof(reference));
  assert(validSettings(restored) && restored.cameraSeconds == reference.cameraSeconds);
  reference.cameraSeconds = std::numeric_limits<float>::infinity();
  assert(!validSettings(reference));
  s.sleepSeconds = 0;
  assert(validSettings(s));
  s.sleepSeconds = 14;
  assert(!validSettings(s));
  s.sleepSeconds = 15;
  assert(validSettings(s));
  s.sleepSeconds = 3601;
  assert(!validSettings(s));
  s.sleepSeconds = 3600;
  s.tslFactor = std::numeric_limits<float>::quiet_NaN();
  assert(!validSettings(s));
  s.tslFactor = 0;
  assert(!validSettings(s));
  s.tslFactor = 0.01f;
  s.vemlFactor = 100;
  assert(validSettings(s));
  s.isoIndex = 7;
  assert(!validSettings(s));
  s.isoIndex = 0;
  s.apertureIndex = 9;
  assert(!validSettings(s));
  s.apertureIndex = 2;
  s.version = 2;
  assert(!validSettings(s));
  float number;
  assert(parseSettingNumber("1.25", number) && number == 1.25f);
  assert(parseSettingNumber("0", number) && number == 0);
  for (const char *bad : {"", "abc", "2junk", "nan", "inf", "1e99"})
    assert(!parseSettingNumber(bad, number));
  assert(!idleExpired(120000, 0, 0));
  assert(!idleExpired(119999, 0, 120));
  assert(idleExpired(120000, 0, 120));
  // The inactivity timer must work across millis() overflow (~49 days).
  assert(!idleExpired(4999, UINT32_MAX - 9999, 15));
  assert(idleExpired(5000, UINT32_MAX - 9999, 15));
}
