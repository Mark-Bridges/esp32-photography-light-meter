#include <Arduino.h>
#include <Wire.h>
#include <TFT_eSPI.h>
#include <Adafruit_TSL2561_U.h>
#include <Adafruit_VEML7700.h>
#include <math.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <esp_sleep.h>
#include <driver/gpio.h>
#include <qrcode.h>
#include "meter_math.h"
#include "meter_settings.h"
#include "settings_page.h"
#include "shutter_display.h"
#include "wifi_qr.h"

constexpr int SDA_PIN = 21;
constexpr int SCL_PIN = 22;
constexpr int ISO_BUTTON = 0;
constexpr int APERTURE_BUTTON = 35;
constexpr uint8_t TSL_ADDRESS = TSL2561_ADDR_FLOAT; // ADDR unconnected: 0x39
constexpr uint8_t VEML_ADDRESS = 0x10;

const int isoValues[] = {100, 200, 400, 800, 1600, 3200, 6400};
const float apertureValues[] = {1.4f, 2.0f, 2.8f, 4.0f, 5.6f, 8.0f,
                                11.0f, 16.0f, 22.0f};
size_t isoIndex = 0;
size_t apertureIndex = 2;

TFT_eSPI screen;
Adafruit_TSL2561_Unified tsl(TSL_ADDRESS, 2561);
Adafruit_VEML7700 veml;
bool hasTsl = false;
bool hasVeml = false;
portMUX_TYPE readingLock = portMUX_INITIALIZER_UNLOCKED;
MeterSettings settings;
WebServer web(80);
bool settingsOpen = false;
bool closeRequested = false, sleepRequested = false;
bool stopSampling = false, samplingStopped = false;
TaskHandle_t sensorTask = nullptr;
uint32_t lastActivity = 0, lastWebActivity = 0;
String hotspotName, hotspotPassword;
bool showWebQr = false;

enum class Status { Starting, Valid, Adjusting, Dark, Bright, Error };
struct Reading {
  float lux;
  Sensor sensor;
  Status status;
};
Reading latest = {0, Sensor::None, Status::Starting};
ShutterDisplay meterShutter, cameraShutter;

const char *meterShutterText(const Reading &reading) {
  static size_t lastIso = isoIndex, lastAperture = apertureIndex;
  if (lastIso != isoIndex || lastAperture != apertureIndex) meterShutter.reset();
  lastIso = isoIndex;
  lastAperture = apertureIndex;
  return meterShutter.update(reading.status == Status::Valid ?
    exposureSeconds(reading.lux, apertureValues[apertureIndex], isoValues[isoIndex]) : NAN);
}

struct TslRange {
  tsl2561Gain_t gain;
  tsl2561IntegrationTime_t time;
  uint16_t limit;
};
// Ordered from least to most sensitive.
const TslRange ranges[] = {
    {TSL2561_GAIN_1X, TSL2561_INTEGRATIONTIME_13MS, TSL2561_CLIPPING_13MS},
    {TSL2561_GAIN_1X, TSL2561_INTEGRATIONTIME_101MS, TSL2561_CLIPPING_101MS},
    {TSL2561_GAIN_1X, TSL2561_INTEGRATIONTIME_402MS, TSL2561_CLIPPING_402MS},
    {TSL2561_GAIN_16X, TSL2561_INTEGRATIONTIME_402MS, TSL2561_CLIPPING_402MS},
};
size_t rangeIndex = 2;

bool responds(uint8_t address) {
  Wire.beginTransmission(address);
  return Wire.endTransmission() == 0;
}

void setTslRange() {
  tsl.setIntegrationTime(ranges[rangeIndex].time);
  tsl.setGain(ranges[rangeIndex].gain);
}

struct Sample {
  float lux;
  Status status;
};
Sample latestTsl = {0, Status::Starting}, latestVeml = {0, Status::Starting};

bool saveSettings(const MeterSettings &value) {
  Preferences prefs;
  if (!prefs.begin("light-meter", false)) return false;
  bool ok = prefs.putBytes("settings", &value, sizeof(value)) == sizeof(value);
  prefs.end();
  return ok;
}

void loadSettings() {
  Preferences prefs;
  if (prefs.begin("light-meter", true)) {
    MeterSettings saved;
    // Older settings contain the first six 32-bit fields only. Preserve them
    // and leave the newly appended camera reference at its default values.
    size_t bytes = prefs.getBytesLength("settings");
    if ((bytes == sizeof(saved) || bytes == 24) &&
        prefs.getBytes("settings", &saved, bytes) == bytes &&
        validSettings(saved)) settings = saved;
    prefs.end();
  }
  isoIndex = settings.isoIndex;
  apertureIndex = settings.apertureIndex;
}

Sample readTsl() {
  if (!responds(TSL_ADDRESS)) return {0, Status::Error};
  uint16_t full = 0, ir = 0;
  tsl.getLuminosity(&full, &ir);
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
  // The TSL2561 library returns whole lux; zero cannot provide an exposure.
  float lux = tsl.calculateLux(full, ir);
  if (lux == 0) return {0, Status::Dark};
  if (!isfinite(lux) || lux < 0 || lux >= 65536) return {0, Status::Error};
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
    portENTER_CRITICAL(&readingLock);
    bool stop = stopSampling;
    MeterSettings current = settings;
    portEXIT_CRITICAL(&readingLock);
    if (stop) {
      // Acknowledge only between complete sensor transactions.
      portENTER_CRITICAL(&readingLock);
      samplingStopped = true;
      portEXIT_CRITICAL(&readingLock);
      vTaskDelay(pdMS_TO_TICKS(20));
      continue;
    }
    Sample t = hasTsl ? readTsl() : Sample{0, Status::Error};
    Sample v = hasVeml ? readVeml() : Sample{0, Status::Error};
    float tLux = t.lux * current.tslFactor, vLux = v.lux * current.vemlFactor;
    Sensor chosen = selectSensor(previous, t.status == Status::Valid, tLux,
                                 v.status == Status::Valid, vLux);
    Reading next = {0, chosen, Status::Error};
    if (chosen != Sensor::None) {
      next.lux = chosen == Sensor::Tsl ? tLux : vLux;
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
    latestTsl = t;
    latestVeml = v;
    portEXIT_CRITICAL(&readingLock);
    if (next.status == Status::Valid) {
      Serial.printf("%s: %.4f lux\n", chosen == Sensor::Tsl ? "TSL2561" : "VEML7700", next.lux);
    }
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}

const char *statusText(Status status) {
  switch (status) {
    case Status::Valid: return "Valid";
    case Status::Starting: return "Starting";
    case Status::Adjusting: return "Adjusting";
    case Status::Dark: return "Too dark";
    case Status::Bright: return "Too bright";
    default: return "Sensor error";
  }
}

String sensorJson(const Sample &s, float factor, bool present) {
  String result = "{\"status\":\"";
  result += present ? statusText(s.status) : "Missing";
  result += "\",\"raw\":";
  result += s.status == Status::Valid ? String(s.lux, 4) : "null";
  result += ",\"lux\":";
  result += s.status == Status::Valid ? String(s.lux * factor, 4) : "null";
  return result + "}";
}

void configureWeb() {
  web.on("/", HTTP_GET, []() {
    lastWebActivity = millis();
    web.sendHeader("Cache-Control", "no-store");
    web.send_P(200, "text/html", SETTINGS_PAGE);
  });
  web.on("/api/status", HTTP_GET, []() {
    portENTER_CRITICAL(&readingLock);
    Sample t = latestTsl, v = latestVeml;
    Reading reading = latest;
    MeterSettings current = settings;
    portEXIT_CRITICAL(&readingLock);
    String exposure = statusText(reading.status);
    const char *shutter = meterShutterText(reading);
    float shutterOffset = meterShutter.offsetStops(reading.status == Status::Valid ?
      exposureSeconds(reading.lux, apertureValues[apertureIndex], isoValues[isoIndex]) : NAN);
    if (reading.status == Status::Valid) {
      exposure = "ISO " + String(isoValues[isoIndex]) + " / f/" + String(apertureValues[apertureIndex], 1) +
                 " / EV100 " + String(ev100(reading.lux), 2) + " / ";
      exposure += shutter;
    }
    Sample reference = current.cameraSensor == 1 ? t : v;
    float referenceLux = reference.lux * (current.cameraSensor == 1 ? current.tslFactor : current.vemlFactor);
    const char *cameraTime = cameraShutter.update(current.cameraSensor != 0 && reference.status == Status::Valid && referenceLux > 0 ?
      250.f * current.cameraAperture * current.cameraAperture / (current.cameraIso * referenceLux) : NAN);
    String json = "{\"tsl\":" + sensorJson(t, current.tslFactor, hasTsl) +
      ",\"veml\":" + sensorJson(v, current.vemlFactor, hasVeml) +
      ",\"meterIso\":" + String(isoValues[isoIndex]) + ",\"meterAperture\":" + String(apertureValues[apertureIndex], 1) +
      ",\"meterShutter\":\"" + shutter + "\",\"shutterOffset\":" + (isfinite(shutterOffset) ? String(shutterOffset, 4) : String("null")) +
      ",\"cameraShutter\":\"" + cameraTime + "\",\"active\":\"" + (reading.sensor == Sensor::Tsl ? "TSL2561" : reading.sensor == Sensor::Veml ? "VEML7700" : "None") +
      "\",\"exposure\":\"" + exposure + "\",\"settings\":{\"tsl\":" + String(current.tslFactor, 8) +
      ",\"veml\":" + String(current.vemlFactor, 8) + ",\"sleep\":" + String(current.sleepSeconds) +
      ",\"cameraIso\":" + String(current.cameraIso, 0) +
      ",\"cameraAperture\":" + String(current.cameraAperture, 6) +
      ",\"cameraSeconds\":" + String(current.cameraSeconds, 9) +
      ",\"cameraSensor\":" + String(current.cameraSensor) + "}}";
    web.sendHeader("Cache-Control", "no-store");
    web.send(200, "application/json", json);
  });
  web.on("/api/settings", HTTP_POST, []() {
    lastWebActivity = millis();
    MeterSettings next = settings;
    float seconds;
    if (!parseSettingNumber(web.arg("tsl").c_str(), next.tslFactor) ||
        !parseSettingNumber(web.arg("veml").c_str(), next.vemlFactor) ||
        !parseSettingNumber(web.arg("sleep").c_str(), seconds) ||
        seconds < 0 || seconds > 3600 || floorf(seconds) != seconds) {
      web.send(400, "text/plain", "Enter valid factors and a whole number of seconds.");
      return;
    }
    next.sleepSeconds = static_cast<uint32_t>(seconds);
    if (web.hasArg("cameraIso") || web.hasArg("cameraAperture") ||
        web.hasArg("cameraSeconds") || web.hasArg("cameraSensor")) {
      String sensor = web.arg("cameraSensor");
      if (!parseSettingNumber(web.arg("cameraIso").c_str(), next.cameraIso) ||
          !parseSettingNumber(web.arg("cameraAperture").c_str(), next.cameraAperture) ||
          !parseSettingNumber(web.arg("cameraSeconds").c_str(), next.cameraSeconds) ||
          (sensor != "tsl" && sensor != "veml")) {
        web.send(400, "text/plain", "Invalid camera reference. Nothing saved.");
        return;
      }
      next.cameraSensor = sensor == "tsl" ? 1 : 2;
    }
    next.isoIndex = isoIndex;
    next.apertureIndex = apertureIndex;
    if (!validSettings(next)) {
      web.send(400, "text/plain", "Invalid settings or camera reference. Factors: 0.01–100; sleep: 0 or 15–3600 seconds.");
      return;
    }
    if (!saveSettings(next)) {
      web.send(500, "text/plain", "Could not save settings. Previous settings retained.");
      return;
    }
    portENTER_CRITICAL(&readingLock);
    settings = next;
    portEXIT_CRITICAL(&readingLock);
    meterShutter.reset();
    cameraShutter.reset();
    web.send(200, "text/plain", "Settings saved. Calibration applies to the next reading.");
  });
  web.on("/api/touch", HTTP_POST, []() {
    lastWebActivity = millis();
    web.send(200, "text/plain", "OK");
  });
  web.on("/api/close", HTTP_POST, []() {
    closeRequested = true;
    web.send(200, "text/plain", "Returning to the meter. Wi-Fi will disconnect.");
  });
  web.on("/api/sleep", HTTP_POST, []() {
    sleepRequested = true;
    web.send(200, "text/plain", "Going to sleep. Press RST to restart the meter.");
  });
  web.onNotFound([]() { web.send(404, "text/plain", "Not found"); });
}

void closeSettings() {
  web.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  settingsOpen = false;
  lastActivity = millis();
}

void drawSettingsConnection() {
  // Version 4-M holds the generated Wi-Fi credentials (under 62 bytes).
  // 33 modules + a four-module quiet border on each side = 123 pixels at 3x.
  constexpr uint8_t version = 4, scale = 3, border = 4;
  QRCode qr;
  uint8_t modules[137]; // ceil(33 * 33 / 8)
  String url = "http://" + WiFi.softAPIP().toString();
  char wifiPayload[63];
  bool validPayload = formatWifiQr(wifiPayload, hotspotName.c_str(), hotspotPassword.c_str());
  String payload = showWebQr ? url : String(wifiPayload);
  screen.fillScreen(TFT_BLACK);
  if ((showWebQr || validPayload) && qrcode_initText(&qr, modules, version, ECC_MEDIUM, payload.c_str()) == 0) {
    screen.fillRect(0, 6, 123, 123, TFT_WHITE);
    for (uint8_t y = 0; y < qr.size; ++y) {
      for (uint8_t x = 0; x < qr.size; ++x) {
        if (qrcode_getModule(&qr, x, y))
          screen.fillRect((x + border) * scale, 6 + (y + border) * scale, scale, scale, TFT_BLACK);
      }
    }
  }
  screen.setTextFont(1);
  screen.setTextSize(1);
  screen.setTextColor(TFT_WHITE, TFT_BLACK);
  screen.drawString(showWebQr ? "2. Open settings" : "1. Join Wi-Fi", 128, 6);
  screen.drawString(showWebQr ? "Scan with camera" : "Use Wi-Fi scanner", 128, 20);
  screen.drawString(hotspotName, 128, 38);
  screen.drawString("Pass:", 128, 51);
  screen.drawString(hotspotPassword, 128, 62);
  screen.drawString("192.168.4.1", 128, 80);
  screen.drawString("Tap: next QR", 128, 102);
  screen.drawString("Hold both: exit", 128, 117);
}

void openSettings() {
  hotspotName = "LightMeter-" + String(static_cast<uint32_t>(ESP.getEfuseMac()) & 0xffff, HEX);
  char password[14];
  formatHotspotPassword(password, esp_random(), static_cast<uint16_t>(esp_random()));
  hotspotPassword = password;
  WiFi.mode(WIFI_AP);
  if (!WiFi.softAP(hotspotName.c_str(), hotspotPassword.c_str())) {
    WiFi.mode(WIFI_OFF);
    Serial.println("Could not start settings Wi-Fi");
    screen.fillScreen(TFT_BLACK);
    screen.setTextFont(2);
    screen.setCursor(4, 4);
    screen.println("Wi-Fi setup failed");
    delay(1500);
    return;
  }
  settingsOpen = true;
  lastWebActivity = millis();
  web.begin();
  showWebQr = false;
  drawSettingsConnection();
}

void enterSleep() {
  portENTER_CRITICAL(&readingLock);
  stopSampling = true;
  samplingStopped = false;
  portEXIT_CRITICAL(&readingLock);
  uint32_t started = millis();
  bool stopped = sensorTask == nullptr;
  while (!stopped && millis() - started < 3000) {
    portENTER_CRITICAL(&readingLock);
    stopped = samplingStopped;
    portEXIT_CRITICAL(&readingLock);
    delay(10);
  }
  if (!stopped) {
    // Leave the meter awake rather than interrupting an I2C transaction.
    portENTER_CRITICAL(&readingLock);
    stopSampling = false;
    portEXIT_CRITICAL(&readingLock);
    Serial.println("Sleep cancelled: sensor task did not stop");
    lastActivity = millis();
    return;
  }
  MeterSettings saved = settings;
  saved.isoIndex = isoIndex;
  saved.apertureIndex = apertureIndex;
  if (!saveSettings(saved)) Serial.println("Could not save ISO/aperture before sleep");
  // TSL2561 getLuminosity() already powers it down after each sample.
  if (hasVeml) veml.enable(false);
  if (settingsOpen) closeSettings();
  WiFi.mode(WIFI_OFF);
  screen.fillScreen(TFT_BLACK);
  screen.setTextFont(2);
  screen.setCursor(4, 4);
  screen.println("Sleeping - press RST");
  delay(700);
  screen.writecommand(TFT_DISPOFF);
  screen.writecommand(TFT_SLPIN);
  delay(120);
  digitalWrite(TFT_BL, LOW);
  gpio_hold_en(static_cast<gpio_num_t>(TFT_BL));
  gpio_deep_sleep_hold_en();
  Serial.flush();
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  esp_deep_sleep_start(); // RST resets the board; no periodic wakeups.
}

void draw(const Reading &reading) {
  const char *shutter = meterShutterText(reading);
  screen.fillScreen(TFT_BLACK);
  screen.setTextColor(TFT_WHITE, TFT_BLACK);
  screen.setTextFont(4);
  screen.drawString("ISO " + String(isoValues[isoIndex]), 4, 3);
  screen.drawRightString("f/" + String(apertureValues[apertureIndex], 1), 236, 3, 4);
  screen.setTextFont(2);
  screen.setCursor(4, 36);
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
  screen.printf("%s  %.2f lux\n", reading.sensor == Sensor::Tsl ? "TSL2561" : "VEML7700", reading.lux);
  screen.printf("EV100 %.1f\n", ev100(reading.lux));
  screen.setTextFont(4);
  screen.setCursor(4, 76);
  screen.print(shutter);
  float offset = meterShutter.offsetStops(exposureSeconds(reading.lux, apertureValues[apertureIndex], isoValues[isoIndex]));
  screen.setTextFont(2);
  screen.setCursor(4, 108);
  if (isfinite(offset)) {
    float rounded = roundf(offset * 10) / 10;
    if (rounded == 0) screen.print("0.0 stop (on target)");
    else screen.printf("%+.1f stop (%s)", rounded, rounded > 0 ? "over" : "under");
  } else screen.print("Outside shutter range");
}

void setup() {
  Serial.begin(115200);
  gpio_deep_sleep_hold_dis();
  gpio_hold_dis(static_cast<gpio_num_t>(TFT_BL));
  loadSettings();
  WiFi.persistent(false); // Temporary AP credentials should not be written to flash.
  WiFi.mode(WIFI_OFF);
  configureWeb();
  pinMode(ISO_BUTTON, INPUT_PULLUP);
  pinMode(APERTURE_BUTTON, INPUT);
  screen.init();
  screen.setRotation(1);
  screen.fillScreen(TFT_BLACK);
  Wire.begin(SDA_PIN, SCL_PIN);
  hasTsl = responds(TSL_ADDRESS) && tsl.begin();
  hasVeml = veml.begin();
  Serial.printf("TSL2561: %s, VEML7700: %s\n", hasTsl ? "found" : "missing", hasVeml ? "found" : "missing");
  if (hasTsl) {
    tsl.enableAutoRange(false); // Our range table controls both gain and timing.
    setTslRange();
  }
  if (hasVeml) {
    veml.setGain(VEML7700_GAIN_1_8);
    veml.setIntegrationTime(VEML7700_IT_25MS);
  }
  if (xTaskCreate(sampleTask, "sensors", 4096, nullptr, 1, &sensorTask) != pdPASS) {
    Serial.println("Failed to start sensor task");
    latest.status = Status::Error;
  }
  lastActivity = millis();
}

void loop() {
  static uint8_t rawButtons = 0, buttons = 0;
  static uint32_t changedAt = 0, bothSince = 0, lastDraw = 0;
  static bool chord = false, chordHandled = false;
  uint32_t now = millis();
  uint8_t raw = (digitalRead(ISO_BUTTON) == LOW ? 1 : 0) |
                (digitalRead(APERTURE_BUTTON) == LOW ? 2 : 0);
  bool redraw = false;
  if (raw != rawButtons) { rawButtons = raw; changedAt = now; }
  if (now - changedAt >= 40 && buttons != rawButtons) {
    uint8_t released = buttons & ~rawButtons;
    buttons = rawButtons;
    lastActivity = lastWebActivity = now;
    if (buttons == 3) { chord = true; bothSince = now; }
    // Single-button actions happen on release, so a two-button hold changes neither setting.
    if (!chord && !settingsOpen) {
      if (released & 1) isoIndex = (isoIndex + 1) % (sizeof(isoValues) / sizeof(isoValues[0]));
      if (released & 2) apertureIndex = (apertureIndex + 1) % (sizeof(apertureValues) / sizeof(apertureValues[0]));
      redraw = released != 0;
    }
    if (!chord && settingsOpen && released != 0) {
      showWebQr = !showWebQr;
      drawSettingsConnection();
    }
    if (buttons == 0) { chord = false; chordHandled = false; }
  }
  if (buttons == 3 && !chordHandled && now - bothSince >= 2000) {
    chordHandled = true;
    if (settingsOpen) closeSettings(); else openSettings();
    redraw = true;
  }
  if (settingsOpen) {
    web.handleClient();
    if (closeRequested || idleExpired(millis(), lastWebActivity, 600)) {
      closeRequested = false;
      delay(100); // Allow the HTTP response to leave before disconnecting.
      closeSettings();
      redraw = true;
    }
  }
  if (sleepRequested || (!settingsOpen && buttons == 0 &&
      idleExpired(millis(), lastActivity, settings.sleepSeconds))) {
    if (sleepRequested) delay(100); // Let the web response reach the client.
    sleepRequested = false;
    enterSleep();
  }
  if (!settingsOpen && (redraw || millis() - lastDraw >= 500)) {
    Reading reading;
    portENTER_CRITICAL(&readingLock);
    reading = latest;
    portEXIT_CRITICAL(&readingLock);
    draw(reading);
    lastDraw = millis();
  }
  delay(10);
}
