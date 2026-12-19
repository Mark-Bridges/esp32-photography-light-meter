#pragma once

#include <cmath>
#include <cstdlib>
#include <cstdint>

struct MeterSettings {
  uint32_t version = 1;
  float tslFactor = 1.0f;
  float vemlFactor = 1.0f;
  uint32_t sleepSeconds = 120; // 0 disables automatic sleep.
  uint32_t isoIndex = 0;
  uint32_t apertureIndex = 2;
  float cameraIso = 0;
  float cameraAperture = 0;
  float cameraSeconds = 0;
  uint32_t cameraSensor = 0; // 0: no reference, 1: TSL2561, 2: VEML7700
};

inline bool validSettings(const MeterSettings &s) {
  return s.version == 1 && std::isfinite(s.tslFactor) &&
         std::isfinite(s.vemlFactor) && s.tslFactor >= 0.01f &&
         s.tslFactor <= 100.0f && s.vemlFactor >= 0.01f &&
         s.vemlFactor <= 100.0f &&
         (s.sleepSeconds == 0 || (s.sleepSeconds >= 15 && s.sleepSeconds <= 3600)) &&
         s.isoIndex < 7 && s.apertureIndex < 9 &&
         ((s.cameraSensor == 0 && s.cameraIso == 0 && s.cameraAperture == 0 && s.cameraSeconds == 0) ||
          ((s.cameraSensor == 1 || s.cameraSensor == 2) &&
           std::isfinite(s.cameraIso) && s.cameraIso >= 1 && s.cameraIso <= 10000000 &&
           std::floor(s.cameraIso) == s.cameraIso &&
           std::isfinite(s.cameraAperture) && s.cameraAperture > 0 && s.cameraAperture <= 1024 &&
           std::isfinite(s.cameraSeconds) && s.cameraSeconds >= 0.000001f && s.cameraSeconds <= 86400));
}

inline bool parseSettingNumber(const char *text, float &value) {
  if (!text || !*text) return false;
  char *end = nullptr;
  value = strtof(text, &end);
  return end != text && *end == '\0' && std::isfinite(value);
}

inline bool idleExpired(uint32_t now, uint32_t lastActivity, uint32_t seconds) {
  return seconds != 0 && uint32_t(now - lastActivity) >= seconds * 1000UL;
}
