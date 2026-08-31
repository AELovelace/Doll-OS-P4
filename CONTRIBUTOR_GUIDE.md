# Contributor guide

Keep hardware-dependent code behind the P4 platform modules. Do not paste
CrowPanel conditionals into portable Doll-OS command or app logic.

For every change:

1. Build the P4 sketch with `ps/build.ps1`.
2. Record hardware validation in `docs/PORTING_STATUS.md`.
3. Keep V1.1 pin assignments in `board_config.h` as the single source of truth.
4. Preserve upstream SPDX/license headers in Elecrow/Espressif-derived files.
5. Never auto-select an upload port when both the CrowPanel and DS-Slave may be attached.
6. Run `ps/setup-toolchain.ps1` after installing or upgrading SimpleFTPServer; its
   upstream ESP32 default is FFat, while this firmware deliberately serves SD_MMC.
7. Keep packages in `apps` tagged with `# @boards crowpanel-p4`, then run
   `ps/sync-bundled-apps.ps1` after changing Adventure, Tetris, Snake, DappChat,
   or Dappstore so the firmware-owned copies stay byte-for-byte current.
8. Use `ps/build.ps1 -ScreenRotation 0` to test native panel orientation; the
   release default is 180 degrees and both orientations must remain 1024x600.
9. Render unavailable hardware telemetry as `--`; never turn sentinel values
   such as `-1` into plausible-looking battery or sensor readings.

Use regular inline comments around hardware assumptions and non-obvious control
flow so handlers can safely adjust the port without reverse-engineering it.
