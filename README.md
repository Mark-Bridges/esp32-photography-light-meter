# ESP32 photography light meter

An experimental **incident-light** meter for the original ESP32 TTGO/LILYGO T-Display (1.14-inch, 135 x 240 ST7789 screen). It displays lux, EV at ISO 100, and a suggested shutter time for a selected ISO and aperture. A TSL2591 is used for dim light; an optional VEML7700 extends the bright-light range. Either sensor can be used on its own.

This is a prototype, not a calibrated photographic instrument. Sensor spectral response, the diffuser, light direction and calibration all affect accuracy. Verify exposure against a known meter or camera before relying on it, especially in very dim light and with LED or other non-daylight sources.

## Wiring

With power disconnected, connect the breakout boards in parallel:

| T-Display | TSL2591 | VEML7700 |
|---|---|---|
| 3V3 | VIN / 3V | VIN / 3V |
| GND | GND | GND |
| GPIO 21 | SDA | SDA |
| GPIO 22 | SCL | SCL |

Use **3.3 V** and check your particular breakout's pin labels and voltage requirements. I2C requires pull-up resistors to 3.3 V; many breakout boards already include them. Do not connect 5 V pull-ups to the ESP32. No interrupt pins are required. The TSL2591 uses I2C address `0x29` and the VEML7700 uses `0x10`. Use the original ESP32 T-Display, not the differently wired T-Display S3 or another board revision without checking its pinout.

For incident readings, put both sensors close together behind the same suitable white translucent diffuser. Point the diffuser from the subject toward the camera. The diffuser and its geometry change the reading: compare with a trusted incident meter under several lighting conditions and adjust `CALIBRATION_FACTOR` in `src/main.cpp` accordingly. The default 1.0 is **not calibrated**. Both sensors must receive the same light; compare them in the overlap region before trusting the automatic handover.

## Build and flash

1. Install [VS Code](https://code.visualstudio.com/) and its [PlatformIO IDE extension](https://platformio.org/install/ide?install=vscode), or install [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html).
2. Open this project folder in VS Code, connect the board with a data-capable USB cable, and select **PlatformIO: Upload**. Or run `pio run -t upload` in the project directory.
3. If necessary select the correct serial port in PlatformIO. Use `pio device monitor` at 115200 baud for sensor diagnostics.

The firmware is configured for the original T-Display's ST7789 pins in `platformio.ini`. If the display stays dark, check the board revision and USB power first. If no sensor is found, check the wiring, power, and I2C addresses, then restart.

## Operation

- Press the GPIO 0 (BOOT) button to cycle ISO 100, 200, 400, 800, 1600, 3200 and 6400.
- Press the GPIO 35 button to cycle aperture from f/1.4 to f/22.
- With both sensors present, the meter uses the TSL2591 below approximately 500 lux and the VEML7700 above approximately 1000 lux, with hysteresis between them. The VEML7700 is also used if the TSL2591 saturates. If only one sensor is present, it is used throughout its usable range. Sensor detection happens at startup; restart after changing wiring.
- The screen reports the active sensor. `Adjusting` means the TSL2591 is changing sensitivity. `Too dark`, `Too bright`, or `Sensor error` means a reliable exposure cannot be calculated. A missing sensor is not required.
- Readings may take about one second in very low light. Shutter times are approximate rather than rounded to camera shutter stops; long exposures may also require film reciprocity correction.

The estimated exposure uses the flat incident-meter relationship `EV100 = log2(lux / 2.5)` and `seconds = 250 * f_number^2 / (ISO * lux)`. A real diffuser needs calibration; a flat sensor is not automatically equivalent to a commercial hemispherical meter.
