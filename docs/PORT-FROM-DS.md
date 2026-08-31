# Porting DS to the CrowPanel ESP32-P4

DS (`../DS`) is the golden version: DOLL-OS grown out on a Freenove FNK0104
ESP32-S3 display board, 23k lines, with telnet as its primary input and the
DS-Slave BLE-keyboard bridge as its second. This document is the plan for
bringing that to the CrowPanel Advance ESP32-P4 7.0-inch V1.1.

Read `../DS/docs/PORTING.md` first — it documents the M5Cardputer to FNK0104
trip and explains why the seams sit where they do. This port reuses those seams
rather than cutting new ones.

## Status

Milestone 1 and Phases 1-5 are done and hardware-verified: the EK79007 panel,
DS-Slave keyboard, local shell, storage commands, `.dapp` runtime, Dapper, and
editor are running on the V1.1 board. Phase 6 is in progress: the C6 pin map,
saved-network manager, inbound/outbound Telnet, SSH, Motoko, FTP, Asuka, NTP,
`status`, `ip`, and `ping` compile, and FTP now passes live SD/Wi-Fi transfers;
the other network surfaces still need focused live tests. Phase 7's direct-I2S
output has now produced sound on hardware; focused
radio, SD music, synth, volume/mute, and channel tests remain. Phase 8's `gb`
emulator is ported, compiling, and hardware-verified across its live gameplay path.

## The hardware delta that drives everything

| | DS (FNK0104N) | This port (CrowPanel Advance V1.1) |
|---|---|---|
| MCU | ESP32-S3-WROOM-1 N16R8 (Xtensa) | ESP32-P4 (dual RISC-V) |
| Panel | 320x480 ST77922, TFT_eSPI fork | 1024x600 EK79007 MIPI-DSI, LovyanGFX |
| Panel access | SPI/QSPI, sprite pushed per frame | DPI framebuffer in PSRAM |
| Touch | unused | GT911, live |
| Input | telnet (primary) + DS-Slave UART | **DS-Slave UART only** until Wi-Fi exists |
| Wi-Fi | native S3 radio | ESP32-C6 over 4-bit SDIO; ported, live test pending |
| SD | SD_MMC 4-bit | SDMMC 1-bit, GPIO43 CLK / GPIO44 CMD / GPIO39 D0; compile-only |
| Audio | ES8311 codec over I2C | GPIO21 LRCLK / GPIO22 BCLK / GPIO23 data into dual NS4168 amplifiers; GPIO30 active-low enable |
| Flash | 16 MB | 16 MB |
| PSRAM | 8 MB octal | **32 MB** (measured at boot) |

Three consequences dominate the plan:

1. **The radio is a co-processor.** The P4 has no Wi-Fi of its own. ESP-Hosted
   must initialize the onboard C6 before any Arduino `WiFi` surface can work.
   The pin map and first DS network surfaces are now ported; live association is
   still the gate before the remaining clients can be validated.
2. **DS-Slave remains the recovery interface.** It works without the C6, so
   `KeyboardSerial.ino` is the primary local input and the panel is the actual
   screen. The restored Telnet server becomes a second input only after Wi-Fi
   associates successfully.
3. **The panel is four times the pixels, and needs the back buffer anyway.**
   Phase 1 first tried to drop DS's full-screen `frameSprite` on the reasoning
   that the P4's DPI panel already *is* a framebuffer in PSRAM, so a sprite would
   be 1.2 MB of duplication. That was wrong on hardware: the panel scans that
   buffer out continuously, so every intermediate state is visible, and
   `fillRect`-then-draw showed as the screen blinking on every refresh. The
   sprite is back. What replaces DS's dirty-row shadow diff is per-band dirty
   tracking — status, terminal and command bar each push independently, so a
   blinking caret moves 36 rows instead of 600.

## What ports unchanged

Logic-only, with no display or input coupling. These are the bulk of the value,
and they arrive with their output calls already in the right shape because DS
did that work behind `outLine()`:

`CommandProcessor.ino`, `Storage.ino`, `Calc.ino` with `tinyexpr.c/h`,
`Dice.ino`, `Alias.ino`, `Settings.ino`, `SysInfo.ino`, `AppRunner.ino`,
`BundledApps.*`, `Dapper.ino` (minus its HTTPS half), `Led.ino`,
`PadButtons.ino`.

## What has to be rewritten

### `Display.ino` — the one real retarget

841 lines, and the only file where the panel type actually shows through.
TFT_eSPI's `TFT_eSprite` becomes LovyanGFX's `LGFX_Sprite`; DS's own porting
notes call the M5GFX to TFT_eSPI direction "mostly a rename", and LovyanGFX is
the library M5GFX was forked from, so this is that rename run backwards.

What genuinely changes rather than renames:

- **Keep `frameSprite`, replace the shadow diff with per-band dirty flags.**
  Drawing straight into the DSI framebuffer flickers, because the panel is
  scanning it out while you draw (see consequence 3 above). The back buffer
  stays; what goes is `pushDisplayFrame()`'s pixel-comparison shadow, replaced
  by three booleans the drawing code sets itself.
- **Re-derive the layout.** `DISPLAY_STATUS_BAR_HEIGHT` 16 and
  `DISPLAY_COMMAND_BAR_HEIGHT` 20 were sized for 320x480. At 1024x600 the
  terminal area wants a real font and a recount of rows and columns.
- **Deepen the scrollback, but not the rows.** `DISPLAY_HISTORY_MAX_LINES` goes
  200 → 500 because there is 32 MB to hold it. `DISPLAY_HISTORY_ROW_MAX_CHARS`
  stays at DS's 128: the current 9pt face measures about 91 columns at 1024 px,
  still below that cap.

The stream and ANSI half of the file — `displayStream*`, `ansiFilterByte`,
`ansiSgrColor`, `ansiCodeToPixelColor` — is pixel-format-agnostic and ports
untouched.

### `Output.ino` — half of it

`outLine()`, `outClearScreen()` and `echoCommandLine()` each fan out to the
panel and to `telnetClient`. With no radio the socket half compiles to nothing
useful. Keep the function shapes exactly as they are, because every ported call
site depends on them, and stub the telnet half behind the same
`telnetClient.connected()` guard it already uses — so Phase 6 restores it by
deleting a stub rather than by editing call sites. `shellPrompt()` ports as-is.

### `KeyboardSerial.ino` — promoted, and it needs its line editor

Ports nearly verbatim. The DS-Slave protocol, the wiring, and 115200 8N1 are
already identical, and this repo's `SlaveUart.cpp` is a cut-down version of the
same link that Milestone 1 proved. It replaces `SlaveUart.cpp` outright.

The catch: `processLineEditByte()`, `LineEditState` and `LineInputResult` live
in `TelnetServer.ino`, which is otherwise blocked. Extract those three into
their own file so the keyboard path can have them without dragging the server
in.

## Verdict table

| Feature | Status | Gate |
|---|---|---|
| shell, history, dispatch | port now | — |
| storage, `ls` `cd` `cat` `cp` `mv` `rm` | port now | LittleFS verified; SDMMC mount compile-only |
| `calc` `dice` `free` `alias` `settings` | port now | — |
| `.dapp` runtime, bundled apps | port now | — |
| `edit` | port now, full caps | PSRAM is present |
| telnet server | ported, compile-only | live Telnet test |
| `ip`, `ping`, `status`, NTP | ported, compile-only | live command/NTP test |
| outbound `telnet`, `ssh` | ported, compile-only | live remote-session test |
| `motoko` | ported, compile-only | configure broker and test MQTT |
| `ftp` | ported, hardware-verified | complete |
| `asuka` | ported, compile-only | configure raw llama.cpp host and live-test streaming/tools |
| Dapper HTTPS install | ported, unverified | live HTTPS and TLS test |
| `music` `radio` `DappSynth` | ported; direct-I2S sound heard | focused stream, SD playback, synth, volume, and channel tests |
| `gb` (Game Boy) | ported, hardware-verified | complete |
| touch | new surface | no DS precedent — this board has GT911, DS never did |

## Phased plan

Each phase is independently shippable and ends somewhere the thing still boots.

### Phase 1 — foundation

`BoardPins.h` for the P4, `config.h`, and `global.h` trimmed to what compiles
without a radio. Retarget `Display.ino` onto LovyanGFX per above, and bring
`Output.ino` across with the socket half stubbed. `BootUi.cpp` is deleted; the
boot splash and status bar replace it.

**Exit:** the panel shows DS's status bar, scrollback and command bar, driven by
`outLine()`, with nothing typed yet.

### Phase 2 — input and the shell

Extract `processLineEditByte()` into its own file. Port `KeyboardSerial.ino`
over `SlaveUart.cpp`. Port `CommandProcessor.ino` with its history ring and
dispatch table.

**Exit:** type on the BLE keyboard, watch the line edit on the panel, submit it,
get `help`.

### Phase 3 — local commands

`Storage.ino` with LittleFS paths first, `Calc.ino` and `tinyexpr`, `Dice.ino`,
`SysInfo.ino`, `Alias.ino`, `Settings.ino`, `Led.ino`. `Power.ino` preserves
the paired DS-Slave sleep protocol: the slave's `0xF6` control shuts down the
P4 panel, amplifier, and C6 Wi-Fi path before light sleep; the slave's repeated
UART wake beacons wake GPIO48 and restore the preserved session. The P4 port
uses the V1.1 amplifier's active-low enable level and waits the EK79007's
required 120 ms after sleep-out before restoring its backlight.

**Exit:** the `help` list minus everything networked. Paired sleep compiles but
still requires a full sleep/wake cycle on both boards.

### Phase 4 — the `.dapp` runtime

`AppRunner.ino` (4049 lines), `BundledApps.*`, `PadButtons.ino` and
`Dapper.ino`. All four went across verbatim, including Dapper in full rather
than the "local half" this plan first scoped: the Arduino `WiFi`/`WiFiClientSecure`
API compiles and links on the P4 (it is backed by `esp_wifi_remote` for the
onboard C6), so the networked paths build and simply never connect. That is
worth more than a split file — Phase 6 becomes "make the link carry traffic"
rather than "port the other half of Dapper".

The same discovery removed the need to touch `AppRunner.ino` at all.
`telnetClient` is a real object that is never connected, so its fifteen call
sites there resolve and evaluate false on their own. What could not resolve went
into `Pending.ino` (below) rather than into edits.

DS's canvas caps carry over unchanged: `DAPP_CANVAS_MAX_COLS` 120 and
`DAPP_CANVAS_MAX_ROWS` 60 give 8x8 px cells at 1024x600, which the built-in 6x8
face fits. What did change is font selection — DS scales one bitmap font by an
integer `textSize`; LovyanGFX's faces are fixed-size, so `drawDappCanvas()`
picks the largest face whose glyph box fits the cell instead.

**Exit:** `run snake` from a seeded bundled app.

### Phase 5 — `edit`

`Edit.ino` went across verbatim at DS's full caps -- 128 KB buffer, 4,000 lines,
64 undo records -- since this board has four times DS's PSRAM. (For contrast,
the Cardputer port had to cut those to 16 KB / 512 / 16.)

Three things made it verbatim rather than a retarget:

- **The colour names.** Phase 1 had invented `DOLL_*` macros because LovyanGFX
  does not provide TFT_eSPI's. Phase 5 renamed them to `TFT_*` with TFT_eSPI's
  own RGB565 values, so DS files compile with no colour edit -- Edit.ino's
  syntax highlighter alone references six. That is a rename in two files this
  port wrote, against an edit in every DS file that will ever arrive.
- **`pushDisplayFrame()`.** The three-band split is for the shell's fixed
  layout; a full-screen owner like the editor draws its own title/text/hint rows
  and needs all of it moved at once. Added back under DS's name, minus the
  shadow diff.
- **The viewport derives itself.** `editCharW`/`editCols`/`editRows` are
  measured from the font at runtime. The original 12pt P4 face yielded 72x24;
  the current 9pt face yields about 91x27 against DS's 52x21, with no arithmetic
  changed. Only `EDIT_TITLE_H`/`EDIT_HINT_H` were hardcoded
  for a 6x8 face; both scale to 28 to match the shell's status bar.

Two genuine fixes, neither of which DS could have hit:

- `frameSprite.fontHeight()` returns `int32_t`, which is `long int` on this
  RISC-V toolchain, so Arduino's `max()` template could not unify it with an
  `int` literal. TFT_eSPI returned `int16_t`.
- Edit never selects a font, inheriting whatever was last set. Safe on TFT_eSPI,
  whose default never changed; not safe here, where the splash and the `.dapp`
  canvas renderer both switch faces and the editor computes its entire layout
  from the measured glyph width. Now selected explicitly in both the render path
  and the measurement.

**Exit:** `edit /apps/hello.dapp`, `^O`, `^X`, `run hello`.

### Phase 6 — network, after ESP-Hosted

Less blocked than this plan first assumed. What was surveyed in the Arduino core
at 3.3.10:

- **ESP-Hosted is already compiled in.** `CONFIG_ESP_HOSTED_ENABLED=y`, slave
  target `esp32c6`, SDIO slot 1, 4-bit bus, 40 MHz — which is exactly V1.1's
  arrangement. Nothing needs rebuilding or reconfiguring.
- **The pins are set at runtime**, not compile time:
  `hostedSetPins(clk, cmd, d0, d1, d2, d3, rst)` in `esp32-hal-hosted.h`, called
  before Wi-Fi starts.
- **The default pinout is wrong for this board.** The generic `esp32p4` variant
  hardcodes Espressif's ESP32-P4-Function-EV-Board map (CLK 18, CMD 19, D0–D3
  14–17, RST 54). There is an `elecrow_crowpanel_7` variant in the core, but it
  is the older *ESP32-S3* CrowPanel 7 and carries no hosted pins at all. No
  variant describes the CrowPanel Advance P4.
- **The core can update the slave.** It checks the C6's firmware version and
  refuses below 2.12.2; `hostedBeginUpdate()`/`hostedWriteUpdate()`/
  `hostedActivateUpdate()` OTA it from the host.

**The pins are now known**, from Elecrow's own ESPHome config for this exact
board and revision (`example/V1.1/ESPHome/Code/advance-p4-7-inch.yaml`):

| Line | GPIO |
|---|---|
| CLK | 18 |
| CMD | 19 |
| D0 | 17 |
| D1 | 16 |
| D2 | 15 |
| D3 | 14 |
| slave RESET | 32, active high |

Their readme corroborates the data lines independently: V1.1 reversed D0–D3
from IO14/15/16/17 to IO17/16/15/14. CLK and CMD were not remapped, which is why
only the data lines are called out there.

Two differ from what the core would otherwise use, and both matter: the data
lines run the opposite way, and slave reset is GPIO32 rather than the generic
variant's GPIO54. `BoardPins.h` carries them with a `static_assert` checking all
seven against every pin the panel, touch and DS-Slave UART already own.
`Hosted.ino` applies them via `hostedSetPins()` before the first WiFi call — the
core latches the map when the bus first comes up and refuses to change it after,
so ordering is load-bearing.

The first Phase 6 slices are now present: `WiFiManager.ino`, `TelnetServer.ino`,
the NTP helper, `IPTools.ino`, `Ping.ino`, `RemoteSession.ino`,
`TelnetClient.ino`, `Ssh.ino`, `Motoko.ino`, `FtpServer.ino`, `Asuka.ino`, and
`AsukaTools.ino`; setup/loop apply the hosted pins, attempt saved networks, start
the shell server, and service both input sources plus opt-in FTP. They build with
the pinned toolchain; FTP is hardware-verified while the other network surfaces
remain device-unverified.

Restoring the outbound sessions found one gap in the earlier audit: `global.h`
declared the raw `displayStream*` and ANSI-filter seam, and the plan said it had
ported untouched, but `Display.ino` did not contain its implementation. The DS
streaming block is now present with P4 terminal-font selection and terminal-band
dirty tracking. Telnet and SSH use it to mirror remote ANSI output without
redrawing the status and command bands.

All Phase 6 surfaces that exist in the DS golden source are now present. The old
`netwatch` planning row was removed because neither DS nor the older DOLL-OS tree
contains such a command to port. What remains is device validation: Telnet/SSH,
Motoko, Asuka streaming/tools, and Dapper HTTPS. FTP transfers are
hardware-verified.
`Output.ino`'s socket half and every `telnetClient` guard are already active.

The SD gate is now resolved from Elecrow's V1.1 material. Both Arduino and IDF
examples configure the onboard slot as 1-bit SDMMC: GPIO43 CLK, GPIO44 CMD, and
GPIO39 D0, at 10 MHz with internal pull-ups. The V1.1 schematic independently
routes those same three P4 pins through R88/R89/R90 to the slot. `BoardPins.h`
now records the map and checks it against the C6, panel, touch, and DS-Slave
pins; `Storage.ino` mounts it without auto-formatting and maps it into the shell
at `/sd`. It deliberately bypasses Arduino's `SD_MMC.begin()`: the generic
ESP32-P4 variant assumes the Function-EV-Board and toggles GPIO45 as SD power,
but GPIO45 is the CrowPanel's GT911 SDA line. The inserted FAT-card mount and
read/write transfer path are hardware-verified through FTP; empty-slot boot and
card-removal behavior still need focused checks. FTP uses that mounted facade,
stays off until `ftp on`, and requires `ftp.user`/`ftp.pass` in LittleFS rather
than shipping a known login in source.

### Known instability on this board

ESPHome carries an open issue against the Elecrow ESP32-P4 7.0 specifically --
the board rebooting roughly every ten minutes because the SDIO Wi-Fi link stalls
long enough to trip the task watchdog (esphome/esphome#14313). Community reports
also suggest 1-bit SDIO is steadier than 4-bit on this hardware, though the
Arduino core's prebuilt libraries are compiled for 4-bit and changing that is not
a sketch-level option.

Two things about this port's existing state are worth knowing against that: the
task watchdog is already disabled (`Watchdog.ino`), so the specific reboot
symptom should not occur here -- but the underlying stall would still be a stall,
and `reportResetReason()` at boot is what would show the difference. Do not read
"it stopped rebooting" as "it is fixed".

### Phase 7 — audio

The V1.1 audio output is now identified. Elecrow's README assigns GPIO21 LRCLK,
GPIO22 BCLK, GPIO23 data, and GPIO30 amplifier control. The Eagle schematic shows
those I2S signals feeding two fitted NS4168 digital amplifiers through 22-ohm
series resistors. GPIO30 controls their power/shutdown rail active-low. The
schematic also contains ES8311 and ES7210 blocks, but both are marked `_NC` and
are not part of Elecrow's documented output path; this port therefore does not
probe an audio I2C bus or generate MCLK.

`Music.ino`, `Radio.ino`, and `DappSynth.ino` are ported. `src/AudioHardware.*`
owns GPIO30, `src/AudioOut.*` owns the raw PCM handoff, and Radio owns the shared
ESP32-audioI2S decoder/task. The `music` and `radio` commands are live, while
`.dapp` `WAVE`/`WAVESTOP` now report the real I2S startup result through
`$audiook`.

**Exit status:** code complete and compiling. Still requires a physical test of
both speaker channels, volume/mute, radio streaming, `/sd/music` MP3 playback,
player controls, and the three-channel `.dapp` synth.

### Phase 8 — `gb`

Ported from DS after the direct-I2S hardware gate passed. The command owns the
screen, audio output, and DS-Slave input until the ROM exits:

- bare `gb`, `gb fit`, and `gb 1x` open a recursive, case-insensitive picker
  rooted at `/sd/gb`; it retains relative subfolder paths and caps the sorted
  list at 128 entries;
- an explicit `gb /sd/path/game.gb [fit|1x]` bypasses the picker;
- fit mode is a crisp integer 4x image, 640x576, horizontally centered and
  top-aligned. It is produced in a 16-row internal-RAM strip and written directly
  to the live DSI framebuffer, avoiding a second full scaled frame in PSRAM;
- gnuboy's 160x144 source framebuffer prefers internal RAM so its scanline writes
  do not contend with the panel's continuously scanned PSRAM framebuffer;
- the P4 host replaces gnuboy's unaligned `uint16_t*` memory accesses with
  explicit little-endian byte loads/stores;
- DS-Slave `GAME 1/0` provides held D-pad/A/B/Start/Select state plus menu/quit
  events. The settings menu retains live fit/1x, volume, save/load state, resume,
  and quit controls;
- battery SRAM is saved beside each ROM as `.sav`, and manual machine snapshots
  use `.gbs`; and
- the APU uses the Phase 7 `AudioOut` handoff and duplicates mono into both
  fitted NS4168 slots. Audio failure remains non-fatal.

The source is the current DS gnuboy tree, including its negative-WX window
clipping fix. The P4 unaligned-access change is the only emulator-core behavior
change made for this board. The full firmware builds at 2,880,274 bytes of flash
with 62,748 bytes of global RAM.

**Exit status:** code complete, compiling, and hardware-verified with a known-good
ROM. The picker, DS-Slave controller/keyboard, both display modes, sustained
emulation, audio, SRAM/save states, menu resume/quit, and return to the shell pass
the live device run.

### Phase 9 — `gba`

Ported from the Tab5 gpSP work as a deliberately separate application image.
The normal DOLL-OS image contains only the recursive `/sd/gba` picker,
checksummed NVS launch record, OTA partition selection, and recovery path. The
`emulator` ota_1 slot initializes only the CrowPanel DSI panel, 1-bit
SDMMC, DS-Slave UART, direct-I2S output, and the no-JIT P4 gpSP core. Wi-Fi,
FTP, shell history/canvas, Dapper, radio decoding, LittleFS, and the original
Game Boy core never enter the gameplay image.

The flash layout follows the proven Tab5 split: app0 remains 6.25 MiB,
`emulator` is 3 MiB at `0x650000`, LittleFS begins at `0x950000`, and NVS plus
otadata are shared across both images. The UART-only minimal build with the
asynchronous audio sink is 932,048 bytes. A failed or interrupted launch record
returns to app0; a normal quit flushes SRAM, selects app0, and restarts.

That first partition-table transition relocates LittleFS and resets internal
settings/apps, so `flash-dual-images.ps1` requires an explicit acknowledgement
after the handler backs up anything needed to SD. The SD partition and NVS are
not reformatted by this layout change.

The GBA's 240x160 frame is shown at a crisp centered 3x (720x480). PPA performs
the RGB565 scale directly into the 1024x600 DSI framebuffer, with a software
fallback. DS-Slave supplies D-pad/A/B/Start/Select plus menu/quit; its existing
eight-bit gamepad packet has no separate GBA shoulder bits. The emulator has no
touch overlay or alternate input path: L and R remain unavailable until the UART
protocol is extended. Battery SRAM uses `.sav` beside the ROM and manual states
use `.gstate`.

The gpSP core and its sound mixer remain on Arduino's core 1 because they share
live emulator state. `DOLL_GBA_ASYNC_AUDIO=1` instead moves the safe boundary:
after each frame, core 1 drains the mixed samples into scratch storage and
non-blockingly queues a copied PCM packet. A priority-3 task pinned to core 0
applies the captured volume and performs the potentially blocking I2S write.
Two PSRAM-backed packet slots bound ownership and memory use; a full queue drops
that host packet rather than stalling emulation. `[gba worker]` reports the
average sink time, packet count, and drops beside the existing `[gba perf]`
core-1 handoff time. `build-gba.ps1 -AsyncAudio 0` provides the synchronous A/B
fallback; `flash-dual-images.ps1 -GbaAsyncAudio 0` passes it through. These
periodic lines and the immediate `image=gba-audio-smp-v1` banner use the same C
stdout route as the visible gpSP core log instead of Arduino's separate HW-CDC
`Serial` path. The banner also reports the running partition label and address.
`flash-gba-image.ps1` can update only the already-provisioned
`emulator` slot and verifies a SHA-256 readback before declaring success.

Both build scripts default to Arduino's pre-v3 P4 profile at 360 MHz. `status`
reports the silicon revision and live clock. `-ChipVariant postv3` selects the
400 MHz profile, but must be used for both images only on revision-3.00-or-newer
hardware.

**Exit status:** source, the default asynchronous-audio image, and its synchronous
360 MHz A/B fallback compile. ROM compatibility, frame-rate change, zero-drop
audio, PPA orientation, UART-only controls, save/state persistence, crash
recovery, clean return, and the revision-3 400 MHz profile are not yet
hardware-verified on this CrowPanel.

## Never sleep mid-frame on this panel

The rule that came out of Phase 4, and the one thing here that is genuinely
ESP32-P4-and-MIPI-DSI specific rather than a porting detail. DS's own P4 port
(Tab5) hit the identical symptom: intermittent blue flashes across the panel
while a `.dapp` was running.

The panel scans its framebuffer out continuously. Anything that deschedules the
drawing task part-way through building a frame, or that saturates the memory bus
the panel's DMA fetches pixels from, becomes visible. Three things were doing
that, and all three had to go:

1. **`appRuntimeYield()`'s `delay(1)`.** Fires every 256 interpreter steps, so a
   game FLIPping at 30fps descheduled itself several times per frame. Removed.
2. **`esp_task_wdt_reset()` in the same function.** Not a cause, but dead:
   `Watchdog.ino` disables the task WDT at boot, so it was feeding something that
   no longer bites.
3. **`appCanvasFlip()` calling `markDisplayDirty()`.** That marks all three
   bands, so every FLIP cleared and repainted the status bar and command bar
   alongside the canvas — two extra pushes per frame into a live framebuffer.
   Now marks only the terminal band.

What could *not* be removed is the sleep in `appDelay()`, the `WAIT` opcode.
Without it that loop busy-spins for the full wait at 100% CPU and saturates the
same bus, reproducing the artifact by a different route. The distinction is
timing, not principle: `appRuntimeYield()` fires mid-frame where a nap is
visible, `appDelay()` fires between frames where it is not.

Removing the yields starves nothing. `delay()` is a *voluntary* sleep; FreeRTOS
still preempts on the tick for higher-priority tasks and still round-robins
same-priority ones. The abort chord still runs every yield, so a runaway script
stays killable.

## `Pending.ino`

The one file with no counterpart in DS. It supplies the symbols ported code
calls that later phases own — `wifiIsConnected()`, `ntpEnsureClock()`,
`dappSynthSetChannel()`, `readBatteryPercent()` and a dozen more — so that
4,000-line files can be taken across untouched instead of being edited into
divergence for the sake of a handful of functions.

Each entry names the file that replaces it. When that phase lands, the real
implementation arrives with the ported file and the entry is deleted; nothing
else changes. The rule the stubs follow is to fail in the direction that tells
the truth: `$battery` reports -1 rather than a plausible-looking 100, and `WAVE`
reports failure rather than silently playing nothing while a script believes it
worked.

## Risks and open questions

- **Inserted-card SD and FTP behavior are hardware-verified.** The V1.1 wiring is
  implemented as 1-bit SDMMC on GPIO43/44/39, with Elecrow's 10 MHz limit,
  internal pull-ups, and no automatic formatting. Card removal and reboot with
  no card inserted still need focused device tests.
- **No rear RGB LED is known on V1.1.** `Led.ino` is the full DS indicator API
  implemented as no-ops rather than 323 lines of RMT waveform encoding for a pin
  that may not exist. If the board has one, set `REAR_RGB_LED_PIN` and copy
  `../DS/Led.ino` over it -- its own guards make it work unchanged.
- **No battery/ADC divider is known on V1.1**, so `battery` is not in the
  command table. The status bar keeps the slot visible as `BAT:--` rather than
  presenting the stub's `-1` as a real measurement; `VOL` remains live.
- **Direct-I2S output is audible on hardware.** That verifies the basic clock,
  data, and active-low GPIO30 amplifier path. It does not yet prove both channel
  slots independently, the full volume/mute range, radio streaming, SD music,
  or `.dapp` synthesis. Game Boy audio is verified through the Phase 8 run.
- **PSRAM size: answered.** 32 MB, four times DS's 8 MB. Every cap DS reduced
  for memory reasons can be taken at full size or larger, and the 1.2 MB back
  buffer is not worth discussing.
- **Touch has no DS precedent.** GT911 works, and nothing in DS uses a
  touchscreen. Leaving it unused is a legitimate answer; so is an on-screen
  keyboard that would make this port standalone rather than dependent on
  DS-Slave. Not scoped here.
- **Divergence, again.** This becomes the third repo carrying near-identical
  code. DS's own doc raises this and answers "keep the ported files diffable —
  same function names, same ordering". Same answer here, which is why
  `Display.ino` keeps its name and its function list even though its innards
  change the most.
