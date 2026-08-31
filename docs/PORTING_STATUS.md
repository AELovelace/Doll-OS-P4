# Doll-OS P4 porting status

## Milestone 1: hardware proof-of-life

- [x] CrowPanel Advance 7.0-inch V1.1 board definition recorded.
- [x] EK79007 MIPI-DSI and GT911 driven through LovyanGFX, configured from
      Elecrow's V1.1 pin map and timings.
- [x] Touch LDO initialization isolated in the P4 platform layer; the MIPI
      D-PHY rail is owned by `lgfx::Bus_DSI`.
- [x] UART1 reserved for DS-Slave on GPIO47 TX / GPIO48 RX.
- [x] USB-to-UART diagnostic bridge and on-screen byte counters implemented.
- [x] Restore the shell's live `VOL` status indicator and reserve `BAT:--` for
      the V1.1 battery reading until a real ADC or fuel-gauge path is identified.
- [x] Compile with Arduino-ESP32 3.3.10 and LovyanGFX 1.2.25.
- [x] Flash and verify panel output on physical hardware.
- [ ] Default the panel and GT911 transform to 180-degree landscape and retain
      native orientation through `ps/build.ps1 -ScreenRotation 0`. Both builds
      compile; final orientation needs a live-panel check.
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
- [x] Phase 3 -- local commands: `Storage.ino` (LittleFS verified; the later
      V1.1 SDMMC mount now compiles but remains hardware-unverified),
      `Calc.ino` + `tinyexpr`, `Dice.ino`, `SysInfo.ino`, `Alias.ino`,
      `Settings.ino`, `Led.ino` as no-ops. `Power.ino` and the DS-Slave `0xF6`
      control now provide paired light sleep with GPIO48 wake; this path is
      compile-verified and needs a live sleep/wake cycle. Required adopting DS's
      `partitions.csv` -- the stock 16MB schemes give their data partition
      subtype `fat`, and LittleFS needs one labelled `spiffs`. **Verified on
      hardware.** A current `--warnings all` build succeeds; warnings originate
      in Arduino-ESP32 and third-party library sources rather than this sketch.
- [x] Phase 4 -- the `.dapp` runtime: `AppRunner.ino` (4,049 lines),
      `BundledApps.*`, `PadButtons.ino` and `Dapper.ino`, all verbatim. Needed
      `Pending.ino` -- the symbols later phases own -- so no ported file had to
      be edited. **Verified on hardware.** Needed the mid-frame sleeps removed
      from `appRuntimeYield()` and `appCanvasFlip()` narrowed to one band --
      see PORT-FROM-DS.md, "Never sleep mid-frame on this panel".
- [x] Port all 47 published `.dapp` packages to the `crowpanel-p4` board ID,
      using the widescreen layouts shared with the nearly identical Tab5 aspect
      ratio. The shared Dapper compatibility contract now validates the P4
      AppRunner source and publishes a distinct P4 artifact for every app.
- [x] Phase 5 -- `edit`: `Edit.ino` verbatim at DS's full PSRAM caps (128 KB
      buffer, 4,000 lines, 64 undo records). The verified 12pt viewport was
      72x24; the new 9pt face is approximately 91x27 and needs a visual check.
- [ ] Phase 6 -- network code complete; device validation remains outside the
      now hardware-verified FTP path. The V1.1
      hosted pin map, saved-network manager, inbound/outbound Telnet, outbound
      SSH, Motoko, FTP, native Asuka, NTP helper, `status`, `ip`, and `ping` are
      ported and compile. The stale `netwatch` row had no implementation in DS or
      older DOLL-OS and was removed rather than invented.
- [ ] Phase 7 -- audio code complete; basic sound is hardware-verified and
      focused validation remains. Elecrow's V1.1
      documentation and schematic identify GPIO21 LRCLK, GPIO22 BCLK, GPIO23
      data, and active-low GPIO30 control feeding dual NS4168 digital amplifiers.
      `radio`, `music`, and `.dapp` synthesis compile on that direct-I2S path,
      and audible output is confirmed. The schematic's ES8311/ES7210 blocks are
      marked NC and are not initialized. Stream/file/synth, volume/mute, and
      independent channel tests remain.
- [x] Phase 8 -- `gb` code complete and hardware-verified. The current DS
      gnuboy core, recursive `/sd/gb` picker, DS-Slave game mode, SRAM/states,
      shared audio, and a 4x 640x576 internal-strip DSI scaler compile on P4.
- [ ] Phase 9 -- `gba` dual-image port is code- and build-complete. DOLL-OS
      keeps only the recursive `/sd/gba` picker and NVS/OTA handoff; the 3 MiB
      `emulator` partition boots a 932,048-byte minimal gpSP image containing
      only the DSI panel, SDMMC, DS-Slave UART, direct-I2S audio, and the no-JIT
      P4 core. The default image queues copied PCM packets to a core-0 I2S sink;
      both that build and its synchronous A/B fallback compile at 360 MHz. ROM
      execution, performance gain/drop telemetry, PPA orientation, UART
      controls, SRAM/state persistence, clean recovery, and the revision-3
      400 MHz profile still require device validation.

## Later milestones

- [ ] Validate ESP32-C6 Wi-Fi through ESP-Hosted over V1.1 four-bit SDIO. The
      seven-pin map is now implemented from Elecrow's V1.1 material and the
      host/slave version is reported at boot. FTP verifies live association and
      traffic; a Telnet session is still required. See PORT-FROM-DS.md, Phase 6.
- [x] Identify the V1.1 SD wiring: 1-bit SDMMC, GPIO43 CLK, GPIO44 CMD,
      GPIO39 D0. Elecrow's V1.1 example and schematic agree.
- [ ] Validate SD on hardware with a FAT card and with the slot empty at boot.
      The inserted-card mount and transfer path is verified through FTP; empty-slot
      boot behavior remains to be checked.
- [x] Validate FTP login, listing, upload, download, rename, and deletion against
      the V1.1 SD card while the local shell remains responsive.
      Live attempts exposed three faults now fixed in source: the library used its
      FFat default, forced PSRAM placement corrupted NetworkClient ownership, and
      `doStore()` narrowed the queued byte count to `int16_t`, allowing a large upload
      queue to become a huge read after signed wrap. The SD_MMC guard, required
      internal-RAM server allocation, and full-width STOR count now pass live
      transfers on hardware.
- [ ] Validate Asuka against a raw llama.cpp `/v1/chat/completions` endpoint,
      including streamed text and optional web/weather/time tools.
- [x] Identify V1.1 audio output: dual NS4168 direct-I2S amplifiers; no fitted
      output codec is required by Elecrow's documented path.
- [x] Confirm audible direct-I2S output through the onboard amplifier path.
- [ ] Validate both speakers, volume/mute and `.dapp` `WAVE`/`WAVESTOP` on hardware.
- [ ] Verify the status-bar volume changes immediately and the unavailable
      battery reading renders as `BAT:--`, never `BAT:-1%`.
- [ ] Validate internet radio streaming over the hosted C6.
- [ ] Validate recursive `/sd/music` cataloging, MP3 playback and player controls.
- [x] Validate `gb` with a known-good ROM: picker, controller/keyboard holds,
      4x and 1x colour/orientation, emulation speed, audio, SRAM, save states,
      menu resume, and clean return to the shell. Verified on hardware.
- [ ] Define and extract the stable common core shared with the FNK0104 build.

No later subsystem should be declared working merely because a dependency
compiles. Each checkbox requires a device-level test on the V1.1 panel.
