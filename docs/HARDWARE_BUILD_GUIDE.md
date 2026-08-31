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
.\ps\build-gba.ps1
```

The scripts require `arduino-cli` on `PATH`. The setup script installs the
pinned ESP32 core and display libraries. The build scripts compile
`firmware/DollOS_P4` for `esp32:esp32:esp32p4` and put artifacts under
`.build`, plus the minimal GBA image under `.build-gba`. The setup script also switches SimpleFTPServer from its upstream FFat
default to the SD_MMC backend used by the onboard card; rerun it after reinstalling
or upgrading that library.

The default build rotates the display and touchscreen 180 degrees for an
upside-down panel mounting. Build the original native orientation when needed:

```powershell
.\ps\build.ps1 -ScreenRotation 0
```

`-ScreenRotation` accepts `0` or `180` so both choices retain the firmware's
1024x600 landscape layout. Pass the same value to both image builds.

The default `-ChipVariant prev3` build uses the safe 360 MHz profile. After
flashing it, run `status`. If and only if `Chip revision` is 3.00 or newer, both
images may be built with `-ChipVariant postv3`, which selects the Arduino
ESP32-P4 400 MHz profile.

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

Read the P4 revision before choosing the clock profile (this resets the chip but
does not erase flash):

```powershell
& "$env:LOCALAPPDATA\Arduino15\packages\esp32\tools\esptool_py\5.3.0\esptool.exe" --chip esp32p4 --port COM12 chip-id
```

Compile and upload both application images by passing the port explicitly:

```powershell
.\ps\flash-dual-images.ps1 -Port COM12 -AcknowledgeLittleFsReset
```

Replace `COM12` with the port shown on the local machine. The script never
guesses a port, which keeps DS-Slave from being overwritten accidentally. It
flashes DOLL-OS plus the shared partition table first, then writes only the
minimal GBA application at the `emulator` partition's `0x650000` offset. The
script reads that range back and requires its SHA-256 to match the built image
before reporting `GBA_FLASH_VERIFIED`.

Adding the emulator slot relocates LittleFS from `0x650000` to `0x950000`.
The first dual-image flash therefore resets internal settings, aliases, saved
Wi-Fi networks, and installed internal apps; the SD card is not reformatted.
Before the first flash, copy anything needed from `/system/conf` and internal
`/apps` to the SD card. The acknowledgement switch is required so this layout
change cannot happen silently. Later dual-image updates keep the same layout.

Once that dual-image layout is already installed, update and verify only the
GBA slot without rebuilding or rewriting DOLL-OS:

```powershell
.\ps\flash-gba-image.ps1 -Port COM12 -ChipVariant prev3 -AsyncAudio 1 -AcknowledgeExistingDualImageLayout
```

This direct update does not touch app0, the partition table, NVS, or LittleFS.
Do not use it before the dual-image table is installed: `0x650000` belongs to a
different region in the older layout.

For confirmed revision-3-or-newer silicon, use:

```powershell
.\ps\flash-dual-images.ps1 -Port COM12 -ChipVariant postv3 -AcknowledgeLittleFsReset
```

## Expected first boot

The screen should show `DOLL-OS // P4 BRING-UP` in the selected orientation,
display/touch status, and UART1
byte counters. Typing on the BLE keyboard should increment RX and appear in the
lower activity panel. Bytes typed in the USB serial monitor are forwarded to
DS-Slave and increment TX.

If the screen remains dark, collect the complete 115200-baud debug log before
changing panel timing. If UART RX stays at zero, first verify crossed TX/RX and
common ground, then check DS-Slave's own USB console.
