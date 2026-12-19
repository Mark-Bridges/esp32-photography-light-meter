#pragma once
#include <stdint.h>
#include <stdio.h>

// A non-hex prefix makes the passphrase unambiguously text to Wi-Fi scanners.
// Keep all 48 random bits and avoid characters needing Wi-Fi URI escaping.
inline void formatHotspotPassword(char (&out)[14], uint32_t first, uint16_t second) {
  snprintf(out, sizeof(out), "m%08lx%04lx", (unsigned long)first, (unsigned long)second);
}

inline bool formatWifiQr(char (&out)[63], const char *ssid, const char *password) {
  // SSID and password are internally generated, with no reserved characters.
  int length = snprintf(out, sizeof(out), "WIFI:T:WPA;S:%s;P:%s;H:false;;", ssid, password);
  return length > 0 && length < (int)sizeof(out); // Version 4-M byte capacity.
}
