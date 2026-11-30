# Robo ESP32 Firmware

## Build system / project layout
- `firmware/` is an **ESP-IDF** project (CMake + `idf.py`), not Arduino/PlatformIO.
- `firmware/Tine robo/` is an unused PlatformIO stub targeting `featheresp32-s2` with `framework = espidf`. Do not use it without asking.
- ESP-IDF v5.5.6 is installed at `~/esp/esp-idf`. Load it with `. ~/esp/esp-idf/export.sh`.
- Build: `idf.py -C firmware build`
- Flash/monitor: `idf.py -C firmware -p /dev/ttyUSB0 flash monitor`

## Hardware
- Board: ESP32 Dev Module (ESP32-WROOM, 30-pin, micro-USB)
- Microphone: INMP441 (I2S, input only)
- Amplifier: MAX98357A I2S breakout (LRC, BCLK, DIN, SD, GAIN, Vin, GND)
- Speaker: small passive 4 ohm / 8 ohm speaker on the amp OUT+/OUT- screw terminal
- Display: I2C OLED, 4 pins (VCC, GND, SCL, SDA), 128x64, controller probably SSD1306 (could be SH1106), address 0x3C

## Pin map
| Signal | ESP32 GPIO |
| --- | --- |
| I2S BCLK (shared) | 26 |
| I2S WS / LRC (shared) | 25 |
| INMP441 SD (mic data in) | 33 |
| MAX98357A DIN (speaker data out) | 27 |
| OLED SDA | 21 |
| OLED SCL | 22 |

- INMP441 L/R is tied to GND (left channel).
- MAX98357A SD must be pulled high / enabled for sound.
- Do not reuse GPIO 22 for audio; it caused an earlier conflict.

## Firmware facts
- The main firmware uses the ESP-IDF new `i2s_std` driver, not the legacy `driver/i2s.h` API.
- Serial test mode is enabled by default (`CONFIG_ROBO_SERIAL_TEST_MODE=y`): no Wi-Fi, BLE, server, or provisioning at boot.
- Serial commands include `msg`, `setmsg`, `getmsg`, `home`, `tone`, `volume`, `mic`, `status`, `reboot`, and `help`.
- Pins and the startup message are configurable via `idf.py -C firmware menuconfig` under "Robo device firmware"; defaults live in `firmware/sdkconfig.defaults`.
- Any standalone bench test should be a separate ESP-IDF app/project so it cannot disturb the main firmware.

## User-reported issue (unverified)
- An earlier legacy-API speaker tone test reportedly succeeded on `i2s_driver_install`, `i2s_set_pin`, and full `i2s_write`, but the speaker stayed silent. Suspect hardware first: MAX98357A SD pin, power, loose screw terminal, or breadboard contact. Do not work around a hardware fault in software.

## Working rules
- Inspect before changing; ask before modifying code that already works.
- Keep changes small and explain each file touched.
- Show a diff summary before finishing.
- Warn about acoustic feedback if the mic and speaker are close together.
