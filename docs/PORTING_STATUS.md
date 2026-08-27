# Doll-OS P4 porting status

## Milestone 1: hardware proof-of-life

- [x] CrowPanel Advance 7.0-inch V1.1 board definition recorded.
- [x] EK79007 MIPI-DSI and GT911 driven through LovyanGFX, configured from
      Elecrow's V1.1 pin map and timings.
- [x] Touch LDO initialization isolated in the P4 platform layer; the MIPI
      D-PHY rail is owned by `lgfx::Bus_DSI`.
- [x] UART1 reserved for DS-Slave on GPIO47 TX / GPIO48 RX.
- [x] USB-to-UART diagnostic bridge and on-screen byte counters implemented.
- [x] Compile with Arduino-ESP32 3.3.10 and LovyanGFX 1.2.25.
- [x] Flash and verify panel output on physical hardware.
- [ ] Verify touch coordinates. GT911 initializes, but nothing in the port
      reads it: DS has no touch precedent, so there is no ported code to test it
      with. See PORT-FROM-DS.md's open questions.
- [x] Verify DS-Slave keyboard input. Outbound commands to the slave are
      still unexercised -- nothing sends any yet.

## Milestone 2: port DS

The plan, the phase order, and what each phase is gated on live in
[PORT-FROM-DS.md](PORT-FROM-DS.md). Progress only:

- [x] Phase 1 -- foundation: `BoardPins.h`, `global.h`, `Display.ino` retargeted
      onto LovyanGFX, `Output.ino` with the telnet half stubbed. **Verified on
      hardware.** The first cut drew straight into the DSI framebuffer and
      flickered; it now renders to a back-buffer sprite and pushes only the
      status/terminal/command band that changed.
- [x] Phase 2 -- input and the shell: `LineEdit.ino` extracted from DS's
      `TelnetServer.ino`, `KeyboardSerial.ino` replacing `SlaveUart.cpp`,
      `CommandProcessor.ino` with `help` / `reboot` / `slave` / `uptime` /
      `clear`. **Verified on hardware.**
- [x] Phase 3 -- local commands: `Storage.ino` (LittleFS live, SD inert),
      `Calc.ino` + `tinyexpr`, `Dice.ino`, `SysInfo.ino`, `Alias.ino`,
      `Settings.ino`, `Led.ino` as no-ops. Required adopting DS's
      `partitions.csv` -- the stock 16MB schemes give their data partition
      subtype `fat`, and LittleFS needs one labelled `spiffs`. **Verified on
      hardware.** A current `--warnings all` build succeeds; warnings originate
      in Arduino-ESP32/LovyanGFX headers rather than this sketch.
- [x] Phase 4 -- the `.dapp` runtime: `AppRunner.ino` (4,049 lines),
      `BundledApps.*`, `PadButtons.ino` and `Dapper.ino`, all verbatim. Needed
      `Pending.ino` -- the symbols later phases own -- so no ported file had to
      be edited. **Verified on hardware.** Needed the mid-frame sleeps removed
      from `appRuntimeYield()` and `appCanvasFlip()` narrowed to one band --
      see PORT-FROM-DS.md, "Never sleep mid-frame on this panel".
- [x] Phase 5 -- `edit`: `Edit.ino` verbatim at DS's full PSRAM caps (128 KB
      buffer, 4,000 lines, 64 undo records). Viewport is 72x24 against DS's
      52x21. **Verified on hardware.**
- [ ] Phase 6 -- network, in progress. The V1.1 hosted pin map, saved-network
      manager, inbound Telnet shell, NTP helper, `status`, `ip`, and `ping` are
      ported and compile. Outbound clients, FTP, Motoko, and Asuka remain. The
      completed code is not hardware-verified yet.
- [ ] Phase 7 -- audio, once the codec is known.
- [ ] Phase 8 -- `gb`.

## Later milestones

- [ ] Validate ESP32-C6 Wi-Fi through ESP-Hosted over V1.1 four-bit SDIO. The
      seven-pin map is now implemented from Elecrow's V1.1 material and the
      host/slave version is reported at boot; a live association and Telnet
      session are still required. See PORT-FROM-DS.md, Phase 6.
- [ ] Identify the V1.1 SD wiring (SDMMC or SPI, and which pins).
- [ ] Identify whether V1.1 carries an audio codec, and which.
- [ ] Define and extract the stable common core shared with the FNK0104 build.

No later subsystem should be declared working merely because a dependency
compiles. Each checkbox requires a device-level test on the V1.1 panel.
