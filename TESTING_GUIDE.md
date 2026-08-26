# Testing guide

## Build gate

Run `ps/build.ps1`. A warning-free build is preferred; any accepted warning
must be described in `docs/PORTING_STATUS.md`.

## Hardware smoke test

1. Boot with DS-Slave disconnected and confirm the display screen appears.
2. Touch each screen quadrant and confirm there are no crashes or display noise.
3. Power down, connect crossed UART RX/TX plus GND, then power both boards.
4. Type on the paired keyboard and confirm RX counts and visible activity.
5. Type `STATUS` plus Enter in the CrowPanel USB serial monitor and confirm TX counts.
6. Confirm the DS-Slave USB console prints the requested status.
7. Reboot ten times and check for panel corruption, inverted orientation, or boot hangs.

Do not connect the CrowPanel UART1 3V3 pin to DS-Slave 5V/VIN during testing.
