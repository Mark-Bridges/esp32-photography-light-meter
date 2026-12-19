// Host fixture: compile with the project's QRCode/src/qrcode.c and include path.
// Uses synthetic credentials only; outputs a PGM with the TFT's QR geometry.
#include <stdio.h>
#include <assert.h>
#include "qrcode.h"
#include <string.h>
#include "wifi_qr.h"

int main(int argc, char **argv) {
  assert(argc == 3);
  char password[14], wifi[63];
  formatHotspotPassword(password, 0x012345ab, 0xcdef);
  assert(strcmp(password, "m012345abcdef") == 0);
  assert(formatWifiQr(wifi, "LightMeter-abcd", password));
  assert(strcmp(wifi, "WIFI:T:WPA;S:LightMeter-abcd;P:m012345abcdef;H:false;;") == 0);
  const char *payload = strcmp(argv[1], "wifi") == 0 ? wifi : argv[1];
  QRCode qr;
  uint8_t modules[137];
  assert(qrcode_getBufferSize(4) <= sizeof(modules));
  assert(qrcode_initText(&qr, modules, 4, ECC_MEDIUM, payload) == 0);
  FILE *out = fopen(argv[2], "wb");
  assert(out);
  fprintf(out, "P5\n240 135\n255\n");
  for (int y = 0; y < 135; ++y) {
    for (int x = 0; x < 240; ++x) {
      int pixel = 0;
      if (x < 123 && y >= 6 && y < 129) {
        int qx = x / 3 - 4, qy = (y - 6) / 3 - 4;
        pixel = (qx >= 0 && qy >= 0 && qx < qr.size && qy < qr.size &&
                 qrcode_getModule(&qr, qx, qy)) ? 0 : 255;
      }
      fputc(pixel, out);
    }
  }
  fclose(out);
}
