# BLE Provisioning

The phone performs the whole setup over Bluetooth Low Energy (BLE). BLE is only used
while the Robo is unpaired. After provisioning, the Robo and the phone both talk to the
backend over the internet; no phone-to-Robo network connection remains.

## Flow

1. Robo advertises `Robo-Setup` and shows a QR code containing its device ID on the OLED.
2. The Robo app scans the QR with the camera and proves it belongs to a Robo device.
3. Phone scans for the `Robo-Setup` BLE service and connects.
4. Phone reads the `deviceId` characteristic and confirms it matches the scanned QR.
5. Phone calls `POST /api/v1/devices/pairing-code` with the user's JWT, then
   `POST /api/v1/devices/pair { code, deviceId }` and receives the device token.
6. Phone writes `{ ssid, pass, token, serverUrl }\n` to the `config` characteristic in
   chunks of at most 180 bytes.
7. Robo saves the values to NVS, joins the 2.4 GHz network, opens `/ws/device`, and sends
   `hello { deviceId, token }`.
8. Phone watches the `status` notifications and polls `GET /devices` until the Robo is
   `ONLINE`.

The QR is only discovery/verification. Bluetooth still carries the Wi-Fi password and the
device token; nothing secret is encoded in the QR. "Set up without QR" remains available
as a fallback.

### QR payload

The OLED shows the raw device ID, `robo-<12 hex>`, as a QR code (LVGL QR, ECC Medium,
about 50×50 px on the 128×64 display). The scanner also accepts
`robo://setup?deviceId=robo-…` for future links, but the firmware currently prints the bare
ID.

## GATT layout

Service `6e400001-b5a3-f393-e0a9-e50e24dcca9e`:

| Characteristic | UUID | Access | Payload |
| --- | --- | --- | --- |
| deviceId | `6e400002-…` | Read | Stable device ID as UTF-8 |
| config | `6e400003-…` | Write | JSON + `\n`, chunked ≤180 bytes |
| status | `6e400004-…` | Notify | `wifi_connecting`, `wifi_ok`, `ws_ok`, `saved`, `error:json`, `error:wifi`, `error:auth` |

Both sides request MTU 247. The firmware reassembles writes until `\n`.

## Mobile app

BLE works in the installed Robo app (preview APK) and in local native debug builds.
It does not work in Expo Go.

```bash
pnpm --dir apps/mobile install

# Local native debug build (Metro + USB device)
npx expo prebuild --clean
npx expo run:android

# Standalone preview APK with BLE
npx eas-cli build --profile preview --platform android
```

Set `EXPO_PUBLIC_API_URL` to the backend base (for example
`https://server.robo.amsayed.site/api/v1`). The setup screen derives
`wss://server.robo.amsayed.site` for the device from the same value. A plain `http://`
base becomes `ws://`; the firmware only accepts that when
`CONFIG_ROBO_ALLOW_INSECURE_WS` is enabled.

Android permissions are merged by the `react-native-ble-plx` config plugin:
`BLUETOOTH_SCAN`, `BLUETOOTH_CONNECT`, and location for Android 11 and below. On Android
12+ location is not needed (`neverForLocation`).

The screen is **Devices → Set up Robo**. It asks for the Wi-Fi SSID and password, shows
live status, and navigates to the device list after the Robo reports `ONLINE`.

## Firmware

The firmware is ESP-IDF (not Arduino). It uses **NimBLE**; the old Bluedroid +
`wifi_provisioning` path is removed. `sdkconfig.defaults` selects NimBLE, BLE-only
controller mode, one connection, and a preferred MTU of 247.

```bash
. /opt/esp-idf/export.sh        # or your ESP-IDF install path
idf.py -C firmware set-target esp32
idf.py -C firmware menuconfig   # see note below
idf.py -C firmware build
idf.py -C firmware -p /dev/ttyUSB0 flash monitor
```

Important: `CONFIG_ROBO_SERIAL_TEST_MODE` defaults to `y`. Turn it **off** in menuconfig
(`Robo device firmware → Serial test mode`) for a normal BLE/Wi-Fi build; the setup code
is compiled only outside serial test mode.

If an old `firmware/sdkconfig` exists, delete it or set the NimBLE options in menuconfig
so the new defaults apply.

### Setup mode

Robo advertises `Robo-Setup` when it boots without a stored token, server URL, or Wi-Fi
credentials. To force setup while a token already exists, hold the Study button
(GPIO 32) while powering on. BLE advertising stops and the NimBLE stack is deinitialized
after the first successful `hello`.

A factory reset (Talk + Study for 10 seconds) erases NVS and restarts, so BLE setup is
available again. If the server revokes the device, the WebSocket auth failure clears the
token and restarts into setup mode.

## Manual test checklist

1. **Fresh Robo**
   - Erase NVS / factory reset, power on.
   - Robo shows `Robo-Setup`; the app finds it within 15 s.
   - Enter the correct 2.4 GHz SSID/password.
   - Status advances `wifi_connecting → wifi_ok → ws_ok`; the device list shows `ONLINE`
     and BLE advertising stops after a reboot.
2. **Wrong Wi-Fi password**
   - Use a valid SSID with a wrong password.
   - Status shows `error:wifi`, BLE stays available, and the app shows a clear retry
     message. Retry with the correct password succeeds.
3. **Expired pairing code**
   - Start setup, then wait more than 10 minutes before the Robo writes config (or
     intercept/retry after expiry).
   - `POST /devices/pair` returns an invalid/expired code error; the app shows it and a
     retry creates a fresh code.
4. **BLE out of range mid-write**
   - Walk away while the config is being written.
   - The app reports a lost connection, the Robo clears its partial buffer, and both can
     retry without rebooting.
5. **Re-pair after revoke**
   - Revoke the device in the app.
   - Robo fails `hello` with `DEVICE_REVOKED`, clears the token, restarts into BLE setup.
   - Run setup again and confirm the device returns as `ONLINE`.
7. **Normal reboot**
   - Power-cycle a paired Robo.
   - It does not advertise BLE; it joins Wi-Fi and reconnects `/ws/device` directly.

## Security notes

- The token and Wi-Fi password are never logged by the app or firmware.
- The device token is sent only over TLS to the backend and over the BLE link during
  setup. Pairing codes are single-use and expire after 10 minutes; `/devices/pair` stays
  rate-limited.
- Wi-Fi credentials and the device token live in the `robo` NVS namespace in plaintext.
  **TODO before production:** enable NVS encryption and flash encryption, and consider
  BLE bonding with a passkey.
- BLE is disabled (NimBLE stopped) after the first authenticated WebSocket session.
