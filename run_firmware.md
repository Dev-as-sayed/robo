# Running and Flashing the Robo Firmware

This project uses **ESP-IDF** (not PlatformIO). Do **not** create a `platformio.ini` — the
firmware lives in `firmware/` and is built with `idf.py`.

Target board: **classic ESP32 Dev Module** (ESP32-WROOM-32 class, 4 MB flash, no PSRAM).
Do not select an ESP32-S2/S3/C3 target.

---

## Quick Start (already-installed machine)

```bash
. ~/esp/esp-idf/export.sh
cd firmware
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor
```

Exit the serial monitor with `Ctrl+]`.

---

## Hardware Wiring (ESP32 Dev Module)

| Device | Device pin | ESP32 pin |
|---|---|---|
| SSD1306 OLED (I2C, 0x3C) | VCC / GND | 3V3 / GND |
| SSD1306 OLED | SDA | GPIO 21 |
| SSD1306 OLED | SCL | GPIO 22 |
| MAX98357A | Vin / GND | 5V (or 3V3) / GND |
| MAX98357A | BCLK | GPIO 26 |
| MAX98357A | LRC (WS) | GPIO 25 |
| MAX98357A | DIN | GPIO 27 |
| MAX98357A | SD | 3V3 (enable) |
| MAX98357A | OUT+ / OUT- | Speaker + / - |
| INMP441 | VDD / GND | 3V3 / GND |
| INMP441 | SCK | GPIO 26 (shared) |
| INMP441 | WS | GPIO 25 (shared) |
| INMP441 | SD | GPIO 33 |
| INMP441 | L/R | GND (left channel) |

The MAX98357A and INMP441 share BCLK/WS and run full-duplex on I2S0. If your mic has
separate clock pins, change the I2S options in `idf.py menuconfig`.

---

## 1. One-Time Environment Setup

### 1.1 Install ESP-IDF

The firmware needs **ESP-IDF 5.2 or newer**. This machine uses ESP-IDF v5.5.6 at
`~/esp/esp-idf`.

```bash
cd ~/esp/esp-idf
./install.sh esp32
```

If `cmake` and `ninja` are not installed system-wide, install ESP-IDF's copies:

```bash
python3 tools/idf_tools.py install cmake ninja
```

### 1.2 System packages (Fedora)

```bash
sudo dnf install -y \
  git wget flex bison gperf cmake ninja-build ccache \
  libffi-devel openssl-devel libusb1-devel python3-devel python3-pip
```

### 1.3 Load the ESP-IDF environment

Run this in **every new terminal** before using `idf.py`:

```bash
. ~/esp/esp-idf/export.sh
```

Verify:

```bash
idf.py --version
# ESP-IDF v5.5.6
```

### 1.4 Slow network workarounds

If GitHub or PyPI is slow/blocked:

```bash
# ESP-IDF tools: use Espressif's GitHub mirror
export IDF_GITHUB_ASSETS=dl.espressif.com/github_assets

# Python packages: use a PyPI mirror
export PIP_INDEX_URL=https://mirrors.aliyun.com/pypi/simple/
```

(Use a mirror that is reachable from your network; the Aliyun URL above was used during
initial setup.)

---

## 2. Build the Firmware

```bash
cd firmware
idf.py build
```

Notes:

- The first build downloads managed components (`esp-sr`, `esp_websocket_client`, `led_strip`,
  `lvgl`) and may take several minutes.
- Output image: `firmware/build/robo_firmware.bin`
- Partition layout (`firmware/partitions.csv`): 4 MB flash with two OTA app slots
  (`ota_0` @ `0x10000`, `ota_1` @ `0x200000`), 1 MB each.
- Useful commands:

```bash
idf.py size            # firmware size report
idf.py size-components # per-component size
```

### Project-specific config notes

These are already set in `firmware/sdkconfig.defaults`; do not remove them:

- `CONFIG_LV_CONF_SKIP=n` — required so LVGL uses `firmware/main/lv_conf.h` instead of the
  component's Kconfig defaults (fonts, custom tick).
- `CONFIG_ESP_WIFI_RX_IRAM_OPT=n` — frees >17 KB of IRAM; the default config overflows
  `iram0_0_seg` by ~2 KB with BT + Wi-Fi + LVGL enabled.
- `CONFIG_ROBO_ENABLE_WAKE_WORD=n` — WakeNet needs more RAM than this 4 MB/no-PSRAM board has.
  Voice via the talk button still works.
- `CONFIG_ROBO_SERIAL_TEST_MODE=y` — boots straight into the OLED/audio/serial test console
  without Wi-Fi provisioning or a server. Disable it in menuconfig for normal operation.

### Reconfigure pins / options

```bash
idf.py menuconfig
```

All board options are under **Robo device firmware**:

- SSD1306 OLED I2C pins (`ROBO_DISPLAY_I2C_*`)
- Shared I2S pins (`ROBO_I2S_BCLK_GPIO`, `ROBO_I2S_WS_GPIO`, `ROBO_I2S_DOUT_GPIO`,
  `ROBO_I2S_DIN_GPIO`)
- Buttons and status LED (`ROBO_BTN_*`, `ROBO_LED_STRIP_GPIO`)
- Server URL, device token, locale/timezone (development only)
- Audio thresholds and timeouts
- Default startup message (`ROBO_STARTUP_MESSAGE`) and serial test mode
  (`ROBO_SERIAL_TEST_MODE`)

---

## 3. Connect the ESP32

Connect the board over USB. Confirm the serial device and permissions:

```bash
ls /dev/ttyUSB*        # CP210x/CH340 boards
ls /dev/ttyACM*        # native USB / USB-JTAG boards
```

The user must be in the `dialout` group (log out and back in after adding):

```bash
sudo usermod -aG dialout "$USER"
```

Typical port: `/dev/ttyUSB0`.

---

## 4. Flash the Firmware

```bash
idf.py -p /dev/ttyUSB0 flash
```

Or flash and immediately open the monitor:

```bash
idf.py -p /dev/ttyUSB0 flash monitor
```

The flash step writes the bootloader, partition table, OTA data, and the app, then verifies
each hash. A hard reset is performed automatically.

### Alternative: raw esptool command

The build prints an equivalent command you can run from `firmware/`:

```bash
python -m esptool --chip esp32 -b 460800 \
  --before default_reset --after hard_reset write_flash \
  --flash_mode dio --flash_size 4MB --flash_freq 40m \
  0x1000 build/bootloader/bootloader.bin \
  0x8000 build/partition_table/partition-table.bin \
  0xd000 build/ota_data_initial.bin \
  0x10000 build/robo_firmware.bin
```

---

## 5. Monitor the Device

```bash
idf.py -p /dev/ttyUSB0 monitor
```

- Exit: `Ctrl+]`
- Reset the chip from the monitor: `Ctrl+T`, then `Ctrl+R`
- Expected boot log in serial test mode:

```text
I (...) app: Robo starting on esp32
I (...) app: device robo-xxxxxxxxxxxx firmware 0.1.0
I (...) console: serial console ready; type help
I (...) app: serial test mode: type 'help' in the monitor
```

The OLED shows your startup message and the serial prompt is `robo>`.

### Send a message from the serial monitor

Type a command after the `robo>` prompt and press Enter:

```text
robo> help
robo> msg Hello from my ESP32
robo> msg Line one|Line two
robo> setmsg Welcome to my robot
robo> getmsg
robo> home
robo> tone 880 300
robo> mic 2
robo> volume 80
robo> status
robo> reboot
```

| Command | What it does |
|---|---|
| `msg <text>` | Show text on the OLED (use `\|` for a line break) |
| `setmsg <text>` | Save the startup message to NVS and show it |
| `getmsg` | Print the saved startup message |
| `home` | Return the OLED to the clock/home screen |
| `tone [hz] [ms]` | Play a test tone on the MAX98357A (default 880 Hz, 250 ms) |
| `mic [seconds]` | Measure microphone RMS (default 1 s, max 10 s) |
| `volume [0-100]` | Get or set playback volume |
| `status` | Print pins, heap, uptime, and the saved message |
| `reboot` | Restart the ESP32 |

The default message can also be set without serial commands in
`idf.py menuconfig` → **Robo device firmware** → **Default OLED startup message**.

On first boot with `CONFIG_ROBO_SERIAL_TEST_MODE=n`, the device starts BLE provisioning,
advertising as `ROBO-<short-id>` with a setup code (POP) printed in the log.

---

## 6. Erase / Clean

Erase the whole flash (NVS, Wi-Fi credentials, OTA data, both app slots):

```bash
idf.py -p /dev/ttyUSB0 erase-flash
```

Remove build artifacts only:

```bash
idf.py fullclean
```

Nuclear option (regenerates `sdkconfig` from `sdkconfig.defaults` and re-downloads components):

```bash
rm -rf build sdkconfig sdkconfig.old managed_components
idf.py build
```

> `sdkconfig` is generated and not tracked. `sdkconfig.defaults` is the source of truth.

---

## 7. Troubleshooting

| Symptom | Fix |
|---|---|
| `idf.py: command not found` | Run `. ~/esp/esp-idf/export.sh` in the current shell |
| `Permission denied: /dev/ttyUSB0` | Add user to `dialout`, then log out/in |
| Wrong port / device not found | Run `dmesg` and check the last lines; try `/dev/ttyACM0` |
| Toolchain missing (`~/.espressif` absent) | `cd ~/esp/esp-idf && ./install.sh esp32` |
| CMake submodule errors | `cd ~/esp/esp-idf && git submodule update --init --recursive` |
| GitHub downloads stall | `export IDF_GITHUB_ASSETS=dl.espressif.com/github_assets` |
| PyPI downloads stall | `export PIP_INDEX_URL=<reachable-mirror>` |
| `region 'iram0_0_seg' overflowed` | Keep `CONFIG_ESP_WIFI_RX_IRAM_OPT=n` in `sdkconfig.defaults` |
| LVGL font/widget compile errors | Keep `CONFIG_LV_CONF_SKIP=n` and `main/lv_conf.h` in sync with the UI |
| Build cache looks stale after config edits | `idf.py fullclean && idf.py build` |

---

## 8. Current Known Runtime Issues

The default build uses **serial test mode** (`CONFIG_ROBO_SERIAL_TEST_MODE=y`), which skips
Wi-Fi, BLE provisioning, reminders, the status LED, and the WebSocket client. In this mode the
OLED, MAX98357A, INMP441, and serial console can be tested independently.

Normal cloud mode (`CONFIG_ROBO_SERIAL_TEST_MODE=n`) still has these open issues:

1. **BLE provisioning fails** with `provisioning failed: ESP_FAIL` on first boot.
2. **Crash after ~1 s**: `Guru Meditation Error: LoadProhibited` in `led_task` ->
   `reminders_alarm_active` (`firmware/main/reminders.c`), followed by a reboot.

To capture logs for debugging:

```bash
idf.py -p /dev/ttyUSB0 monitor
```

These are runtime code issues, not build/flash problems.
