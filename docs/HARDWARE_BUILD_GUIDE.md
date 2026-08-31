# CrowPanel P4 V1.1 build and bring-up guide

## Confirm the target

This firmware targets the rear-label/PCB combination:

- CrowPanel Advance ESP32-P4 HMI Display;
- 7.0 inch, 1024x600;
- hardware V1.1; and
- the V1.1 four-bit ESP32-C6 SDIO routing.

Do not flash it onto the 5-inch RGB model or substitute V1.0/V1.2 configuration
files. Those products do not share one complete hardware definition.

## Install and build

Open PowerShell in the repository root:

```powershell
.\ps\setup-toolchain.ps1
.\ps\build.ps1
```

The scripts require `arduino-cli` on `PATH`. The setup script installs the
pinned ESP32 core and display libraries. The build script compiles
`firmware/DollOS_P4` for `esp32:esp32:esp32p4` and puts artifacts under
`.build`. The setup script also switches SimpleFTPServer from its upstream FFat
default to the SD_MMC backend used by the onboard card; rerun it after reinstalling
or upgrading that library.

The default build rotates the display and touchscreen 180 degrees for an
upside-down panel mounting. Build the original native orientation when needed:

```powershell
.\ps\build.ps1 -ScreenRotation 0
```

`-ScreenRotation` accepts `0` or `180` so both choices retain the firmware's
1024x600 landscape layout. The same option can be combined with `-Upload`.

## Wire DS-Slave to UART1

With both boards powered off:

1. CrowPanel GPIO47/TXD1 -> DS-Slave GPIO18/RX.
2. CrowPanel GPIO48/RXD1 <- DS-Slave GPIO17/TX.
3. CrowPanel GND -> DS-Slave GND.
4. Leave the CrowPanel UART1 3V3 pin disconnected.
5. Power DS-Slave independently from USB for the first test.

Both firmwares use 115200 baud, eight data bits, no parity, and one stop bit.

## Upload

List attached boards and identify the CrowPanel port:

```powershell
arduino-cli board list
```

Compile and upload by passing the port explicitly:

```powershell
.\ps\build.ps1 -Port COM12 -Upload
```

Replace `COM12` with the port shown on the local machine. The script never
guesses a port, which keeps DS-Slave from being overwritten accidentally.

## Expected first boot

The screen should show `DOLL-OS // P4 BRING-UP` in the selected orientation,
display/touch status, and UART1
byte counters. Typing on the BLE keyboard should increment RX and appear in the
lower activity panel. Bytes typed in the USB serial monitor are forwarded to
DS-Slave and increment TX.

If the screen remains dark, collect the complete 115200-baud debug log before
changing panel timing. If UART RX stays at zero, first verify crossed TX/RX and
common ground, then check DS-Slave's own USB console.
