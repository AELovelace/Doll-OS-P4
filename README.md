# Doll-OS for CrowPanel ESP32-P4

This repository is the hardware port of Doll-OS for the **CrowPanel Advance
ESP32-P4 7.0-inch HMI Display, hardware/software V1.1**. The original FNK0104
repository remains the working reference implementation while this port grows
behind its own platform boundary.

The first milestone is intentionally narrow:

- initialize the 1024x600 EK79007 MIPI-DSI display;
- initialize GT911 touch and the LVGL render task;
- open the external UART1 connector at 115200 8N1;
- show received DS-Slave bytes and UART counters on screen; and
- bridge the USB debug console to DS-Slave for bring-up commands.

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

The scaffold follows Elecrow's V1.1 Arduino example so that existing Doll-OS
Arduino code can be moved over gradually. Required versions are pinned:

- Arduino-ESP32 3.3.10;
- ESP32_Display_Panel 1.0.4;
- LVGL 8.3.11;
- ESP32_IO_Expander 1.1.1; and
- esp-lib-utils 0.2.3.

Run `ps/setup-toolchain.ps1` after putting `arduino-cli` on `PATH`, then run
`ps/build.ps1`. Upload is deliberately a separate command documented in
[docs/HARDWARE_BUILD_GUIDE.md](docs/HARDWARE_BUILD_GUIDE.md).

## Repository boundaries

`firmware/DollOS_P4` owns CrowPanel-specific display, touch, power, and UART
bring-up. Portable Doll-OS command/app code will move into `src/core` only after
the P4 hardware milestone is proven. Networking through the onboard ESP32-C6,
audio, SD, and the full shell are later milestones; they are not silently
stubbed into this first image.

The Elecrow-derived panel configuration and LVGL port files retain their
upstream license headers. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
