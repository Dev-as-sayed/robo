# Robo Device Quick-Start Card (Draft)

This card is a draft for the first hardware prototype. Firmware and final
button labels are still in progress; update it after the device build is
validated.

## In the box

- Robo device
- USB power cable and adapter
- Quick-start card

## Setup

The current firmware uses ESP-IDF BLE provisioning. In-app setup is descoped
from the mobile v1 release, so use an ESP-IDF provisioning client for Wi-Fi.
The client must also send `token` and `serverUrl` to the `robo-config` endpoint,
or the firmware must be built with `ROBO_DEVICE_TOKEN` for a development unit.

1. Plug in the device. The LED pulses while it boots.
2. Open an ESP-IDF BLE provisioning client and scan for the device's Bluetooth
   service name shown on the screen.
3. Enter the proof-of-possession shown on the screen.
4. Choose a 2.4 GHz Wi-Fi network and enter its password.
5. Wait for the LED to settle. The device connects and authenticates with the
   server using its stored pairing token.
6. Tap the microphone button and say "What can you do?" to test the connection.

## Controls

| Control | Action |
| --- | --- |
| Microphone button (GPIO 0) | Start or stop talking; dismisses an active alarm |
| Study button (GPIO 32) | Start or stop the 25-minute study timer; dismisses an alarm |
| Mute button (GPIO 21) | Stops capture and playback; the LED turns red |
| Talk + Study (hold 10 s) | Factory reset; removes Wi-Fi, token and reminder data |
| Power input | USB, 5 V (micro-USB or USB-C, depending on the board) |

Volume buttons and a dedicated reset button are not populated by default; their
GPIOs are configurable in `menuconfig`. Pin defaults are for a classic ESP32
Dev Module and can be changed under **Robo device configuration**.

## Status lights

| Light | Meaning |
| --- | --- |
| Pulsing blue | Booting or connecting |
| Blue/cyan | Ready or speaking |
| Solid green | Listening |
| Blinking magenta | Thinking |
| Amber | Reminder or study alarm active |
| Blinking blue/green | Bluetooth provisioning |
| Solid red | Muted |
| Blinking red | Offline or error |

## Safety

- Keep the device away from water and heat.
- Use only the supplied power adapter.
- Unplug before cleaning. Do not open the case; there are no user-serviceable
  parts.
- The device is not a toy and is not intended for children under 18 in v1.

## Troubleshooting

- **LED stays red**: check the mute switch and the power cable.
- **Cannot find the device**: move it within 2 m of the provisioning client,
  restart it, and scan again.
- **Wi-Fi setup fails**: use a 2.4 GHz network; captive portals are not
  supported.
- **No sound**: check the mute button, speaker wiring and 5 V supply.
- **Factory reset**: hold Talk and Study together for 10 seconds, then repeat
  setup.
