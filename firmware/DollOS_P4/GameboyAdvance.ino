// `gba` launches the dedicated gpSP image in the `emulator` OTA partition.
// The shell only owns ROM selection and the cross-image launch record; no GBA
// core code or buffers are linked into normal Doll-OS.

#include "src/EmulatorBoot.h"
#include <esp_system.h>
#include <memory>

namespace {
constexpr const char* kGbaRomDir = "/sd/gba";
constexpr int kGbaRomMenuMax = 128;
constexpr uint8_t kGbaEvtQuit = 0x01;
constexpr uint8_t kGbaEvtMenu = 0x02;

enum GbaLauncherButton : uint8_t {
    GBA_RIGHT = 0x01,
    GBA_LEFT = 0x02,
    GBA_UP = 0x04,
    GBA_DOWN = 0x08,
    GBA_A = 0x10,
    GBA_B = 0x20,
    GBA_SELECT = 0x40,
    GBA_START = 0x80,
};

uint8_t gbaLauncherPump(uint8_t& buttons) {
    static uint8_t phase = 0;
    uint8_t events = 0;
    int value = 0;
    while ((value = keyboardReadRawByte()) >= 0) {
        const uint8_t byte = static_cast<uint8_t>(value);
        if (phase == 1) {
            buttons |= byte;
            phase = 0;
        } else if (phase == 2) {
            buttons &= ~byte;
            phase = 0;
        } else if (byte == 0xF0) {
            phase = 1;
        } else if (byte == 0xF1) {
            phase = 2;
        } else if (byte == 0xF2 || byte == 0x14) {
            events |= kGbaEvtQuit;
        } else if (byte == 0xF3) {
            events |= kGbaEvtMenu;
        }
    }
    return events;
}

bool gbaIsRomName(String name) {
    name.toLowerCase();
    return name.endsWith(".gba") || name.endsWith(".agb") ||
           name.endsWith(".bin");
}

String gbaBaseName(const String& path) {
    const int slash = path.lastIndexOf('/');
    return slash >= 0 ? path.substring(slash + 1) : path;
}

String gbaJoinPath(const String& parent, const String& child) {
    return parent.isEmpty() || parent == "/" ? "/" + child
                                               : parent + "/" + child;
}

String gbaJoinRelative(const String& parent, const String& child) {
    return parent.isEmpty() ? child : parent + "/" + child;
}

bool gbaNameLess(const String& left, const String& right) {
    String a = left;
    String b = right;
    a.toLowerCase();
    b.toLowerCase();
    return a < b;
}

void gbaInsertName(String names[], int& count, const String& name,
                   bool& truncated) {
    if (count >= kGbaRomMenuMax) {
        truncated = true;
        return;
    }
    int at = count;
    while (at > 0 && gbaNameLess(name, names[at - 1])) {
        names[at] = names[at - 1];
        --at;
    }
    names[at] = name;
    ++count;
}

void gbaCollectInDir(fs::FS& fs, const String& realDir,
                     const String& relativeDir, String names[], int& count,
                     bool& truncated) {
    File dir = fs.open(realDir);
    if (!dir || !dir.isDirectory()) {
        if (dir) dir.close();
        return;
    }
    for (File entry = dir.openNextFile(); entry; entry = dir.openNextFile()) {
        const String name = gbaBaseName(entry.name());
        const bool isDir = entry.isDirectory();
        entry.close();
        if (name.isEmpty()) continue;
        if (isDir) {
            gbaCollectInDir(fs, gbaJoinPath(realDir, name),
                            gbaJoinRelative(relativeDir, name), names, count,
                            truncated);
        } else if (gbaIsRomName(name)) {
            gbaInsertName(names, count, gbaJoinRelative(relativeDir, name),
                          truncated);
        }
    }
    dir.close();
}

String gbaFitPickerText(String text, int maxWidth) {
    while (text.length() > 1 && frameSprite.textWidth(text + "~") > maxWidth) {
        text.remove(text.length() - 1);
    }
    return frameSprite.textWidth(text) <= maxWidth ? text : text + "~";
}

void gbaDrawPicker(String names[], int count, int selected, bool truncated) {
    constexpr int left = 20;
    constexpr int top = 34;
    constexpr int rowHeight = 20;
    const int width = DISPLAY_WIDTH - left * 2;
    const int listTop = top + 32;
    const int footer = DISPLAY_HEIGHT - 34;
    int visible = min(count, (footer - listTop) / rowHeight);
    int first = max(0, selected - visible / 2);
    if (first + visible > count) first = max(0, count - visible);

    frameSprite.fillSprite(TFT_BLACK);
    frameSprite.setTextDatum(TL_DATUM);
    frameSprite.setTextColor(TFT_PINK, TFT_BLACK);
    frameSprite.drawString("GAME BOY ADVANCE ROMS", left, top);
    frameSprite.setTextDatum(TR_DATUM);
    frameSprite.setTextColor(TFT_CYAN, TFT_BLACK);
    frameSprite.drawString(String(selected + 1) + "/" + count,
                           DISPLAY_WIDTH - left, top);
    frameSprite.setTextDatum(TL_DATUM);
    frameSprite.drawFastHLine(left, top + 17, width, TFT_PINK);
    for (int row = 0; row < visible; ++row) {
        const int index = first + row;
        const int y = listTop + row * rowHeight;
        frameSprite.setTextColor(index == selected ? TFT_YELLOW : TFT_WHITE,
                                 TFT_BLACK);
        frameSprite.drawString(index == selected ? ">" : " ", left, y);
        frameSprite.drawString(gbaFitPickerText(names[index], width - 24),
                               left + 16, y);
    }
    frameSprite.setTextColor(truncated ? TFT_YELLOW : TFT_DARKGREY, TFT_BLACK);
    frameSprite.drawString(
        truncated ? "first 128 ROMs - Up/Down choose, A/Enter launch, B/Esc cancel"
                  : "Up/Down choose, Left/Right page, A/Enter launch, B/Esc cancel",
        left, footer);
    pushDisplayFrame();
}

bool gbaPickRom(String& logicalPath) {
    if (!sdCardMounted) {
        outLine("gba: SD not mounted (insert card and reboot)", C_RED);
        return false;
    }
    RoutedPath root = routePath(kGbaRomDir);
    std::unique_ptr<String[]> names(new (std::nothrow) String[kGbaRomMenuMax]);
    if (!names) {
        outLine("gba: not enough memory for ROM picker", C_RED);
        return false;
    }
    bool truncated = false;
    int count = 0;
    gbaCollectInDir(*root.fs, root.realPath, "", names.get(), count, truncated);
    if (count == 0) {
        outLine("gba: no .gba/.agb/.bin files found in /sd/gba", C_YELLOW);
        return false;
    }

    slaveLinkSendLine("GAME 1");
    delay(20);
    uint8_t buttons = 0;
    uint8_t previous = 0;
    int selected = 0;
    bool redraw = true;
    for (;;) {
        if (redraw) {
            gbaDrawPicker(names.get(), count, selected, truncated);
            redraw = false;
        }
        const uint8_t events = gbaLauncherPump(buttons);
        if (events & (kGbaEvtQuit | kGbaEvtMenu)) break;
        const uint8_t pressed = buttons & ~previous;
        previous = buttons;
        if (pressed & GBA_UP) {
            selected = (selected + count - 1) % count;
            redraw = true;
        } else if (pressed & GBA_DOWN) {
            selected = (selected + 1) % count;
            redraw = true;
        } else if (pressed & GBA_LEFT) {
            selected = max(0, selected - 10);
            redraw = true;
        } else if (pressed & GBA_RIGHT) {
            selected = min(count - 1, selected + 10);
            redraw = true;
        } else if (pressed & (GBA_A | GBA_START)) {
            logicalPath = String(kGbaRomDir) + "/" + names[selected];
            slaveLinkSendLine("GAME 0");
            return true;
        } else if (pressed & GBA_B) {
            break;
        }
        delay(8);
    }
    slaveLinkSendLine("GAME 0");
    outLine("gba: ROM selection cancelled", C_YELLOW);
    displayDirty = true;
    return false;
}

String gbaToVfsPath(const String& path) {
    const String resolved = resolvePath(cwd, path);
    RoutedPath routed = routePath(resolved);
    if (!routed.isSd || !sdCardMounted) return "";
    return "/sdcard" + routed.realPath;
}

void gbaPrintLauncherUsage() {
    outLine("Usage: gba [rom.gba|.agb|.bin] [1x|2x|3x] [auto|0-5]", C_CYAN);
    outLine("  Bare 'gba' opens the recursive /sd/gba picker.", C_CYAN);
    outLine("  GBA boots in the dedicated minimal emulator partition.", C_CYAN);
    outLine("  3x is 720x480 centered on this 1024x600 panel.", C_CYAN);
}
}  // namespace

void handleGbaCommand(const String parts[], int partCount) {
    if (partCount >= 2 && (parts[1] == "help" || parts[1] == "-h" ||
                           parts[1] == "--help" || parts[1] == "?")) {
        gbaPrintLauncherUsage();
        return;
    }

    String logicalPath;
    if (partCount < 2) {
        if (!gbaPickRom(logicalPath)) return;
    } else {
        logicalPath = parts[1];
    }
    const String vfsPath = gbaToVfsPath(logicalPath);
    if (vfsPath.isEmpty()) {
        outLine("gba: ROM must be on the mounted SD card", C_RED);
        return;
    }

    int scale = 3;
    if (partCount >= 3) {
        if (parts[2] == "1x") scale = 1;
        else if (parts[2] == "2x") scale = 2;
        else if (parts[2] != "3x") {
            gbaPrintLauncherUsage();
            return;
        }
    }
    int frameSkip = 0;
    if (partCount >= 4) {
        if (parts[3] == "auto") frameSkip = -1;
        else {
            frameSkip = parts[3].toInt();
            if (frameSkip < 0 || frameSkip > 5) {
                gbaPrintLauncherUsage();
                return;
            }
        }
    }

    if (!doll::emulator::schedule(doll::emulator::Kind::GameBoyAdvance,
                                  vfsPath, scale, frameSkip,
                                  radioGetVolume())) {
        outLine("gba: could not write the emulator launch record", C_RED);
        return;
    }
    String error;
    if (!doll::emulator::selectPartition(
            doll::emulator::kEmulatorPartitionLabel, &error)) {
        doll::emulator::clear();
        outLine("gba: " + error, C_RED);
        return;
    }

    outLine("gba: booting minimal emulator image for " + logicalPath, C_GREEN);
    drawDisplayFrame();
    display.setBrightness(0);
    display.sleep();
    Serial.flush();
    delay(50);
    esp_restart();
}
