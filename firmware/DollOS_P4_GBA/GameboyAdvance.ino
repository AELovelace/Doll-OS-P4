// "gba" app -- the ESP32-P4 gpSP core hosted by Doll-OS.
//
// Bare `gba` opens a recursive /sd/gba picker. While a game is running, the
// DS-Slave UART supplies every button, menu, and quit event. Display scaling is
// integer-only so pixels remain crisp and the expensive DSI work can be skipped
// independently of emulation.

#include "src/GameBoyAdvanceHost.h"
#include "src/AudioOut.h"
#include "src/EmulatorBoot.h"
#include "src/emulator/gpsp/doll_gba_bridge.h"

#include "esp_heap_caps.h"
#include "esp_attr.h"
#include "esp_memory_utils.h"
#include "esp_system.h"
#include "driver/ppa.h"
#include "esp32-hal-cpu.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <lgfx/v1/platforms/esp32p4/Panel_DSI.hpp>
#include <stddef.h>
#include <cstring>
#include <new>

static GameBoyAdvanceHost gbaHost;
static constexpr int GBA_W = GameBoyAdvanceHost::kWidth;
static constexpr int GBA_H = GameBoyAdvanceHost::kHeight;
static constexpr int GBA_MAX_FRAME_SKIP = 5;
static constexpr uint32_t GBA_PANEL_INTERVAL_US = 66000;
static constexpr int GBA_ROM_MENU_MAX = 128;
static const char* GBA_ROM_DIR = "/sd/gba";

static int gbaScale = 3;
static int gbaOutW = GBA_W * 3;
static int gbaOutH = GBA_H * 3;
static int gbaOutX = (DISPLAY_WIDTH - GBA_W * 3) / 2;
static int gbaOutY = (DISPLAY_HEIGHT - GBA_H * 3) / 2;
// Core frame skip and physical panel cadence are independent. Zero renders
// every panel-due emulated frame; the DSI worker remains capped near 15 Hz so
// the recovered CPU budget advances the guest instead of increasing scanout.
static int gbaFrameSkip = 0;
static String gbaRomVfs;
static bool gbaStandaloneMode = false;
static uint32_t gbaLastEmuFps10 = 0;
static uint32_t gbaLastCoreUs = 0;
static uint32_t gbaLastDrawCoreUs = 0;
static uint32_t gbaLastSkipCoreUs = 0;
static uint32_t gbaLastAudioUs = 0;
static uint32_t gbaLastBlitUs = 0;

static bool gbaScheduleBoot(const String& romVfs, int scale, int frameSkip) {
    return doll::emulator::schedule(
        doll::emulator::Kind::GameBoyAdvance, romVfs,
        static_cast<uint8_t>(constrain(scale, 1, 3)),
        static_cast<int8_t>(constrain(frameSkip, -1, GBA_MAX_FRAME_SKIP)),
        static_cast<uint8_t>(radioGetVolume()));
}  // Writes the cross-image launch record into NVS before selecting ota_1.

static bool gbaRestartDeviceTo(const char* partitionLabel) {
    String error;
    if (!doll::emulator::selectPartition(partitionLabel, &error)) {
        Serial.printf("[emulator boot] %s\n", error.c_str());
        return false;
    }
    displayPrepareForRestart();
    Serial.flush();
    delay(50);
    esp_restart();
    return true;
}  // Fences the independently powered panel before changing firmware images.

void gbaInitMinimalDisplay() {
    tft.setTextSize(DISPLAY_TEXT_SIZE);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(TFT_PINK, TFT_BLACK);
    tft.fillScreen(TFT_BLACK);
    tft.drawString("GAME BOY ADVANCE", DISPLAY_WIDTH / 2, DISPLAY_HEIGHT / 2 - 12);
    tft.setTextColor(TFT_CYAN, TFT_BLACK);
    tft.drawString("minimal boot", DISPLAY_WIDTH / 2, DISPLAY_HEIGHT / 2 + 16);
    tft.setTextDatum(TL_DATUM);
    tft.display();
}  // Brings up the panel without allocating the shell's full-screen canvas buffers.

void gbaAbortBootMode(const char* reason) {
    Serial.printf("[gba boot] %s; returning to Doll-OS\n", reason ? reason : "launch failed");
    tft.fillScreen(TFT_BLACK);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(TFT_RED, TFT_BLACK);
    tft.drawString("GBA launch failed", DISPLAY_WIDTH / 2, DISPLAY_HEIGHT / 2 - 12);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.drawString(reason ? reason : "unknown error", DISPLAY_WIDTH / 2,
                   DISPLAY_HEIGHT / 2 + 16);
    tft.setTextDatum(TL_DATUM);
    tft.display();
    doll::emulator::clear();
    delay(1500);
    if (!gbaRestartDeviceTo(doll::emulator::kOsPartitionLabel)) {
        Serial.println("[emulator boot] recovery partition selection failed");
    }
}  // Shows a bounded failure message, disarms game boot, and restores the OS.

// The P4's PPA hardware performs the exact scale+rotate this blit needs as a
// single DMA operation, replacing ~691K CPU stores per presented frame that
// were competing with the emulation core for PSRAM bandwidth. Registration is
// lazy and any driver rejection permanently falls back to the software loop.
static ppa_client_handle_t gbaPpaSrm = nullptr;
static bool gbaPpaUnavailable = false;

static void gbaFreeDisplay() {
    if (gbaPpaSrm) {
        ppa_unregister_client(gbaPpaSrm);
        gbaPpaSrm = nullptr;
    }
    gbaPpaUnavailable = false;
}

static bool gbaSetupDisplay() {
    gbaOutW = GBA_W * gbaScale;
    gbaOutH = GBA_H * gbaScale;
    gbaOutX = (DISPLAY_WIDTH - gbaOutW) / 2;
    gbaOutY = (DISPLAY_HEIGHT - gbaOutH) / 2;
    Serial.printf("[gba] display=%dx direct DSI framebuffer\n", gbaScale);
    return true;
}

static void gbaSetDisplayScale(int scale) {
    if (scale < 1) scale = 1;
    if (scale > 3) scale = 3;
    gbaFreeDisplay();
    gbaScale = scale;
    if (!gbaSetupDisplay()) {
        gbaScale = 1;
        gbaSetupDisplay();
    }
}

static void gbaClearPanel() {
    if (gbaStandaloneMode) tft.fillScreen(TFT_BLACK);
    else frameSprite.fillSprite(TFT_BLACK);
    if (gbaStandaloneMode) tft.display();
    else {
        displayInvalidateShadow();
        pushDisplayFrame();
    }
}  // Clears and presents without touching unallocated shell display state.

static bool gbaBlitFrameWithPpa(const uint16_t* source, uint16_t* panelFrame) {
    if (gbaPpaUnavailable) return false;
    if (!gbaPpaSrm) {
        ppa_client_config_t config = {};
        config.oper_type = PPA_OPERATION_SRM;
        if (ppa_register_client(&config, &gbaPpaSrm) != ESP_OK) {
            gbaPpaUnavailable = true;
            Serial.println("[gba] PPA unavailable -- software blit");
            return false;
        }
    }

    // CrowPanel's physical framebuffer is already 1024x600 landscape, so PPA
    // only scales the native 240x160 frame into its centered rectangle.
    ppa_srm_oper_config_t oper = {};
    oper.in.buffer = const_cast<uint16_t*>(source);
    oper.in.pic_w = GBA_W;
    oper.in.pic_h = GBA_H;
    oper.in.block_w = GBA_W;
    oper.in.block_h = GBA_H;
    oper.in.srm_cm = PPA_SRM_COLOR_MODE_RGB565;
    oper.out.buffer = panelFrame;
    oper.out.buffer_size = static_cast<size_t>(DISPLAY_WIDTH) * DISPLAY_HEIGHT
        * sizeof(uint16_t);
    oper.out.pic_w = DISPLAY_WIDTH;
    oper.out.pic_h = DISPLAY_HEIGHT;
    oper.out.block_offset_x = gbaOutX;
    oper.out.block_offset_y = gbaOutY;
    oper.out.srm_cm = PPA_SRM_COLOR_MODE_RGB565;
#if DOLL_SCREEN_ROTATION == 180
    oper.rotation_angle = PPA_SRM_ROTATION_ANGLE_180;
#else
    oper.rotation_angle = PPA_SRM_ROTATION_ANGLE_0;
#endif
    oper.scale_x = static_cast<float>(gbaScale);
    oper.scale_y = static_cast<float>(gbaScale);
    oper.mode = PPA_TRANS_MODE_BLOCKING;
    const esp_err_t result = ppa_do_scale_rotate_mirror(gbaPpaSrm, &oper);
    if (result != ESP_OK) {
        gbaPpaUnavailable = true;
        Serial.printf("[gba] PPA blit rejected (%d) -- software blit\n",
                      static_cast<int>(result));
        return false;
    }
    return true;
}

static void gbaBlitFrame(const uint16_t* source) {
    if (!source) return;

    // Write directly into the CrowPanel DSI scanout buffer. This avoids a
    // second full-screen sprite and lets PPA perform the 3x RGB565 scale.
    auto* panel = static_cast<lgfx::Panel_DSI*>(tft.getPanel());
    uint16_t* panelFrame = panel
        ? static_cast<uint16_t*>(panel->config_detail().buffer) : nullptr;
    if (!panelFrame) return;

    if (gbaBlitFrameWithPpa(source, panelFrame)) {
        // The PPA wrote physical memory and the driver already synchronized
        // the cache, so the tft.display() writeback pass is unnecessary.
        if (!gbaStandaloneMode) displayInvalidateShadow();
        return;
    }

    static uint16_t scaledRow[GBA_W * 3];
    for (int outputY = 0; outputY < GBA_H; ++outputY) {
        const int sourceY = DOLL_SCREEN_ROTATION == 180
            ? GBA_H - 1 - outputY : outputY;
        uint16_t* out = scaledRow;
        for (int outputX = 0; outputX < GBA_W; ++outputX) {
            const int sourceX = DOLL_SCREEN_ROTATION == 180
                ? GBA_W - 1 - outputX : outputX;
            const uint16_t color = source[sourceY * GBA_W + sourceX];
            for (int duplicate = 0; duplicate < gbaScale; ++duplicate) {
                *out++ = color;
            }
        }
        for (int duplicateY = 0; duplicateY < gbaScale; ++duplicateY) {
            uint16_t* destination = panelFrame +
                static_cast<size_t>(gbaOutY + outputY * gbaScale + duplicateY) *
                    DISPLAY_WIDTH + gbaOutX;
            memcpy(destination, scaledRow,
                   static_cast<size_t>(gbaOutW) * sizeof(uint16_t));
        }
    }
    // display() performs the required cache writeback for just this rectangle.
    tft.display(gbaOutX, gbaOutY, gbaOutW, gbaOutH);
    if (!gbaStandaloneMode) displayInvalidateShadow();
}

static bool gbaIsRomPath(String path) {
    path.toLowerCase();
    return path.endsWith(".gba") || path.endsWith(".agb") || path.endsWith(".bin");
}

static bool gbaIsModeArg(const String& arg) {
    return arg == "1x" || arg == "2x" || arg == "3x";
}

static int gbaModeScale(const String& arg) {
    if (arg == "1x") return 1;
    if (arg == "2x") return 2;
    return 3;
}

static void gbaInsertRomName(String names[], int& count, const String& name, bool& truncated) {
    if (count >= GBA_ROM_MENU_MAX) {
        truncated = true;
        return;
    }
    int insertAt = count;
    while (insertAt > 0 && gbNameLess(name, names[insertAt - 1])) {
        names[insertAt] = names[insertAt - 1];
        --insertAt;
    }
    names[insertAt] = name;
    ++count;
}

static void gbaCollectRomNamesInDir(fs::FS& fs, const String& realDir,
                                    const String& relativeDir, String names[],
                                    int& count, bool& truncated) {
    ledPulseStorageRead(true);
    File dir = fs.open(realDir);
    if (!dir || !dir.isDirectory()) {
        if (dir) dir.close();
        return;
    }

    File entry = dir.openNextFile();
    while (entry) {
        const String name = gbBaseName(entry.name());
        const bool isDir = entry.isDirectory();
        entry.close();
        if (name.length()) {
            if (isDir) {
                gbaCollectRomNamesInDir(fs, gbJoinChildPath(realDir, name),
                                        gbJoinRelativePath(relativeDir, name),
                                        names, count, truncated);
            } else if (gbaIsRomPath(name)) {
                gbaInsertRomName(names, count,
                                 gbJoinRelativePath(relativeDir, name), truncated);
            }
        }
        entry = dir.openNextFile();
    }
    dir.close();
}

static int gbaCollectRomNames(String names[], bool& truncated) {
    truncated = false;
    int count = 0;
    if (!sdCardMounted) return 0;
    RoutedPath path = routePath(GBA_ROM_DIR);
    gbaCollectRomNamesInDir(*path.fs, path.realPath, "", names, count, truncated);
    return count;
}

static void gbaDrawRomMenu(String names[], int count, int selected, bool truncated) {
    const int left = 365;
    const int width = 550;
    const int top = 28;
    const int listTop = 56;
    const int footY = 620;
    const int rowH = 18;
    int visibleRows = min(count, (footY - listTop - 4) / rowH);
    int first = max(0, selected - visibleRows / 2);
    if (first + visibleRows > count) first = max(0, count - visibleRows);

    frameSprite.fillSprite(TFT_BLACK);
    frameSprite.setTextDatum(TL_DATUM);
    frameSprite.setTextColor(TFT_PINK, TFT_BLACK);
    frameSprite.drawString("GAME BOY ADVANCE ROMS", left, top);
    frameSprite.setTextDatum(TR_DATUM);
    frameSprite.setTextColor(TFT_CYAN, TFT_BLACK);
    frameSprite.drawString(String(selected + 1) + "/" + String(count), left + width, top);
    frameSprite.setTextDatum(TL_DATUM);
    frameSprite.drawFastHLine(left, top + 14, width, TFT_PINK);

    for (int row = 0; row < visibleRows; ++row) {
        const int index = first + row;
        const int y = listTop + row * rowH;
        const bool on = index == selected;
        frameSprite.setTextColor(on ? TFT_YELLOW : TFT_WHITE, TFT_BLACK);
        frameSprite.drawString(on ? ">" : " ", left, y);
        frameSprite.drawString(gbFitMenuText(names[index], width - 18), left + 12, y);
    }
    frameSprite.setTextColor(truncated ? TFT_YELLOW : TFT_DARKGREY, TFT_BLACK);
    frameSprite.drawString(truncated ? "showing first 128 ROMs" :
                           "D-pad move/page  A/Start choose  B/Menu cancel", left, footY);
    if (truncated) {
        frameSprite.setTextColor(TFT_DARKGREY, TFT_BLACK);
        frameSprite.drawString("D-pad move/page  A/Start choose  B/Menu cancel", left, footY + 12);
    }
    displayInvalidateShadow();
    pushDisplayFrame();
}

static bool gbaPickRom(String& romLogical) {
    if (!sdCardMounted) {
        outLine("gba: SD not mounted (insert card and reboot)", C_RED);
        return false;
    }
    String* names = new (std::nothrow) String[GBA_ROM_MENU_MAX];
    if (!names) {
        outLine("gba: not enough memory for the ROM picker", C_RED);
        return false;
    }
    bool truncated = false;
    const int count = gbaCollectRomNames(names, truncated);
    if (!count) {
        delete[] names;
        outLine("gba: no .gba/.agb/.bin files found in /sd/gba", C_YELLOW);
        return false;
    }

    outLine("gba: choose a ROM from /sd/gba", C_CYAN);
    drawDisplayFrame();
    slaveLinkSendLine("GAME 1");
    delay(20);

    uint8_t uartButtons = 0;
    uint16_t previous = 0;
    int selected = 0;
    bool redraw = true;
    for (;;) {
        if (redraw) {
            gbaDrawRomMenu(names, count, selected, truncated);
            redraw = false;
        }
        const uint8_t events = gbaPumpUartInput(uartButtons);
        if (events & (GB_EVT_QUIT | GB_EVT_MENU)) {
            delete[] names;
            slaveLinkSendLine("GAME 0");
            outLine("gba: ROM selection cancelled", C_YELLOW);
            return false;
        }
        const uint16_t pressed = static_cast<uint16_t>(uartButtons) & ~previous;
        previous = uartButtons;
        if (!pressed) {
            delay(15);
            continue;
        }
        if (pressed & GameBoyAdvanceHost::kUp) {
            selected = (selected + count - 1) % count;
        } else if (pressed & GameBoyAdvanceHost::kDown) {
            selected = (selected + 1) % count;
        } else if (pressed & GameBoyAdvanceHost::kLeft) {
            selected = max(0, selected - 10);
        } else if (pressed & GameBoyAdvanceHost::kRight) {
            selected = min(count - 1, selected + 10);
        } else if (pressed & GameBoyAdvanceHost::kB) {
            delete[] names;
            slaveLinkSendLine("GAME 0");
            outLine("gba: ROM selection cancelled", C_YELLOW);
            return false;
        } else if (pressed & (GameBoyAdvanceHost::kA | GameBoyAdvanceHost::kStart)) {
            slaveLinkSendLine("GAME 0");
            romLogical = String(GBA_ROM_DIR) + "/" + names[selected];
            delete[] names;
            return true;
        }
        redraw = true;
    }
}

enum GbaMenuItem : uint8_t {
    GBA_MENU_DISPLAY,
    GBA_MENU_FRAME_SKIP,
    GBA_MENU_VOLUME,
    GBA_MENU_SAVE_STATE,
    GBA_MENU_LOAD_STATE,
    GBA_MENU_RESUME,
    GBA_MENU_QUIT,
    GBA_MENU_COUNT,
};

static String gbaStatePath() {
    return gbSiblingPath(gbaRomVfs, ".gstate");
}

static String gbaMenuValue(int item) {
    if (item == GBA_MENU_DISPLAY) return String(gbaScale) + "x";
    if (item == GBA_MENU_FRAME_SKIP) {
        if (gbaFrameSkip < 0) return "Auto";
        return String(gbaFrameSkip) + " (render 1/" +
               String(gbaFrameSkip + 1) + ")";
    }
    if (item == GBA_MENU_VOLUME) {
        return String(radioGetVolume()) + "/" + String(RADIO_VOLUME_MAX);
    }
    return "";
}

static void gbaDrawMenuTo(lgfx::LGFXBase& surface, int selected, const String& note) {
    const int rowH = 22;
    const int width = 460;
    const int left = (DISPLAY_WIDTH - width) / 2;
    const int boxH = GBA_MENU_COUNT * rowH + 106;
    const int top = (DISPLAY_HEIGHT - boxH) / 2;
    surface.fillRect(0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT, TFT_BLACK);
    surface.drawRect(left - 10, top - 10, width + 20, boxH, TFT_PINK);
    surface.setTextDatum(TL_DATUM);
    surface.setTextColor(TFT_PINK, TFT_BLACK);
    surface.drawString("GAME BOY ADVANCE", left, top);
    surface.drawFastHLine(left, top + 14, width, TFT_PINK);

    for (int item = 0; item < GBA_MENU_COUNT; ++item) {
        const int y = top + 26 + item * rowH;
        surface.setTextColor(item == selected ? TFT_YELLOW : TFT_WHITE, TFT_BLACK);
        surface.drawString(item == selected ? ">" : " ", left, y);
        const char* label = "";
        switch (item) {
            case GBA_MENU_DISPLAY: label = "Display"; break;
            case GBA_MENU_FRAME_SKIP: label = "Frame skip"; break;
            case GBA_MENU_VOLUME: label = "Volume"; break;
            case GBA_MENU_SAVE_STATE: label = "Save state"; break;
            case GBA_MENU_LOAD_STATE: label = "Load state"; break;
            case GBA_MENU_RESUME: label = "Resume"; break;
            case GBA_MENU_QUIT: label = "Quit ROM"; break;
        }
        surface.drawString(label, left + 14, y);
        const String value = gbaMenuValue(item);
        if (value.length()) {
            surface.setTextDatum(TR_DATUM);
            surface.setTextColor(TFT_CYAN, TFT_BLACK);
            surface.drawString(value, left + width, y);
            surface.setTextDatum(TL_DATUM);
        }
    }
    const int footY = top + 30 + GBA_MENU_COUNT * rowH;
    doll_gba_perf_stats_t perf = {};
    doll_gba_core_get_perf(&perf);
    surface.setTextColor(TFT_CYAN, TFT_BLACK);
    surface.drawString(
        "Perf " + String(gbaLastEmuFps10 / 10) + "." + String(gbaLastEmuFps10 % 10) +
        " fps  core " + String(gbaLastCoreUs / 1000) + "ms  draw/skip " +
        String(gbaLastDrawCoreUs / 1000) + "/" + String(gbaLastSkipCoreUs / 1000) + "ms",
        left, footY);
    surface.drawString(
        "Audio " + String(gbaLastAudioUs / 1000) + "ms  blit " +
        String(gbaLastBlitUs / 1000) + "ms  PRE " +
        String(perf.thumb_predecode_bytes / 1024) + "K " +
        String(perf.thumb_predecode_hits) + "/" +
        String(perf.thumb_predecode_misses) +
        " V:" + (perf.vram_internal ? "L2" : "P"),
        left, footY + 16);
    surface.drawString(
        "Batch+fast  reset/pc " + String(perf.softreset_count) + "/" +
        String(perf.bad_pc_count),
        left, footY + 32);
    if (note.length()) {
        surface.setTextColor(TFT_GREENYELLOW, TFT_BLACK);
        surface.drawString(note, left, footY + 48);
    }
    surface.setTextColor(TFT_DARKGREY, TFT_BLACK);
    surface.drawString("UART D-pad move/change  A ok  B/Menu back", left, footY + 64);
}  // Draws the in-game menu without depending on a particular framebuffer owner.

static void gbaDrawMenu(int selected, const String& note) {
    if (gbaStandaloneMode) {
        gbaDrawMenuTo(tft, selected, note);
        tft.display();
    } else {
        gbaDrawMenuTo(frameSprite, selected, note);
        displayInvalidateShadow();
        pushDisplayFrame();
    }
}  // Presents through DSI directly in minimal boot and through the shell normally.

static bool gbaRunMenu(uint8_t& uartButtons) {
    int selected = 0;
    String note;
    uint16_t previous = uartButtons;
    bool redraw = true;
    for (;;) {
        if (redraw) {
            gbaDrawMenu(selected, note);
            redraw = false;
        }
        const uint8_t events = gbaPumpUartInput(uartButtons);
        if (events & GB_EVT_QUIT) return true;
        if (events & GB_EVT_MENU) return false;

        const uint16_t pressed = static_cast<uint16_t>(uartButtons) & ~previous;
        previous = uartButtons;
        if (!pressed) {
            delay(15);
            continue;
        }
        redraw = true;
        if (pressed & GameBoyAdvanceHost::kUp) {
            selected = (selected + GBA_MENU_COUNT - 1) % GBA_MENU_COUNT;
            continue;
        }
        if (pressed & GameBoyAdvanceHost::kDown) {
            selected = (selected + 1) % GBA_MENU_COUNT;
            continue;
        }
        if (pressed & GameBoyAdvanceHost::kB) return false;

        const bool left = pressed & GameBoyAdvanceHost::kLeft;
        const bool right = pressed & GameBoyAdvanceHost::kRight;
        const bool ok = pressed & (GameBoyAdvanceHost::kA | GameBoyAdvanceHost::kStart);
        if (!left && !right && !ok) continue;
        switch (selected) {
            case GBA_MENU_DISPLAY: {
                int next = gbaScale;
                if (left) next = next == 1 ? 3 : next - 1;
                else next = next == 3 ? 1 : next + 1;
                gbaSetDisplayScale(next);
                note = String(gbaScale) + "x: " + String(gbaOutW) + "x" + String(gbaOutH);
                break;
            }
            case GBA_MENU_FRAME_SKIP: {
                if (left) {
                    gbaFrameSkip = gbaFrameSkip <= -1 ? GBA_MAX_FRAME_SKIP
                                                      : gbaFrameSkip - 1;
                } else {
                    gbaFrameSkip = gbaFrameSkip >= GBA_MAX_FRAME_SKIP
                                       ? -1 : gbaFrameSkip + 1;
                }
                note = gbaFrameSkip < 0
                    ? "automatic deadline-based skipping"
                    : "render 1 of every " + String(gbaFrameSkip + 1) +
                      " emulated frames; panel remains capped at 66ms";
                break;
            }
            case GBA_MENU_VOLUME:
                if (left) radioAdjustVolume(-1);
                else if (right) radioAdjustVolume(1);
                else if (radioGetVolume() >= RADIO_VOLUME_MAX) radioAdjustVolume(-RADIO_VOLUME_MAX);
                else radioAdjustVolume(1);
                note = "shared with the radio";
                break;
            case GBA_MENU_SAVE_STATE:
                if (ok) {
                    ledPulseStorageRead(true);
                    note = gbaHost.saveState(gbaStatePath().c_str())
                               ? "state saved" : "save failed (card full or read-only?)";
                }
                break;
            case GBA_MENU_LOAD_STATE:
                if (ok) {
                    ledPulseStorageRead(true);
                    note = gbaHost.loadState(gbaStatePath().c_str())
                               ? "state loaded" : "load failed (no state saved yet?)";
                }
                break;
            case GBA_MENU_RESUME:
                if (ok) return false;
                break;
            case GBA_MENU_QUIT:
                if (ok) return true;
                break;
        }
    }
}

static void gbaPrintUsage() {
    outLine("Usage: gba [rom.gba|.agb|.bin] [1x|2x|3x]", C_CYAN);
    outLine("  Bare 'gba' opens the recursive /sd/gba ROM picker.", C_CYAN);
    outLine("  3x is default; display scale can also be changed in-game.", C_CYAN);
    outLine("  UART MENU: display, frame skip, volume, states, quit.", C_CYAN);
    outLine("  States sit next to the ROM as <name>.gstate.", C_CYAN);
    outLine("  Controls arrive only through the DS-Slave UART link.", C_WHITE);
    outLine("  Quit: Ctrl+T, or choose Quit ROM from the menu.", C_WHITE);
}

static void gbaRunBootSession() {
    const String saveVfs = gbSiblingPath(gbaRomVfs, ".sav");
    ledPulseStorageRead(true);
    gbaHost.setFramePresenter(gbaBlitFrame);

    if (!gbaHost.load(gbaRomVfs, saveVfs)) {
        const String status = gbaHost.status();
        gbaHost.stop();
        gbaFreeDisplay();
        gbaAbortBootMode(status.c_str());
        return;
    }
    printf("[gba] pipeline=emu core%ld, DSI/save core0, audio_async=%u, UART input, double-buffered\n",
           static_cast<long>(xPortGetCoreID()),
           DOLL_GBA_ASYNC_AUDIO ? 1U : 0U);
    // Let the core reserve its bounded executable/hot-memory working set first.
    // Scaling now writes directly into the already-allocated DSI framebuffer,
    // so changing display modes does not consume another RAM buffer.
    if (!gbaSetupDisplay()) {
        gbaScale = 1;
        gbaSetupDisplay();
        Serial.println("[gba] low memory, using native 1x");
    }

    bool audioUp = false;
    if (radioReleaseAudio()) audioUp = AudioOut::begin();
    if (!audioUp) Serial.println("[gba] audio unavailable -- running silent");
    Serial.printf("[gba] launching %s at %dx -- UART menu/quit enabled\n",
                  gbaRomVfs.c_str(), gbaScale);

    slaveLinkSendLine("GAME 1");
    delay(20);
    gbaClearPanel();

    uint8_t uartButtons = 0;
    constexpr uint32_t frameUs = 16743;  // 280896 GBA cycles at 16.777216 MHz
    // `nextFrame` is the previous pacing boundary. Each completed guest frame
    // advances it once, so seeding it at now avoids granting two intervals to
    // the first frame while still sleeping whenever that frame finishes early.
    uint32_t nextFrame = micros();
    uint32_t nextBlitUs = micros();
    const uint32_t startedMs = millis();
    uint32_t framesRun = 0;
    uint32_t framesDrawn = 0;
    uint64_t coreTimeUs = 0;
    uint64_t drawCoreTimeUs = 0;
    uint64_t skipCoreTimeUs = 0;
    uint64_t audioTimeUs = 0;
    uint64_t blitTimeUs = 0;
    uint64_t uartTimeUs = 0;
    uint64_t saveTimeUs = 0;
    uint64_t pacingTimeUs = 0;
    uint32_t pacingResyncs = 0;
    uint32_t perfStartedUs = micros();
    uint32_t perfFrames = 0;
    uint32_t perfDraws = 0;
    uint32_t perfSkips = 0;
    uint32_t presentedFramesStart = gbaHost.presentedFrames();
    uint32_t presentationTimeStart = gbaHost.presentationTimeUs();
    uint32_t audioSinkTimeStart = gbaHost.audioSinkTimeUs();
    uint32_t audioPacketsStart = gbaHost.audioPackets();
    uint32_t audioDropsStart = gbaHost.audioDrops();
    doll_gba_perf_stats_t modeStart = {};
    doll_gba_core_get_perf(&modeStart);
    int skipped = GBA_MAX_FRAME_SKIP;
    gbaLastEmuFps10 = 0;
    gbaLastCoreUs = 0;
    gbaLastDrawCoreUs = 0;
    gbaLastSkipCoreUs = 0;
    gbaLastAudioUs = 0;
    gbaLastBlitUs = 0;
    const auto resetPerfWindow = [&]() {
        coreTimeUs = 0;
        drawCoreTimeUs = 0;
        skipCoreTimeUs = 0;
        audioTimeUs = 0;
        blitTimeUs = 0;
        uartTimeUs = 0;
        saveTimeUs = 0;
        pacingTimeUs = 0;
        pacingResyncs = 0;
        perfFrames = 0;
        perfDraws = 0;
        perfSkips = 0;
        presentedFramesStart = gbaHost.presentedFrames();
        presentationTimeStart = gbaHost.presentationTimeUs();
        audioSinkTimeStart = gbaHost.audioSinkTimeUs();
        audioPacketsStart = gbaHost.audioPackets();
        audioDropsStart = gbaHost.audioDrops();
        perfStartedUs = micros();
        doll_gba_core_get_perf(&modeStart);
    };

    for (;;) {
        const uint32_t uartStartedUs = micros();
        const uint8_t events = gbaPumpUartInput(uartButtons);
        uartTimeUs += static_cast<uint32_t>(micros() - uartStartedUs);
        if (events & GB_EVT_QUIT) break;
        if (events & GB_EVT_MENU) {
            gbaHost.waitForPresentIdle();
            if (gbaRunMenu(uartButtons)) break;
            gbaClearPanel();
            // Resume from a fresh pacing boundary; the completed frame below
            // advances it by exactly one native GBA interval before sleeping.
            nextFrame = micros();
            nextBlitUs = micros();
            skipped = gbaFrameSkip < 0 ? GBA_MAX_FRAME_SKIP : gbaFrameSkip;
            resetPerfWindow();
        }

        const bool late = static_cast<int32_t>(micros() - nextFrame) > 0;
        const uint32_t nowUs = micros();
        const bool panelDue = static_cast<int32_t>(nowUs - nextBlitUs) >= 0;
        const bool wantsDraw = gbaFrameSkip < 0
            ? (panelDue && (!late || skipped >= GBA_MAX_FRAME_SKIP))
            : (panelDue && skipped >= gbaFrameSkip);
        const bool draw = wantsDraw && gbaHost.presentationReady();
        gbaHost.setButtons(uartButtons);
        gbaHost.runFrame(draw);
        const uint32_t coreUs = gbaHost.lastCoreTimeUs();
        coreTimeUs += coreUs;
        audioTimeUs += gbaHost.lastAudioTimeUs();
        ++perfFrames;
        if (draw) {
            drawCoreTimeUs += coreUs;
            if (gbaHost.queueFrameForPresent()) {
                ++framesDrawn;
                ++perfDraws;
                skipped = 0;
                nextBlitUs += GBA_PANEL_INTERVAL_US;
                if (static_cast<int32_t>(micros() - nextBlitUs) >=
                    static_cast<int32_t>(GBA_PANEL_INTERVAL_US)) {
                    nextBlitUs = micros() + GBA_PANEL_INTERVAL_US;
                }
            } else {
                ++perfSkips;
                ++skipped;
            }
        } else {
            skipCoreTimeUs += coreUs;
            ++perfSkips;
            ++skipped;
        }
        const uint32_t saveStartedUs = micros();
        gbaHost.tickSave();
        saveTimeUs += static_cast<uint32_t>(micros() - saveStartedUs);
        ++framesRun;

        // Idle reports are deliberately sparse so a copied terminal buffer can
        // reach the title screen. A/Start capture raises them to six per second.
        const uint32_t perfTargetFrames = doll_gba_core_debug_capture_active()
            ? 10U : 300U;
        if (perfFrames >= perfTargetFrames) {
            const uint32_t elapsedUs = micros() - perfStartedUs;
            const uint32_t completedPresentations =
                gbaHost.presentedFrames() - presentedFramesStart;
            blitTimeUs = gbaHost.presentationTimeUs() - presentationTimeStart;
            const uint32_t emuFps10 = elapsedUs
                ? static_cast<uint32_t>(static_cast<uint64_t>(perfFrames) * 10000000ULL / elapsedUs) : 0;
            const uint32_t drawFps10 = elapsedUs
                ? static_cast<uint32_t>(static_cast<uint64_t>(completedPresentations) * 10000000ULL / elapsedUs) : 0;
            gbaLastEmuFps10 = emuFps10;
            gbaLastCoreUs = static_cast<uint32_t>(coreTimeUs / perfFrames);
            gbaLastDrawCoreUs = perfDraws ? static_cast<uint32_t>(drawCoreTimeUs / perfDraws) : 0;
            gbaLastSkipCoreUs = perfSkips ? static_cast<uint32_t>(skipCoreTimeUs / perfSkips) : 0;
            gbaLastAudioUs = static_cast<uint32_t>(audioTimeUs / perfFrames);
            gbaLastBlitUs = completedPresentations
                ? static_cast<uint32_t>(blitTimeUs / completedPresentations) : 0;
            doll_gba_perf_stats_t coreStats = {};
            doll_gba_core_get_perf(&coreStats);
            const uint32_t armUpdates = coreStats.arm_updates - modeStart.arm_updates;
            const uint32_t thumbUpdates = coreStats.thumb_updates - modeStart.thumb_updates;
            const uint32_t haltUpdates = coreStats.halt_updates - modeStart.halt_updates;
            const uint32_t jitHits = coreStats.jit_hits - modeStart.jit_hits;
            const uint32_t jitMisses = coreStats.jit_misses - modeStart.jit_misses;
            const uint32_t jitAttempts = coreStats.jit_attempts - modeStart.jit_attempts;
            const uint32_t jitCompiles = coreStats.jit_compiles - modeStart.jit_compiles;
            const uint32_t jitOps = coreStats.jit_ops - modeStart.jit_ops;
            // Per-window compiles fall to zero once the arena is full, so the
            // cumulative count and the arena bytes it produced are what make
            // average block size comparable between builds.
            const uint32_t jitChains = coreStats.jit_chain_runs -
                modeStart.jit_chain_runs;
            // Ops and blocks retired per interpreter round trip. Before block
            // chaining both were fixed at one block's worth.
            const uint32_t jitChainOps = jitChains ? jitOps / jitChains : 0;
            const uint32_t jitChainBlocks = jitChains ? jitHits / jitChains : 0;
            const uint32_t jitCompilesTotal = coreStats.jit_compiles;
            const uint32_t jitBytesPerBlock = jitCompilesTotal
                ? coreStats.jit_used_bytes / jitCompilesTotal : 0;
            const uint32_t jitProbes = coreStats.jit_adapt_probes -
                modeStart.jit_adapt_probes;
            const uint32_t jitReuses = coreStats.jit_reuses - modeStart.jit_reuses;
            const uint32_t jitWaits = coreStats.jit_hot_waits - modeStart.jit_hot_waits;
            const uint32_t jitRejects = coreStats.jit_reject_hits -
                modeStart.jit_reject_hits;
            const uint32_t jitGuards = coreStats.jit_guard_trips -
                modeStart.jit_guard_trips;
            const uint32_t jitWordSpecialized = coreStats.jit_word_specialized -
                modeStart.jit_word_specialized;
            const uint32_t jitWordStoreSpecialized =
                coreStats.jit_word_store_specialized -
                modeStart.jit_word_store_specialized;
            const uint32_t jitByteStoreSpecialized =
                coreStats.jit_byte_store_specialized -
                modeStart.jit_byte_store_specialized;
            const uint32_t jitRegionGuardBails = coreStats.jit_region_guard_bails -
                modeStart.jit_region_guard_bails;
            const uint32_t fastHits = coreStats.thumb_fast_hits - modeStart.thumb_fast_hits;
            const uint32_t fastMisses = coreStats.thumb_fast_misses - modeStart.thumb_fast_misses;
            const uint32_t predecodeRequests = coreStats.thumb_predecode_requests -
                modeStart.thumb_predecode_requests;
            const uint32_t predecodeQueueDrops = coreStats.thumb_predecode_queue_drops -
                modeStart.thumb_predecode_queue_drops;
            const uint32_t predecodeSetDrops = coreStats.thumb_predecode_set_drops -
                modeStart.thumb_predecode_set_drops;
            const uint32_t predecodeDuplicates = coreStats.thumb_predecode_duplicates -
                modeStart.thumb_predecode_duplicates;
            const uint32_t predecodeEvictions = coreStats.thumb_predecode_evictions -
                modeStart.thumb_predecode_evictions;
            const uint32_t predecodeCompletionStalls =
                coreStats.thumb_predecode_completion_stalls -
                modeStart.thumb_predecode_completion_stalls;
            const uint32_t predecodeProbeDepth1 =
                coreStats.thumb_predecode_probe_depth_1 -
                modeStart.thumb_predecode_probe_depth_1;
            const uint32_t predecodeProbeDepth2 =
                coreStats.thumb_predecode_probe_depth_2 -
                modeStart.thumb_predecode_probe_depth_2;
            const uint32_t predecodeProbeDepth3 =
                coreStats.thumb_predecode_probe_depth_3 -
                modeStart.thumb_predecode_probe_depth_3;
            const uint32_t predecodeProbeDepth4 =
                coreStats.thumb_predecode_probe_depth_4 -
                modeStart.thumb_predecode_probe_depth_4;
            const uint32_t predecodeProbeFullMisses =
                coreStats.thumb_predecode_probe_full_misses -
                modeStart.thumb_predecode_probe_full_misses;
            const uint32_t romPageLoads = coreStats.rom_page_loads - modeStart.rom_page_loads;
            const uint32_t romPagePrefetches = coreStats.rom_page_prefetches -
                modeStart.rom_page_prefetches;
            // Blitting runs concurrently on core 0, so it is reported but must
            // not be subtracted from the core-1 foreground accounting.
            const uint64_t accountedTimeUs = coreTimeUs + audioTimeUs +
                uartTimeUs + saveTimeUs + pacingTimeUs;
            const uint64_t otherTimeUs = elapsedUs > accountedTimeUs
                ? static_cast<uint64_t>(elapsedUs) - accountedTimeUs : 0;
            const uint32_t audioSinkTimeUs = gbaHost.audioSinkTimeUs() -
                audioSinkTimeStart;
            const uint32_t audioPackets = gbaHost.audioPackets() -
                audioPacketsStart;
            const uint32_t audioDrops = gbaHost.audioDrops() - audioDropsStart;
            printf("[gba worker] audio_async=%u sink=%luus packets=%lu drops=%lu\n",
                   DOLL_GBA_ASYNC_AUDIO ? 1U : 0U,
                   static_cast<unsigned long>(audioPackets
                       ? audioSinkTimeUs / audioPackets : 0),
                   static_cast<unsigned long>(audioPackets),
                   static_cast<unsigned long>(audioDrops));
#if DOLL_GBA_VERBOSE_DIAGNOSTICS
            printf("[gba perf] mode=%dx skip=%d emu=%lu.%lu drawn=%lu.%lu core=%lluus drawcore=%lluus skipcore=%lluus audio=%lluus blit=%lluus arm/thumb/halt=%lu/%lu/%lu pc=%08lx cpsr=%08lx jit=%lu/%luK hit/miss/try=%lu/%lu/%lu ops=%lu build=%lu full=%lu reuse=%lu wait/reject/probe=%lu/%lu/%lu break=%02lx:%lu spec=%lu/%lu/%lu batch=%lu/%lu fast=%lu/%lu predrop=q/set/dup:%lu/%lu/%lu prechurn=evict/stall:%lu/%lu preprobe=1/2/3/4/m:%lu/%lu/%lu/%lu/%lu preocc=now/cap/high:%lu/%lu/%lu vram=%s rom=%lu+%lu pace_resync=%lu cpu=%luMHz\n",
                          gbaScale,
                          gbaFrameSkip,
                          static_cast<unsigned long>(emuFps10 / 10),
                          static_cast<unsigned long>(emuFps10 % 10),
                          static_cast<unsigned long>(drawFps10 / 10),
                          static_cast<unsigned long>(drawFps10 % 10),
                           coreTimeUs / perfFrames,
                           perfDraws ? drawCoreTimeUs / perfDraws : 0,
                           perfSkips ? skipCoreTimeUs / perfSkips : 0,
                           audioTimeUs / perfFrames,
                           completedPresentations ? blitTimeUs / completedPresentations : 0,
                           static_cast<unsigned long>(armUpdates),
                           static_cast<unsigned long>(thumbUpdates),
                           static_cast<unsigned long>(haltUpdates),
                           static_cast<unsigned long>(coreStats.last_pc),
                           static_cast<unsigned long>(coreStats.last_cpsr),
                           static_cast<unsigned long>(coreStats.jit_used_bytes / 1024),
                           static_cast<unsigned long>(coreStats.jit_bytes / 1024),
                           static_cast<unsigned long>(jitHits),
                           static_cast<unsigned long>(jitMisses),
                           static_cast<unsigned long>(jitAttempts),
                           static_cast<unsigned long>(jitOps),
                           static_cast<unsigned long>(jitCompiles),
                           static_cast<unsigned long>(coreStats.jit_arena_full),
                           static_cast<unsigned long>(coreStats.jit_reuses),
                           static_cast<unsigned long>(coreStats.jit_hot_waits),
                           static_cast<unsigned long>(coreStats.jit_reject_hits),
                           static_cast<unsigned long>(coreStats.jit_adapt_probes),
                           static_cast<unsigned long>(coreStats.jit_top_break),
                           static_cast<unsigned long>(coreStats.jit_top_break_count),
                           static_cast<unsigned long>(jitWordSpecialized),
                           static_cast<unsigned long>(jitWordStoreSpecialized),
                           static_cast<unsigned long>(jitRegionGuardBails),
                           static_cast<unsigned long>(coreStats.thumb_batch_ops - modeStart.thumb_batch_ops),
                           static_cast<unsigned long>(coreStats.thumb_batch_runs - modeStart.thumb_batch_runs),
                           static_cast<unsigned long>(fastHits),
                           static_cast<unsigned long>(fastMisses),
                           static_cast<unsigned long>(predecodeQueueDrops),
                           static_cast<unsigned long>(predecodeSetDrops),
                           static_cast<unsigned long>(predecodeDuplicates),
                           static_cast<unsigned long>(predecodeEvictions),
                           static_cast<unsigned long>(predecodeCompletionStalls),
                           static_cast<unsigned long>(predecodeProbeDepth1),
                           static_cast<unsigned long>(predecodeProbeDepth2),
                           static_cast<unsigned long>(predecodeProbeDepth3),
                           static_cast<unsigned long>(predecodeProbeDepth4),
                           static_cast<unsigned long>(predecodeProbeFullMisses),
                           static_cast<unsigned long>(coreStats.thumb_predecode_resident),
                           static_cast<unsigned long>(coreStats.thumb_predecode_capacity),
                           static_cast<unsigned long>(coreStats.thumb_predecode_highwater),
                           coreStats.vram_internal ? "L2" : "PSRAM",
                           static_cast<unsigned long>(romPageLoads),
                           static_cast<unsigned long>(romPagePrefetches),
                           static_cast<unsigned long>(pacingResyncs),
                           static_cast<unsigned long>(getCpuFrequencyMhz()));
            printf("[gba jitdbg] engine=%lu reset=%lu badpc=%lu guard=%lu last=%08lx->%08lx ret=%08lx sig=%08lx\n",
                          static_cast<unsigned long>(coreStats.cpu_mode),
                          static_cast<unsigned long>(coreStats.softreset_count),
                          static_cast<unsigned long>(coreStats.bad_pc_count),
                          static_cast<unsigned long>(coreStats.jit_guard_trips),
                          static_cast<unsigned long>(coreStats.jit_last_pc),
                          static_cast<unsigned long>(coreStats.jit_last_end_pc),
                          static_cast<unsigned long>(coreStats.jit_last_ret),
                          static_cast<unsigned long>(coreStats.jit_last_signature));
            // A guest restart that never issues SWI SoftReset leaves reset=0, so
            // these name the BIOS path it took instead and the branch that got
            // it there. biosinit rising without vector rising means the reboot
            // came through the BIOS init loop rather than a null-pointer branch.
            printf("[gba reset] biosinit=%lu vector=%lu entry=%lu from=%08lx lr=%08lx sp=%08lx\n",
                          static_cast<unsigned long>(coreStats.bios_init_loops),
                          static_cast<unsigned long>(coreStats.guest_reset_trips),
                          static_cast<unsigned long>(coreStats.guest_entry_trips),
                          static_cast<unsigned long>(coreStats.guest_reset_prev_pc),
                          static_cast<unsigned long>(coreStats.guest_reset_lr),
                          static_cast<unsigned long>(coreStats.guest_reset_sp));
            // on=SOUNDCNT_X master enable. avail/max are samples sitting in the
            // core's ring; req/ret are what the host asked for versus got. Zero
            // avail means the emulated sound engine is not filling the ring at
            // all, which is a different bug from ret lagging req downstream.
            // The sink side. pushed climbing while the speaker stays silent puts
            // the fault at the codec/amp rather than anywhere in software; pushed
            // flat means onSamples is bailing before i2s_channel_write.
            uint32_t aoPushed = 0, aoDropped = 0, aoUnderruns = 0;
            AudioOut::stats(aoPushed, aoDropped, aoUnderruns);
            printf("[gba i2s] ready=%d pushed=%lu dropped=%lu underruns=%lu vol=%d\n",
                          AudioOut::available() ? 1 : 0,
                          static_cast<unsigned long>(aoPushed),
                          static_cast<unsigned long>(aoDropped),
                          static_cast<unsigned long>(aoUnderruns),
                          radioGetVolume());
            // nz/peak say whether the ring holds real audio or just silence:
            // healthy req/ret with nz=0 means the mixer never wrote anything,
            // which points at DirectSound FIFO rather than the submit path.
            printf("[gba audio] nz=%lu peak=%lu under=%lu\n",
                          static_cast<unsigned long>(coreStats.sound_nonzero_samples),
                          static_cast<unsigned long>(coreStats.sound_peak_sample),
                          static_cast<unsigned long>(coreStats.sound_underrun_samples));
            printf("[gba audio] on=%lu calls=%lu req=%lu ret=%lu avail=%lu max=%lu drops=%lu\n",
                          static_cast<unsigned long>(coreStats.sound_on),
                          static_cast<unsigned long>(coreStats.sound_read_calls),
                          static_cast<unsigned long>(coreStats.sound_samples_requested),
                          static_cast<unsigned long>(coreStats.sound_samples_returned),
                          static_cast<unsigned long>(coreStats.sound_last_available),
                          static_cast<unsigned long>(coreStats.sound_max_available),
                          static_cast<unsigned long>(coreStats.sound_drop_events));
            // Register and channel state separates a muted GBA mixer from an
            // enabled DirectSound channel whose DMA FIFO is starving.
            printf("[gba mixer] cnt=%04lx/%04lx/%04lx gbc=%lx ds=%lx vol=%03lx depth=%02lx/%02lx timer=%04lx dma=%04lx fifo=%lu/%lu\n",
                          static_cast<unsigned long>(coreStats.sound_cnt_l),
                          static_cast<unsigned long>(coreStats.sound_cnt_h),
                          static_cast<unsigned long>(coreStats.sound_cnt_x),
                          static_cast<unsigned long>(coreStats.sound_gbc_active),
                          static_cast<unsigned long>(coreStats.sound_direct_status),
                          static_cast<unsigned long>(coreStats.sound_gbc_volume),
                          static_cast<unsigned long>(coreStats.sound_direct_fifo & 0xFFU),
                          static_cast<unsigned long>((coreStats.sound_direct_fifo >> 8U) & 0xFFU),
                          static_cast<unsigned long>(coreStats.sound_timer_state),
                          static_cast<unsigned long>(coreStats.sound_dma_state),
                          static_cast<unsigned long>(coreStats.sound_fifo_empty_reads),
                          static_cast<unsigned long>(coreStats.sound_fifo_short_reads));
            // Compare the producer cursors with the host read cursor, and show
            // whether each live DirectSound FIFO actually contains PCM data.
            printf("[gba mixbuf] idx=%lu/%lu/%lu/%lu ticks=%lu/%lu data=%lu:%lu/%lu:%lu\n",
                          static_cast<unsigned long>(coreStats.sound_buffer_base),
                          static_cast<unsigned long>(coreStats.sound_gbc_buffer_index),
                          static_cast<unsigned long>(coreStats.sound_direct_buffer_a),
                          static_cast<unsigned long>(coreStats.sound_direct_buffer_b),
                          static_cast<unsigned long>(coreStats.sound_timer_calls_a),
                          static_cast<unsigned long>(coreStats.sound_timer_calls_b),
                          static_cast<unsigned long>(coreStats.sound_fifo_nonzero_a),
                          static_cast<unsigned long>(coreStats.sound_fifo_peak_a),
                          static_cast<unsigned long>(coreStats.sound_fifo_nonzero_b),
                          static_cast<unsigned long>(coreStats.sound_fifo_peak_b));
            // Cumulative flow counters cannot alias to one recurring ring phase:
            // `queued` proves DMA supplied bytes, while `played` proves timer
            // consumption encountered actual PCM rather than zero-filled data.
            printf("[gba mixflow] queued=%lu:%lu/%lu:%lu played=%lu:%lu/%lu:%lu\n",
                          static_cast<unsigned long>(coreStats.sound_fifo_words_a),
                          static_cast<unsigned long>(coreStats.sound_fifo_nonzero_bytes_a),
                          static_cast<unsigned long>(coreStats.sound_fifo_words_b),
                          static_cast<unsigned long>(coreStats.sound_fifo_nonzero_bytes_b),
                          static_cast<unsigned long>(coreStats.sound_timer_nonzero_a),
                          static_cast<unsigned long>(coreStats.sound_timer_peak_a),
                          static_cast<unsigned long>(coreStats.sound_timer_nonzero_b),
                          static_cast<unsigned long>(coreStats.sound_timer_peak_b));
#else
            const uint64_t updateCycles = coreStats.host_update_cycles -
                modeStart.host_update_cycles;
            const uint64_t videoCycles = coreStats.host_video_cycles -
                modeStart.host_video_cycles;
            const uint64_t soundCycles = coreStats.host_sound_cycles -
                modeStart.host_sound_cycles;
            const uint64_t cyclesPerUs = getCpuFrequencyMhz();
            const uint64_t updateUs = cyclesPerUs ? updateCycles / cyclesPerUs : 0;
            const uint64_t videoUs = cyclesPerUs ? videoCycles / cyclesPerUs : 0;
            const uint64_t soundUs = cyclesPerUs ? soundCycles / cyclesPerUs : 0;
            const uint64_t nestedUpdateUs = videoUs + soundUs;
            const uint64_t eventUs = updateUs > nestedUpdateUs
                ? updateUs - nestedUpdateUs : 0;
            const uint64_t avgEventUs = perfFrames ? eventUs / perfFrames : 0;
            const uint64_t avgCpuUs = perfFrames && coreTimeUs > updateUs
                ? (coreTimeUs - updateUs) / perfFrames : 0;
            printf("[gba perf] scale=%dx skip=%d emu=%lu.%lu drawn=%lu.%lu core=%lluus drawcore=%lluus skipcore=%lluus corepart=cpu/event/video/sound:%llu/%llu/%llu/%lluus audio=%lluus blit=%lluus front=uart/save/pace/other:%llu/%llu/%llu/%lluus cpumode=%lu upd=arm/thumb/halt:%lu/%lu/%lu fast=%lu/%lu jit=%lu/%luK hit/miss=%lu/%lu ops=%lu jitwork=try/build/probe/reuse/wait/reject/guard:%lu/%lu/%lu/%lu/%lu/%lu/%lu jitshape=short/top/count:%lu/%02lx/%lu jitsize=blocks/bytes:%lu/%lu jitchain=runs/ops/blk:%lu/%lu/%lu jitval=pass/fail:%lu/%lu jitfail=reason/op/idx/top:%02lx/%04lx/%lu/%02lx:%lu jitspec=load/store/byte/bail:%lu/%lu/%lu/%lu batch=%lu/%lu pre=hit/miss/ops/build/req/drop:%lu/%lu/%lu/%lu/%lu/%lu predrop=q/set/dup:%lu/%lu/%lu prechurn=evict/stall:%lu/%lu preprobe=1/2/3/4/m:%lu/%lu/%lu/%lu/%lu preocc=now/cap/high:%lu/%lu/%lu rom=%lu+%lu pace_resync=%lu cpu=%luMHz\n",
                          gbaScale,
                          gbaFrameSkip,
                          static_cast<unsigned long>(emuFps10 / 10),
                          static_cast<unsigned long>(emuFps10 % 10),
                          static_cast<unsigned long>(drawFps10 / 10),
                          static_cast<unsigned long>(drawFps10 % 10),
                          coreTimeUs / perfFrames,
                          perfDraws ? drawCoreTimeUs / perfDraws : 0,
                          perfSkips ? skipCoreTimeUs / perfSkips : 0,
                          avgCpuUs,
                          avgEventUs,
                          perfFrames ? videoUs / perfFrames : 0,
                          perfFrames ? soundUs / perfFrames : 0,
                          audioTimeUs / perfFrames,
                          completedPresentations ? blitTimeUs / completedPresentations : 0,
                           uartTimeUs / perfFrames,
                          saveTimeUs / perfFrames,
                          pacingTimeUs / perfFrames,
                           otherTimeUs / perfFrames,
                           static_cast<unsigned long>(coreStats.cpu_mode),
                           static_cast<unsigned long>(armUpdates),
                           static_cast<unsigned long>(thumbUpdates),
                           static_cast<unsigned long>(haltUpdates),
                           static_cast<unsigned long>(fastHits),
                           static_cast<unsigned long>(fastMisses),
                           static_cast<unsigned long>(coreStats.jit_used_bytes / 1024),
                          static_cast<unsigned long>(coreStats.jit_bytes / 1024),
                          static_cast<unsigned long>(jitHits),
                          static_cast<unsigned long>(jitMisses),
                           static_cast<unsigned long>(jitOps),
                           static_cast<unsigned long>(jitAttempts),
                           static_cast<unsigned long>(jitCompiles),
                           static_cast<unsigned long>(jitProbes),
                           static_cast<unsigned long>(jitReuses),
                           static_cast<unsigned long>(jitWaits),
                           static_cast<unsigned long>(jitRejects),
                           static_cast<unsigned long>(jitGuards),
                           static_cast<unsigned long>(coreStats.jit_short_blocks -
                               modeStart.jit_short_blocks),
                           static_cast<unsigned long>(coreStats.jit_top_break),
                           static_cast<unsigned long>(coreStats.jit_top_break_count),
                           static_cast<unsigned long>(jitCompilesTotal),
                           static_cast<unsigned long>(jitBytesPerBlock),
                           static_cast<unsigned long>(jitChains),
                           static_cast<unsigned long>(jitChainOps),
                           static_cast<unsigned long>(jitChainBlocks),
                           static_cast<unsigned long>(coreStats.jit_validate_passes -
                               modeStart.jit_validate_passes),
                           static_cast<unsigned long>(coreStats.jit_validate_failures -
                               modeStart.jit_validate_failures),
                           static_cast<unsigned long>(coreStats.jit_fail_reason),
                           static_cast<unsigned long>(coreStats.jit_fail_opcode),
                           static_cast<unsigned long>(coreStats.jit_fail_index),
                           static_cast<unsigned long>(coreStats.jit_top_fail),
                           static_cast<unsigned long>(coreStats.jit_top_fail_count),
                           static_cast<unsigned long>(jitWordSpecialized),
                           static_cast<unsigned long>(jitWordStoreSpecialized),
                           static_cast<unsigned long>(jitByteStoreSpecialized),
                           static_cast<unsigned long>(jitRegionGuardBails),
                           static_cast<unsigned long>(coreStats.thumb_batch_ops - modeStart.thumb_batch_ops),
                           static_cast<unsigned long>(coreStats.thumb_batch_runs - modeStart.thumb_batch_runs),
                           static_cast<unsigned long>(coreStats.thumb_predecode_hits - modeStart.thumb_predecode_hits),
                           static_cast<unsigned long>(coreStats.thumb_predecode_misses - modeStart.thumb_predecode_misses),
                           static_cast<unsigned long>(coreStats.thumb_predecode_ops - modeStart.thumb_predecode_ops),
                           static_cast<unsigned long>(coreStats.thumb_predecode_builds - modeStart.thumb_predecode_builds),
                           static_cast<unsigned long>(predecodeRequests),
                           static_cast<unsigned long>(coreStats.thumb_predecode_drops - modeStart.thumb_predecode_drops),
                           static_cast<unsigned long>(predecodeQueueDrops),
                           static_cast<unsigned long>(predecodeSetDrops),
                           static_cast<unsigned long>(predecodeDuplicates),
                           static_cast<unsigned long>(predecodeEvictions),
                           static_cast<unsigned long>(predecodeCompletionStalls),
                           static_cast<unsigned long>(predecodeProbeDepth1),
                           static_cast<unsigned long>(predecodeProbeDepth2),
                           static_cast<unsigned long>(predecodeProbeDepth3),
                           static_cast<unsigned long>(predecodeProbeDepth4),
                           static_cast<unsigned long>(predecodeProbeFullMisses),
                           static_cast<unsigned long>(coreStats.thumb_predecode_resident),
                           static_cast<unsigned long>(coreStats.thumb_predecode_capacity),
                           static_cast<unsigned long>(coreStats.thumb_predecode_highwater),
                           static_cast<unsigned long>(romPageLoads),
                           static_cast<unsigned long>(romPagePrefetches),
                           static_cast<unsigned long>(pacingResyncs),
                           static_cast<unsigned long>(getCpuFrequencyMhz()));
#endif
            resetPerfWindow();
        }

        nextFrame += frameUs;
        const int32_t remaining = static_cast<int32_t>(nextFrame - micros());
        if (remaining > 1000) {
            const uint32_t pacingStartedUs = micros();
            delay(remaining / 1000);
            pacingTimeUs += static_cast<uint32_t>(micros() - pacingStartedUs);
        } else if (remaining < -static_cast<int32_t>(GBA_MAX_FRAME_SKIP * frameUs)) {
            // Drop accumulated lateness without granting an extra future frame.
            // The following iteration adds one interval before pacing, so using
            // `now + frameUs` here periodically slept even when emulation was slow.
            nextFrame = micros();
            ++pacingResyncs;
        }
    }

    const uint32_t ranMs = millis() - startedMs;
    gbaHost.stop();
    AudioOut::setDiscard(true);
    if (audioUp) AudioOut::end();
    gbaFreeDisplay();
    slaveLinkSendLine("GAME 0");

    if (ranMs) {
        Serial.printf("[gba] session ended: %.1f fps emulated, %.1f fps drawn\n",
                      framesRun * 1000.0f / ranMs,
                      framesDrawn * 1000.0f / ranMs);
    }
    doll::emulator::clear();
    Serial.println("[gba boot] quit requested; rebooting into Doll-OS");
    if (!gbaRestartDeviceTo(doll::emulator::kOsPartitionLabel)) {
        Serial.println("[gba boot] could not select Doll-OS partition");
    }
}  // Owns the minimal-mode emulator lifetime, including save flush and OS reboot.

void gbaRunBootMode(const doll::emulator::LaunchRecord& launch) {
    gbaStandaloneMode = true;
    gbaScale = launch.scale;
    gbaFrameSkip = launch.frameSkip;
    gbaRomVfs = launch.romPath;
    gbaRunBootSession();
}  // Applies the claimed NVS record inside the dedicated emulator firmware.

void handleGbaCommand(const String parts[], int partCount) {
    String romLogical;
    if (partCount >= 2 && gbIsHelpArg(parts[1])) {
        gbaPrintUsage();
        return;
    }
    if (partCount < 2 || (partCount == 2 && gbaIsModeArg(parts[1]))) {
        gbaScale = partCount == 2 ? gbaModeScale(parts[1]) : 3;
        if (!gbaPickRom(romLogical)) return;
    } else {
        romLogical = parts[1];
        gbaScale = partCount >= 3 && gbaIsModeArg(parts[2])
            ? gbaModeScale(parts[2]) : 3;
    }
    if (!gbaIsRomPath(romLogical)) {
        outLine("gba: expected a .gba, .agb, or .bin ROM", C_RED);
        return;
    }

    gbaRomVfs = gbVfsPath(romLogical);
    if (gbaRomVfs.isEmpty()) {
        outLine("gba: storage path is unavailable", C_RED);
        return;
    }
    if (!gbaScheduleBoot(gbaRomVfs, gbaScale, gbaFrameSkip)) {
        outLine("gba: reboot mode requires an SD ROM with a path under 384 bytes", C_RED);
        return;
    }

    outLine("gba: rebooting into minimal game mode -- quitting the ROM reboots Doll-OS",
            C_GREEN);
    drawDisplayFrame();
    Serial.printf("[gba boot] scheduled %s\n", gbaRomVfs.c_str());
    if (!gbaRestartDeviceTo(doll::emulator::kEmulatorPartitionLabel)) {
        doll::emulator::clear();
        outLine("gba: emulator image is missing or invalid", C_RED);
        drawDisplayFrame();
    }
}  // Converts the shell launch into a reset-persistent minimal-mode boot request.
