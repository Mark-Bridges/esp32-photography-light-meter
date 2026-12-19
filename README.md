# ESP32 photography light meter

An experimental **incident-light** meter for the original ESP32 TTGO/LILYGO T-Display (1.14-inch, 135 x 240 ST7789 screen). It displays lux, EV at ISO 100, and a suggested shutter time for a selected ISO and aperture. A TSL2561 is used for dim light; an optional VEML7700 extends the bright-light range. Either sensor can be used on its own.

This is a prototype, not a calibrated photographic instrument. Sensor spectral response, the diffuser, light direction and calibration all affect accuracy. Verify exposure against a known meter or camera before relying on it, especially in very dim light and with LED or other non-daylight sources.

## Wiring

With power disconnected, connect the breakout boards in parallel:

| T-Display | TSL2561  | VEML7700 |
|-----------|----------|----------|
| 3V3       | VIN / 3V | VIN / 3V |
| GND       | GND      | GND      |
| GPIO 21   | SDA      | SDA      |
| GPIO 22   | SCL      | SCL      |

Use **3.3 V** and check your particular breakout's pin labels and voltage requirements. I2C requires pull-up resistors to 3.3 V; many breakout boards already include them. Do not connect 5 V pull-ups to the ESP32. No interrupt pins are required. The TSL2561 is configured for I2C address `0x39` (ADDR unconnected) and the VEML7700 uses `0x10`. If ADDR is tied to GND (`0x29`) or 3.3 V (`0x49`), change `TSL_ADDRESS` in `src/main.cpp` to match. Use the original ESP32 T-Display, not the differently wired T-Display S3 or another board revision without checking its pinout.

For incident readings, put both sensors close together behind the same suitable white translucent diffuser. Point the diffuser from the subject toward the camera. The diffuser and its geometry change the reading: compare with a trusted incident meter under several lighting conditions and adjust each sensor's calibration factor in the web settings accordingly. The default 1.0 is **not calibrated**. Both sensors must receive the same light; compare them in the overlap region before trusting the automatic handover.

## Build and flash

1. Install [VS Code](https://code.visualstudio.com/) and its [PlatformIO IDE extension](https://platformio.org/install/ide?install=vscode), or install [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html).
2. Open this project folder in VS Code, connect the board with a data-capable USB cable, and select **PlatformIO: Upload**. Or run `pio run -t upload` in the project directory.
3. If necessary select the correct serial port in PlatformIO. Use `pio device monitor` at 115200 baud for sensor diagnostics.

The firmware is configured for the original T-Display's ST7789 pins in `platformio.ini`. If the display stays dark, check the board revision and USB power first. If no sensor is found, check the wiring, power, and I2C addresses, then restart.

## Operation

- Press the GPIO 0 (BOOT) button to cycle ISO 100, 200, 400, 800, 1600, 3200 and 6400.
- Press the GPIO 35 button to cycle aperture from f/1.4 to f/22.
- With both sensors present, the meter uses the TSL2561 below approximately 500 lux and the VEML7700 above approximately 1000 lux, with hysteresis between them. The VEML7700 is also used if the TSL2561 saturates. If only one sensor is present, it is used throughout its usable range. Sensor detection happens at startup; restart after changing wiring.
- The screen reports the active sensor. `Adjusting` means the TSL2561 is changing sensitivity. `Too dark`, `Too bright`, or `Sensor error` means a reliable exposure cannot be calculated. A missing sensor is not required.
- The TSL2561 automatically switches between 1x/16x gain and 13/101/402 ms integration. Its library reports whole lux, so sub-lux exposure measurement is not supported; a zero-lux result is reported as `Too dark` when no other valid sensor reading is available.
- Readings may take about one second in very low light. The display and web meter readout use common camera **1/3-stop shutter settings**, from 1/8000 s to 30 s. Selection uses the nearest step in exposure stops, with 0.08 stop of extra margin at each boundary to prevent flicker. ISO/aperture changes and calibration saves reset that margin. Large lighting changes update immediately. Exposures outside the table show `< 1/8000 s` or `> 30 s (Bulb)` rather than silently clamping. Long exposures may also require film reciprocity correction.

Only the suggested shutter display is rounded: lux, EV, calibration and the camera comparison's numerical stop difference retain continuous calculations. The saved camera target is displayed as entered; its live suggested shutter uses the same standard-step display as the meter. Actual available shutter settings vary by camera.

The estimated exposure uses the flat incident-meter relationship `EV100 = log2(lux / 2.5)` and `seconds = 250 * f_number^2 / (ISO * lux)`. A real diffuser needs calibration; a flat sensor is not automatically equivalent to a commercial hemispherical meter.


## Web settings and calibration

Hold both buttons for **two seconds after boot** to open settings. Do not hold BOOT during reset: that puts the ESP32 in its firmware-download mode. Scan the first QR code with your phone to join the `LightMeter-xxxx` Wi-Fi network without typing its temporary password. Accept staying connected without Internet. Tap either button to show the second QR code, which opens the settings page at `http://192.168.4.1`. Tap again to switch back. The network name, password and address remain visible for manual entry if your phone cannot scan the display. No Internet or home router is needed.

The page shows live uncalibrated and calibrated readings from both sensors, their status, and the current exposure. Set independent TSL2561 and VEML7700 multipliers, then select **Save settings**. Settings are stored in flash and survive reset/power loss. Defaults are 1.0 for each factor and 120 seconds for automatic sleep. Invalid values are rejected without replacing saved settings.

For a trusted reference in lux, use `factor = reference lux / uncalibrated sensor lux`. For example, 100 reference lux and 80 uncalibrated lux gives 1.25. Calibrate with the final diffuser and enclosure fitted, in steady light, with both sensors receiving the same illumination. Check several light levels and the overlap region. A larger factor increases reported lux and shortens the suggested exposure. Factors also apply before the automatic sensor handover thresholds. Do not compensate for an uncontrolled incident-versus-reflected camera comparison with a large arbitrary factor.

Select **Close Wi-Fi & return to meter**, or hold both buttons again, to exit. Wi-Fi is off during normal metering. Settings mode closes after ten minutes without a button press, page opening, edit, or save; background live-reading refreshes do not keep it awake indefinitely. Single-button ISO/aperture changes now happen on release, and the two-button gesture does not change them.

If an Android camera/scanner displays text or asks you to connect manually, try the QR scanner inside Android's Wi-Fi settings (often under **Add network**). Some generic scanning apps decode the text without offering Wi-Fi setup. The first QR is for joining Wi-Fi; the second opens the settings URL after joining. Generated passphrases start with `m` to avoid all-hex ambiguity, and the Wi-Fi QR explicitly identifies a visible WPA network. If Android has retained an older password for this temporary hotspot, forget that saved network and scan the current code again. Manual entry remains available.

### Sensor handover

With both sensors valid, the meter switches from TSL2561 to VEML7700 when the calibrated TSL2561 reading exceeds 1000 lux. It switches back when the calibrated VEML7700 reading falls below 500 lux. The gap prevents rapid switching when readings hover near a threshold. An unavailable, adjusting or saturated sensor yields to the other valid sensor.

These are starting thresholds, not measured accuracy boundaries for the assembled meter. The VEML7700 is deliberately fixed at 1/8 gain and 25 ms for bright-light headroom (1.8432 lux per raw count), while the TSL2561 adjusts gain/integration for dimmer conditions. Frequent TSL2561 use indoors or in dim light is expected; the VEML7700 can also measure dim light with different settings. Compare both calibrated readings in steady light around 500–1000 lux before changing thresholds. A large disagreement should be investigated as calibration, diffuser/placement or spectral-response differences; changing the threshold does not correct it.

### Camera-reference calibration (no lux meter required)

1. Use steady continuous light and a matte photographic grey card. Set the camera to a fixed ISO with Auto ISO off, zero exposure compensation and no flash. Spot-meter the card (or fill the metered area with it) and note the ISO, aperture and shutter time that centre the camera's exposure indicator.
2. Place this meter at the card, with its final diffuser facing the camera, without casting a shadow on it. Keep the light unchanged. Open the web settings and select **Capture meter readings**. This freezes the reference samples while live readings continue above.
3. Select TSL2561 or VEML7700 and enter the camera ISO, f-number and shutter duration. Shutter accepts fractions such as `1/250` or seconds such as `0.004` or `2`. The camera settings do not have to match the meter's selected ISO/aperture.
4. Select **Save camera calibration** to calculate and save the selected sensor's factor and the camera reference together. **Calculate selected sensor factor** remains available to preview the correction before saving. The other sensor's factor is unchanged. Repeat for the other sensor if its captured sample is valid, or recapture in suitable light. Missing, saturated or otherwise invalid samples cannot be used.

The saved camera ISO, aperture, shutter duration and reference sensor are restored when the page is reopened or the board restarts. The most recently saved camera reference is retained; each sensor still has its own factor. Existing factors and power settings are preserved when upgrading from firmware without saved camera references.

Below the sensor outputs, **Meter** identifies the automatically selected sensor and uses the meter's own ISO/aperture. **Saved camera reference** separately shows the target shutter and a live shutter calculated from the reference sensor at the saved camera ISO/aperture, plus the difference in stops. In unchanged lighting this comparison should match the reference after calibration, even if the meter has selected the other sensor or uses different exposure settings. Changing light changes the live shutter: the reference shutter is a calibration target, not a fixed output. Unsaved camera edits are not applied to this comparison, and a generic save will warn if camera edits have not been calculated.

The calculation is `factor = 250 * camera_f_number^2 / (camera_ISO * shutter_seconds * uncalibrated_sensor_lux)`. It derives an exposure-equivalent light level under the firmware's incident-meter model; it does not establish independently measured lux. It uses the uncalibrated sample so repeating the calculation does not multiply an existing correction again. Large changes (over two stops relative to the factor currently entered) prompt a placement/settings check before saving. Capture again if lighting changes, and validate at several levels and with both sensors.

The camera measures reflected light; this device measures incident light. A random bright or dark scene can bias camera calibration. Matching a grey-card reference makes the comparison more repeatable, but still matches that camera/lens/metering judgement. See [Sekonic's explanation of incident and reflected metering](https://sekonic.com/classroom/the-benefits-of-using-light-metering/).

## Battery and sleep

Set automatic sleep to **15–3600 seconds**, or **0** to disable it. The timer measures time since button activity; changing light does not reset it. Automatic sleep pauses while web settings are open, then starts afresh on exit. The page also has **Sleep now**.

Before deep sleep, the firmware finishes the active sensor transaction, powers down the VEML7700 (the TSL2561 already powers down between reads), turns off Wi-Fi, sends the display to sleep and holds its backlight off. Press **RST** to restart. ISO and aperture are saved before sleep and when web settings are saved; an unexpected reset before either event restores the last saved values.

Deep sleep is not a battery disconnect or a cell-protection circuit. Actual sleep current includes the board regulator, USB circuitry and sensor breakout LEDs; measure current before estimating runtime from the nominal 730 mAh capacity. This firmware provides no battery percentage, charging control or low-voltage cutoff. Verify the board revision, battery polarity, single-cell charging compatibility/current and cell protection separately. Treat an unidentified salvaged cell without confirmed protection as unprotected; use USB for testing until the battery arrangement is verified.

## Verification

Build with `pio run`. Host tests in `test/meter_math_test.cpp` and `test/meter_settings_test.cpp` can each be compiled with a C++11-or-newer compiler and `include` on its include path. Run `node test/settings_page_test.js` for page logic checks. Hardware checks after flashing: open/close the hotspot; save factors and confirm them after RST; check a 15-second sleep timeout and RST restart; confirm sensor readings resume; measure sleep current with USB disconnected using a verified battery setup.
