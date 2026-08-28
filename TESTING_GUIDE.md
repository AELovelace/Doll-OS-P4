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

## FTP smoke test

1. Confirm `ls /sd` lists the inserted FAT-formatted card.
2. Configure `ftp.user` and `ftp.pass`, connect Wi-Fi, then run `ftp on`.
3. Connect an FTP client to the displayed address and confirm `/` lists the SD root.
4. Upload a file of at least 64KB and confirm the tablet does not reboot during `STOR`.
5. Download, rename, and delete that file, then create and remove a directory.
6. Confirm the same changes appear under `ls /sd` in the DOLL-OS shell.

`550 / not found` at login means SimpleFTPServer was compiled for its default FFat
backend instead of the mounted SD_MMC card. Run `ps/setup-toolchain.ps1`, rebuild,
and flash the corrected firmware before repeating this test.

The FTP allocation line must end in `internal RAM (required)`. `ps/build.ps1`
also reapplies the checked SimpleFTPServer patch that keeps `STOR` byte counts
full-width; rebuild after any library reinstall before testing a 64KB upload.

Do not connect the CrowPanel UART1 3V3 pin to DS-Slave 5V/VIN during testing.
