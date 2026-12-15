#pragma once

#include <math.h>

inline float ev100(float lux) {
  return log2f(lux / 2.5f);
}

inline float exposureSeconds(float lux, float aperture, int iso) {
  return 250.0f * aperture * aperture / (iso * lux);
}

inline float vemlLux(unsigned raw) {
  float lux = raw * 1.8432f; // 1/8 gain, 25 ms integration
  if (lux > 1000.0f) {
    lux = (((6.0135e-13f * lux - 9.3924e-9f) * lux + 8.1488e-5f) * lux +
           1.0023f) * lux;
  }
  return lux;
}

enum class Sensor { None, Tsl, Veml };

inline Sensor selectSensor(Sensor previous, bool tslValid, float tslLux,
                           bool vemlValid, float vemlLux) {
  if (!tslValid) return vemlValid ? Sensor::Veml : Sensor::None;
  if (!vemlValid) return Sensor::Tsl;
  if (previous == Sensor::Veml) {
    return vemlLux < 500.0f ? Sensor::Tsl : Sensor::Veml;
  }
  return tslLux > 1000.0f ? Sensor::Veml : Sensor::Tsl;
}
