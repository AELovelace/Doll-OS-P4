# Doll-OS for CrowPanel ESP32-P4

This repository is the hardware port of Doll-OS for the **CrowPanel Advance
ESP32-P4 7.0-inch HMI Display, hardware/software V1.1**. The original FNK0104
repository remains the working reference implementation while this port grows
behind its own platform boundary.

The current image includes:

- the 1024x600 EK79007 display, GT911 initialization, and DS-Slave UART keyboard;
- the local shell, LittleFS commands, aliases/settings, bundled `.dapp` runtime,
  Dapper, and the full editor;
- the ESP-Hosted pin map for the onboard C6;
- saved Wi-Fi provisioning plus `wifi`, `status`, `ip`, and `ping`; and
- a single-client inbound Telnet shell on port 23.

Phases 1-5 are hardware-verified. The Phase 6 network additions compile, but still
need a live C6/Wi-Fi/Telnet test on this V1.1 panel before they are called working.

## UART1 wiring to DS-Slave

Wire the serial signals crossed and share ground:

| CrowPanel V1.1 UART1 | DS-Slave | Purpose |
| --- | --- | --- |
| GPIO47 `TXD1` | GPIO18 `RX` | Doll-OS commands to the slave |
| GPIO48 `RXD1` | GPIO17 `TX` | Keyboard/controller bytes to Doll-OS |
| `GND` | `GND` | Common signal reference |

The CrowPanel UART1 HY2.0 connector is `pin 1 RXD1`, `pin 2 TXD1`, `pin 3
3V3`, `pin 4 GND` in Elecrow's V1.1 schematic. **Do not connect its 3V3 pin to
DS-Slave's 5V/VIN pin.** During bring-up, power DS-Slave from its own USB cable
and connect only RX, TX, and GND. Remove USB power before changing wiring.

## Toolchain

Doll-OS renders its terminal with LovyanGFX sprites (`LGFX_Sprite` in the
FNK0104 `terminal.ino`), so this port drives the panel with LovyanGFX too. That
keeps the port and the code being ported on one graphics API, and LovyanGFX
carries native ESP32-P4 support for every part of this board:

| Component | V1.1 hardware | LovyanGFX driver |
| --- | --- | --- |
| Bus | MIPI-DSI, 2 lanes @ 1000 Mbps | `esp32p4/Bus_DSI` |
| LCD | EK79007AD, 1024x600 | `esp32p4/Panel_EK79007` |
| Touch | GT911 on I2C0 | `touch/Touch_GT911` |
| Backlight | GPIO31 PWM | `Light_PWM` |

`firmware/DollOS_P4/DollPanel.h` assembles those four into a single
`LGFX_Device`, taking every pin and timing from `BoardPins.h`.

Required versions are pinned:

- Arduino-ESP32 3.3.10; and
- LovyanGFX 1.2.25;
- ArduinoJson 7.4.2;
- ESP32Ping 1.6; and
- esp32ARP 0.1.3.

Run `ps/setup-toolchain.ps1` after putting `arduino-cli` on `PATH`, then run
`ps/build.ps1`. Upload is deliberately a separate command documented in
[docs/HARDWARE_BUILD_GUIDE.md](docs/HARDWARE_BUILD_GUIDE.md).

Build with `ps/build.ps1` rather than the Arduino IDE. The IDE defaults for
ESP32-P4 are 4 MB flash with PSRAM disabled; this board is 16 MB with PSRAM,
and the 1024x600 RGB565 framebuffer does not fit without it.

## Repository boundaries

`firmware/DollOS_P4` owns CrowPanel-specific display, touch, power, UART, and
ESP-Hosted bring-up. Portable Doll-OS command/app files remain as diffable sketch
tabs beside those platform seams while the port is active. Audio, SD, outbound
network clients, FTP, Motoko, and Asuka remain later work; their shared call sites
fail explicitly through `Pending.ino` rather than pretending hardware exists.

`BoardPins.h` and `DollPanel.h` retain the pin and timing values from Elecrow's
V1.1 examples.
See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
