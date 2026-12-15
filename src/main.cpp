#include <Arduino.h>
#include <Wire.h>
#include <TFT_eSPI.h>
#include <Adafruit_TSL2591.h>
#include <Adafruit_VEML7700.h>
#include <math.h>
#include "meter_math.h"

constexpr float CALIBRATION_FACTOR = 1.0f;
constexpr int SDA_PIN = 21;
constexpr int SCL_PIN = 22;
constexpr int ISO_BUTTON = 0;
constexpr int APERTURE_BUTTON = 35;
constexpr uint8_t TSL_ADDRESS = 0x29;
constexpr uint8_t VEML_ADDRESS = 0x10;

const int isoValues[] = {100, 200, 400, 800, 1600, 3200, 6400};
const float apertureValues[] = {1.4f, 2.0f, 2.8f, 4.0f, 5.6f, 8.0f,
                                11.0f, 16.0f, 22.0f};
size_t isoIndex = 0;
size_t apertureIndex = 2;

TFT_eSPI screen;
Adafruit_TSL2591 tsl(2591);
Adafruit_VEML7700 veml;
bool hasTsl = false;
bool hasVeml = false;
portMUX_TYPE readingLock = portMUX_INITIALIZER_UNLOCKED;

enum class Status { Starting, Valid, Adjusting, Dark, Bright, Error };
struct Reading {
  float lux;
  Sensor sensor;
  Status status;
};
Reading latest = {0, Sensor::None, Status::Starting};

struct TslRange {
  tsl2591Gain_t gain;
  tsl2591IntegrationTime_t time;
  uint16_t limit;
};
// Ordered from least to most sensitive.
const TslRange ranges[] = {
    {TSL2591_GAIN_LOW, TSL2591_INTEGRATIONTIME_100MS, 36863},
    {TSL2591_GAIN_MED, TSL2591_INTEGRATIONTIME_100MS, 36863},
    {TSL2591_GAIN_HIGH, TSL2591_INTEGRATIONTIME_300MS, 65535},
    {TSL2591_GAIN_MAX, TSL2591_INTEGRATIONTIME_600MS, 65535},
};
size_t rangeIndex = 2;

bool responds(uint8_t address) {
  Wire.beginTransmission(address);
  return Wire.endTransmission() == 0;
}

void setTslRange() {
  tsl.setTiming(ranges[rangeIndex].time);
  tsl.setGain(ranges[rangeIndex].gain);
}

struct Sample {
  float lux;
  Status status;
};

Sample readTsl() {
  if (!responds(TSL_ADDRESS)) return {0, Status::Error};
  uint32_t raw = tsl.getFullLuminosity();
  uint16_t full = raw & 0xffff;
  uint16_t ir = raw >> 16;
  if (!responds(TSL_ADDRESS)) return {0, Status::Error};
  uint16_t maximum = full > ir ? full : ir;
  if (maximum >= ranges[rangeIndex].limit * 0.9f) {
    if (rangeIndex > 0) {
      --rangeIndex;
      setTslRange();
      return {0, Status::Adjusting};
    }
    return {0, Status::Bright};
  }
  if (full < 100 && rangeIndex + 1 < sizeof(ranges) / sizeof(ranges[0])) {
    ++rangeIndex;
    setTslRange();
    return {0, Status::Adjusting};
  }
  if (full == 0 && ir == 0) return {0, Status::Dark};
  if (full <= ir) return {0, Status::Error};
  float lux = tsl.calculateLux(full, ir);
  if (!isfinite(lux) || lux <= 0) return {0, Status::Error};
  return {lux, Status::Valid};
}

Sample readVeml() {
  if (!responds(VEML_ADDRESS)) return {0, Status::Error};
  uint16_t raw = veml.readALS(true);
  if (!responds(VEML_ADDRESS)) return {0, Status::Error};
  if (raw >= 65000) return {0, Status::Bright};
  if (raw < 2) return {0, Status::Dark};
  float lux = vemlLux(raw);
  if (!isfinite(lux) || lux <= 0) return {0, Status::Error};
  return {lux, Status::Valid};
}

void sampleTask(void *) {
  Sensor previous = Sensor::None;
  for (;;) {
    Sample t = hasTsl ? readTsl() : Sample{0, Status::Error};
    Sample v = hasVeml ? readVeml() : Sample{0, Status::Error};
    Sensor chosen = selectSensor(previous, t.status == Status::Valid, t.lux,
                                 v.status == Status::Valid, v.lux);
    Reading next = {0, chosen, Status::Error};
    if (chosen != Sensor::None) {
      next.lux = (chosen == Sensor::Tsl ? t.lux : v.lux) * CALIBRATION_FACTOR;
      next.status = Status::Valid;
      previous = chosen;
    } else if (hasTsl && t.status == Status::Adjusting) {
      next.status = Status::Adjusting;
    } else if ((hasTsl && t.status == Status::Error) ||
               (hasVeml && v.status == Status::Error) || (!hasTsl && !hasVeml)) {
      next.status = Status::Error;
    } else if ((hasTsl && t.status == Status::Bright) ||
               (hasVeml && v.status == Status::Bright)) {
      next.status = Status::Bright;
    } else {
      next.status = Status::Dark;
    }
    portENTER_CRITICAL(&readingLock);
    latest = next;
    portEXIT_CRITICAL(&readingLock);
    if (next.status == Status::Valid) {
      Serial.printf("%s: %.4f lux\n", chosen == Sensor::Tsl ? "TSL2591" : "VEML7700", next.lux);
    }
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}

bool buttonPressed(int pin, bool &last, unsigned long &changedAt) {
  bool down = digitalRead(pin) == LOW;
  if (down != last && millis() - changedAt >= 40) {
    last = down;
    changedAt = millis();
    return down;
  }
  return false;
}

void draw(const Reading &reading) {
  screen.fillScreen(TFT_BLACK);
  screen.setTextColor(TFT_WHITE, TFT_BLACK);
  screen.setTextFont(2);
  screen.setCursor(4, 3);
  screen.printf("ISO %d    f/%.1f", isoValues[isoIndex], apertureValues[apertureIndex]);
  screen.setCursor(4, 25);
  if (reading.status != Status::Valid) {
    const char *message = "Sensor error";
    if (reading.status == Status::Starting) message = "Starting...";
    if (reading.status == Status::Adjusting) message = "Adjusting...";
    if (reading.status == Status::Dark) message = "Too dark";
    if (reading.status == Status::Bright) message = "Too bright";
    screen.println(message);
    screen.println("Check serial / wiring");
    return;
  }
  screen.printf("%s  %.2f lux\n", reading.sensor == Sensor::Tsl ? "TSL2591" : "VEML7700", reading.lux);
  screen.printf("EV100 %.1f\n", ev100(reading.lux));
  float seconds = exposureSeconds(reading.lux, apertureValues[apertureIndex], isoValues[isoIndex]);
  screen.setTextFont(4);
  if (seconds < 1.0f) {
    screen.printf("1/%.0f s", 1.0f / seconds);
  } else {
    screen.printf("%.1f s", seconds);
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(ISO_BUTTON, INPUT_PULLUP);
  pinMode(APERTURE_BUTTON, INPUT);
  screen.init();
  screen.setRotation(1);
  screen.fillScreen(TFT_BLACK);
  Wire.begin(SDA_PIN, SCL_PIN);
  hasTsl = tsl.begin();
  hasVeml = veml.begin();
  Serial.printf("TSL2591: %s, VEML7700: %s\n", hasTsl ? "found" : "missing", hasVeml ? "found" : "missing");
  if (hasTsl) setTslRange();
  if (hasVeml) {
    veml.setGain(VEML7700_GAIN_1_8);
    veml.setIntegrationTime(VEML7700_IT_25MS);
  }
  if (xTaskCreate(sampleTask, "sensors", 4096, nullptr, 1, nullptr) != pdPASS) {
    Serial.println("Failed to start sensor task");
    latest.status = Status::Error;
  }
}

void loop() {
  static bool isoDown = false, apertureDown = false;
  static unsigned long isoChanged = 0, apertureChanged = 0, lastDraw = 0;
  bool redraw = false;
  if (buttonPressed(ISO_BUTTON, isoDown, isoChanged)) {
    isoIndex = (isoIndex + 1) % (sizeof(isoValues) / sizeof(isoValues[0]));
    redraw = true;
  }
  if (buttonPressed(APERTURE_BUTTON, apertureDown, apertureChanged)) {
    apertureIndex = (apertureIndex + 1) % (sizeof(apertureValues) / sizeof(apertureValues[0]));
    redraw = true;
  }
  if (redraw || millis() - lastDraw >= 500) {
    Reading reading;
    portENTER_CRITICAL(&readingLock);
    reading = latest;
    portEXIT_CRITICAL(&readingLock);
    draw(reading);
    lastDraw = millis();
  }
  delay(10);
}
