# Testing guide

## Build gate

Run `ps/sync-bundled-apps.ps1 -Check`, then `ps/build.ps1`. A warning-free
build is preferred; any accepted warning must be described in
`docs/PORTING_STATUS.md`.

Compile both supported display orientations before a release:

```powershell
.\ps\build.ps1
.\ps\build.ps1 -ScreenRotation 0
```

Validate the complete Dapper catalog from the sibling DS checkout with
`node tools/build-dapp-repo.mjs --check`. This checks all 47 CrowPanel packages
against the P4 AppRunner opcode and resource-limit contract.

## DAPP smoke test

1. Run each bundled app: `adventure`, `tetris`, `snake`, `dappchat`, and
   `dappstore`; confirm the canvas fills the widescreen terminal band.
2. Run `dapper refresh`, then install at least one non-bundled package and
   confirm Dapper selects the `crowpanel-p4` artifact.
3. Exercise keyboard navigation, Escape, file save/load, HTTP, and audio apps.
4. Confirm long labels stay inside their panels and no canvas exceeds 120x60.

## Hardware smoke test

1. Boot with DS-Slave disconnected and confirm the display screen appears.
2. Confirm the status bar shows `VOL` and `BAT`; use Ctrl+Up/Down to verify the
   volume value changes immediately. Until battery telemetry is identified, the
   battery value must be `--`, not a fabricated percentage.
3. Touch each screen quadrant and confirm the touch target follows the displayed
   orientation without mirrored or inverted coordinates.
4. Power down, connect crossed UART RX/TX plus GND, then power both boards.
5. Type on the paired keyboard and confirm RX counts and visible activity.
6. Type `STATUS` plus Enter in the CrowPanel USB serial monitor and confirm TX counts.
7. Confirm the DS-Slave USB console prints the requested status.
8. Reboot ten times and check for panel corruption, inverted orientation, or boot hangs.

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
