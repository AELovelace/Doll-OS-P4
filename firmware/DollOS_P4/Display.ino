//   Display.ino
//   drives the CrowPanel's 1024x600 EK79007 panel as DOLL-OS's terminal. Ported
//   from DS's Display.ino, which was itself DOLL-OS's terminal.ino (history
//   wrapping/rendering) and ansi.ino (SGR colour interpretation) retargeted onto
//   TFT_eSPI. This is that rename run backwards: TFT_eSprite -> LGFX_Sprite.
//   The TFT_* colour names are kept and defined in global.h, so files ported from DS
//   need no colour edit. LovyanGFX is the library M5GFX was forked from, so the API
//   shapes line up almost exactly.
//
//   Why there is a back buffer, since Phase 1 originally tried to do without one:
//
//   DS keeps a full-screen sprite because its panel sits behind SPI and the blit is
//   the expensive half. That reasoning does not apply here -- LovyanGFX hands the
//   EK79007 a DPI framebuffer in PSRAM and the panel scans it out itself -- so the
//   first cut drew straight into it and dropped the sprite as 1.2 MB of duplication.
//
//   That was wrong, for a reason that has nothing to do with memory: the panel is
//   scanning that buffer out *continuously*. Every intermediate state is on the
//   glass. fillRect-then-drawText is a black frame followed by a text frame, and at
//   1024x600 the gap between them is long enough to see. It read as the screen
//   blinking on every refresh.
//
//   So the sprite is back, and DS's architecture was right the first time. With
//   32 MB of PSRAM on this board the 1.2 MB it costs is not worth discussing.
//
//   The second half of the fix is that a repaint no longer means the whole screen.
//   The layout is three horizontal bands (status / terminal / command) and each
//   tracks its own dirty flag, so a blinking caret pushes 36 rows instead of 600.
//   That is this port's equivalent of DS's dirty-row diff against a shadow copy --
//   same intent, but driven by what the code knows it changed rather than by
//   comparing pixels after the fact.

//   Fonts and metrics.
//
//   DS runs the built-in 6x8 face on a 480x320 panel. At 1024x600 on a 7-inch
//   glass that would be ~1 mm tall -- technically 170 columns, practically
//   unreadable. The first P4 cut used FreeMono 12pt (~72 columns), but that leaves
//   too little horizontal working room on this wide panel. FreeMono 9pt keeps a
//   readable vector monospace face while bringing the terminal to roughly 90 columns.
//   Everything below measures the font, so the editor and shell retune together.
static const lgfx::v1::IFont* DISPLAY_TERMINAL_FONT = &fonts::FreeMono9pt7b;
static const lgfx::v1::IFont* DISPLAY_STATUS_FONT   = &fonts::FreeSans9pt7b;

//   Row pitch, measured once at init from the terminal font rather than hardcoded
//   the way DS hardcodes lineHeight = 12.
static int displayLineHeight = 12;

//   True once createSprite() succeeded. Without the back buffer nothing can be
//   drawn at all, so this is checked rather than left to crash on a null pointer.
static bool displayBufferReady = false;

//   Panel pushes

//   Kept as a no-op so ported callers (DS's Gameboy.ino draws to the panel outside
//   the sprite and has to resynchronize) still compile. Bands are pushed on demand
//   here rather than diffed, so there is no shadow to invalidate.
void displayInvalidateShadow() {
}

//   Copies one finished horizontal band from the back buffer to the panel. The
//   clip rect is what makes this partial: LovyanGFX intersects the push against it
//   and only the surviving rows are written, so a caret blink moves 36 rows of
//   pixels rather than 600.
static void pushDisplayBand(int y, int h) {
    if (!displayBufferReady || h <= 0) {
        return;
    }
    display.setClipRect(0, y, DISPLAY_WIDTH, h);
    frameSprite.pushSprite(&display, 0, 0);
    display.clearClipRect();
}

//   Whole-screen push. The three-band split above is for the shell, whose layout is
//   fixed; a full-screen owner like Edit.ino draws its own title/text/hint rows into
//   the same back buffer and needs all of it moved at once. Same name and role as DS's,
//   minus the shadow diff -- see this file's header.
void pushDisplayFrame() {
    pushDisplayBand(0, DISPLAY_HEIGHT);
}

//   Boot / init

void initDisplay() {
    //history ring first, so its PSRAM use is accounted before the back buffer below
    displayHistoryRows = (DisplayHistoryRow*) psramOrInternalCalloc(
        DISPLAY_HISTORY_MAX_LINES, sizeof(DisplayHistoryRow), "displayHistory");

    //the panel itself is already up: P4Platform.cpp ran display.init() before this,
    //because the LDO/DSI bring-up has to happen before any drawing and is board
    //setup rather than terminal setup
    size_t psramFreeBeforeSprite = ESP.getFreePsram();
    frameSprite.setPsram(true);
    frameSprite.setColorDepth(16);
    displayBufferReady = (frameSprite.createSprite(DISPLAY_WIDTH, DISPLAY_HEIGHT) != nullptr);
    Serial.printf("[psram] frameSprite: %u bytes -> %s\n",
                  (unsigned)(psramFreeBeforeSprite - ESP.getFreePsram()),
                  displayBufferReady ? "PSRAM" : "FAILED (nothing can be drawn)");
    if (!displayBufferReady) {
        return;
    }

    frameSprite.setFont(DISPLAY_TERMINAL_FONT);
    displayLineHeight = frameSprite.fontHeight() + 2;   //+2 keeps descenders off the next row's caps
    frameSprite.setTextColor(TFT_WHITE, TFT_BLACK);
    frameSprite.fillSprite(TFT_BLACK);
    display.fillScreen(TFT_BLACK);

    Serial.printf("[display] %dx%d, %d px rows, ~%d cols\n",
                  DISPLAY_WIDTH, DISPLAY_HEIGHT, displayLineHeight,
                  (DISPLAY_WIDTH - DISPLAY_PADDING * 2) / max(1, (int)frameSprite.textWidth("M")));
}

void displaySetSleeping(bool sleeping) {
    if (sleeping) {
        display.setBrightness(0);       // Backlight is the largest visible power load.
        display.sleep();                // Panel_DSI drops the EK79007 into sleep-in.
        return;
    }
    display.wakeup();                   // Wake the controller without reinitializing panel RAM.
    delay(120);                         // EK79007 requires 120 ms after sleep-out before visible output.
    display.setBrightness(255);         // Light the preserved framebuffer immediately.
    markDisplayDirty();                 // Repaint everything after the wake state change.
}

void drawDisplayBootSplash() {
    if (!displayBufferReady) {
        return;
    }
    frameSprite.fillSprite(TFT_CYAN);
    const int splashWidth = min(DISPLAY_WIDTH - (DISPLAY_PADDING * 4), 520);
    const int splashHeight = 180;
    const int splashX = (DISPLAY_WIDTH - splashWidth) / 2;
    const int splashY = (DISPLAY_HEIGHT - splashHeight) / 2;
    frameSprite.fillRect(splashX, splashY, splashWidth, splashHeight, TFT_BLACK);
    frameSprite.setTextDatum(middle_center);
    frameSprite.setTextColor(TFT_PINK, TFT_BLACK);
    frameSprite.setFont(&fonts::FreeSansBold24pt7b);
    frameSprite.drawString("DOLL-OS", DISPLAY_WIDTH / 2, DISPLAY_HEIGHT / 2 - 24);
    frameSprite.setFont(DISPLAY_STATUS_FONT);
    frameSprite.setTextColor(TFT_WHITE, TFT_BLACK);
    frameSprite.drawString("booting...", DISPLAY_WIDTH / 2, DISPLAY_HEIGHT / 2 + 40);
    frameSprite.setTextDatum(top_left);
    frameSprite.setFont(DISPLAY_TERMINAL_FONT);
    pushDisplayFrame();
}

//   Layout

int displayTerminalY() {
    return DISPLAY_STATUS_BAR_HEIGHT;
}
int displayTerminalHeight() {
    return DISPLAY_HEIGHT - DISPLAY_STATUS_BAR_HEIGHT - DISPLAY_COMMAND_BAR_HEIGHT;
}
int displayCommandBarY() {
    return DISPLAY_HEIGHT - DISPLAY_COMMAND_BAR_HEIGHT;
}

//   Dirty marking. markDisplayDirty() means "all three bands", because that is what
//   every ported DS call site means by it. The narrower two are used inside this file
//   wherever it is known which band actually changed.
void markDisplayDirty() {
    displayDirty = true;
    displayStatusDirty = true;
    displayTerminalDirty = true;
    displayCommandDirty = true;
}

//Let volume and future power telemetry refresh only the thin status band immediately.
void markDisplayStatusDirty() {
    displayDirty = true;
    displayStatusDirty = true;
}

//not static: AppRunner.ino's FLIP calls it, and it sorts before Display.ino in the
//concatenated build, so it needs the hoisted prototype only non-static functions get
void markDisplayTerminalDirty() {
    displayDirty = true;
    displayTerminalDirty = true;
}

static void markDisplayCommandDirty() {
    displayDirty = true;
    displayCommandDirty = true;
}

//single entry point for the three activeInput* globals so the command bar can never go
//stale because a call site forgot to mark the frame dirty. Only the command bar changes
//here -- marking the whole screen was what made every keystroke repaint 600 rows.
void setActiveInput(const String& prompt, const String& text, bool masked) {
    activeInputPrompt = prompt;
    activeInputText = text;
    activeInputMasked = masked;
    markDisplayCommandDirty();
}

//   History ring buffer

static int displayCharWidth(char ch) {
    char glyph[2] = { ch, '\0' };
    return (int)frameSprite.textWidth(glyph);
}

static int displayHistoryPhysicalIndex(int logicalIndex) {
    return (displayHistoryHead + logicalIndex) % DISPLAY_HISTORY_MAX_LINES;
}

static void copyDisplayHistoryText(char* dest, const String& src) {
    int copyLen = min((int)src.length(), DISPLAY_HISTORY_ROW_MAX_CHARS - 1);
    for (int i = 0; i < copyLen; i++) {
        dest[i] = src[i];
    }
    dest[copyLen] = '\0';

    if (src.length() >= DISPLAY_HISTORY_ROW_MAX_CHARS && DISPLAY_HISTORY_ROW_MAX_CHARS > 4) {
        dest[DISPLAY_HISTORY_ROW_MAX_CHARS - 4] = '.';
        dest[DISPLAY_HISTORY_ROW_MAX_CHARS - 3] = '.';
        dest[DISPLAY_HISTORY_ROW_MAX_CHARS - 2] = '.';
        dest[DISPLAY_HISTORY_ROW_MAX_CHARS - 1] = '\0';
    }
}

static const char* displayHistoryRowText(int logicalIndex) {
    return displayHistoryRows[displayHistoryPhysicalIndex(logicalIndex)].text;
}
static uint16_t displayHistoryRowColor(int logicalIndex) {
    return displayHistoryRows[displayHistoryPhysicalIndex(logicalIndex)].color;
}

void addDisplayHistoryRow(const String& row, uint16_t color) {
    if (displayHistoryRows == nullptr) {
        //allocation failed at boot -- keep count at 0 so nothing tries to render rows.
        //Said out loud once rather than silently: with the ring missing, every outLine()
        //in the system is dropped and the terminal area renders as an empty black
        //rectangle forever, which looks exactly like a dead panel.
        static bool warned = false;
        if (!warned) {
            warned = true;
            Serial.println("[display] history ring missing -- all terminal output is being dropped");
        }
        return;
    }
    displayOpenRowOwner = nullptr;   //a fresh row is becoming "last" via the non-streaming path

    int slot;
    if (displayHistoryCount < DISPLAY_HISTORY_MAX_LINES) {
        slot = displayHistoryPhysicalIndex(displayHistoryCount);
        displayHistoryCount++;
    } else {
        slot = displayHistoryHead;
        displayHistoryHead = (displayHistoryHead + 1) % DISPLAY_HISTORY_MAX_LINES;
    }

    copyDisplayHistoryText(displayHistoryRows[slot].text, row);
    displayHistoryRows[slot].color = color;
    markDisplayTerminalDirty();
}

void addDisplayLine(const String& line) {
    addDisplayLine(line, TFT_WHITE);
}

void addDisplayLine(const String& line, uint16_t color) {
    const int maxWidth = DISPLAY_WIDTH - (DISPLAY_PADDING * 2);
    if (maxWidth < 0 || !displayBufferReady) {
        return;
    }
    //wrapping measures glyphs against the terminal font, so make sure that is the
    //selected face even if a splash or status draw left another one active
    frameSprite.setFont(DISPLAY_TERMINAL_FONT);

    String row = "";
    row.reserve(min((int)line.length(), DISPLAY_HISTORY_ROW_MAX_CHARS - 1));
    int rowWidth = 0;

    for (int i = 0; i < line.length(); i++) {
        char ch = line[i];
        int charWidth = displayCharWidth(ch);

        if (row.length() > 0 && rowWidth + charWidth > maxWidth) {
            addDisplayHistoryRow(row, color);
            row = "";
            rowWidth = 0;
            if (ch == ' ') {
                continue;
            }
        }

        row += ch;
        rowWidth += charWidth;
    }

    addDisplayHistoryRow(row, color);
}

void updateLastDisplayHistoryRow(const String& row, uint16_t color) {
    if (displayHistoryCount == 0) {
        return;
    }
    int lastSlot = displayHistoryPhysicalIndex(displayHistoryCount - 1);
    copyDisplayHistoryText(displayHistoryRows[lastSlot].text, row);
    displayHistoryRows[lastSlot].color = color;
    markDisplayTerminalDirty();
}

void clearDisplayHistory() {
    displayHistoryCount = 0;
    displayHistoryHead = 0;
    displayOpenRowOwner = nullptr;
    displayScrollOffset = 0;
    markDisplayTerminalDirty();
}

//nudges the scroll-back position by `delta` lines (positive = further back/older, negative =
//toward the live tail); the upper bound depends on how many lines are actually visible, so it
//is clamped in drawDisplayHistory() instead of here -- this just keeps it non-negative.
void displayScrollBy(int delta) {
    displayScrollOffset += delta;
    if (displayScrollOffset < 0) {
        displayScrollOffset = 0;
    }
    markDisplayTerminalDirty();
}

//   Streaming API for raw remote byte mirroring (ssh, outbound telnet) -- one
//   DisplayStreamState instance per independent stream so interleaved streams
//   (ssh stdout vs stderr) don't corrupt each other's in-progress row

static void displayStreamCloseRow(DisplayStreamState& st) {
    if (displayOpenRowOwner == &st) {
        displayOpenRowOwner = nullptr;
    }
    st.pendingRow = "";
    st.cursorCol = 0;
    st.wrapDepth = 0;
    st.wrapPending = false;
    st.crPending = false;   //the line ended -- whatever a trailing CR was for, it wasn't a redraw
}

//removes just the newest history row -- used when displayStreamBackspace merges a wrapped
//stream row back into its predecessor. Only ever called for a row the stream owns and just
//created, so displayHistoryHead is left alone: this peels the tail, never the ring's head.
static void popLastDisplayHistoryRow() {
    if (displayHistoryCount == 0) {
        return;
    }
    displayHistoryCount--;
    markDisplayTerminalDirty();
}

void displayStreamReset(DisplayStreamState& st) {
    displayStreamCloseRow(st);
}

void displayStreamNewline(DisplayStreamState& st) {
    displayStreamCloseRow(st);
}

void displayStreamPutChar(DisplayStreamState& st, char ch, uint16_t color) {
    const int maxWidth = DISPLAY_WIDTH - (DISPLAY_PADDING * 2);
    if (maxWidth < 0 || !displayBufferReady) {
        return;
    }
    frameSprite.setFont(DISPLAY_TERMINAL_FONT);

    if (displayOpenRowOwner != &st) {
        st.pendingRow = "";
        st.cursorCol = 0;
        //preserve the wrap-continuation link only when the open row is free because *we* just
        //wrapped it (owner == nullptr AND wrapPending). Any other cause -- a newline, a reset,
        //or another stream owning the open row -- starts a fresh logical line, so drop the link.
        if (displayOpenRowOwner != nullptr || !st.wrapPending) {
            st.wrapDepth = 0;
            st.wrapPending = false;
        }
        st.crPending = false;   //nothing left to unwind: the row this CR homed into is gone
    } else {
        displayStreamApplyPendingCarriageReturn(st);   //first write after a CR -- it was a redraw
    }

    bool atEnd = st.cursorCol >= (size_t)st.pendingRow.length();

    if (atEnd && st.pendingRow.length() > 0 &&
        frameSprite.textWidth(st.pendingRow + ch) > maxWidth) {
        st.pendingRow = "";
        st.cursorCol = 0;
        displayOpenRowOwner = nullptr;
        st.wrapPending = true;   //the panel row about to open continues this same logical line
        if (ch == ' ') {
            return;
        }
        atEnd = true;
    }

    if (atEnd) {
        st.pendingRow += ch;
    } else {
        st.pendingRow.setCharAt(st.cursorCol, ch);
    }
    st.cursorCol++;

    if (displayOpenRowOwner == &st) {
        updateLastDisplayHistoryRow(st.pendingRow, color);
    } else {
        addDisplayHistoryRow(st.pendingRow, color);
        displayOpenRowOwner = &st;
        if (st.wrapPending) {
            st.wrapDepth++;         //this new row is a wrap-continuation, reachable by backspace
            st.wrapPending = false;
        } else {
            st.wrapDepth = 0;       //first panel row of a fresh logical line
        }
    }
}

//peels wrap-continuation rows off the tail until the logical line is back to its first panel
//row. Shared by the redraw and erase-line paths below; displayStreamBackspace does the same
//thing one row at a time as it deletes through a wrap. Only rows this stream created as
//continuations are popped, so the ring's head is safe (see popLastDisplayHistoryRow) -- the
//count > 1 guard just keeps the re-adopt read in range.
static void displayStreamUnwindWrap(DisplayStreamState& st) {
    while (st.wrapDepth > 0 && displayHistoryCount > 1) {
        popLastDisplayHistoryRow();
        st.wrapDepth--;
        st.pendingRow = String(displayHistoryRowText(displayHistoryCount - 1));
    }
    st.wrapDepth = 0;   //nonzero here means history ran out from under us (unreachable in
                        //practice: it needs a logical line longer than the whole ring) -- drop
                        //the link rather than leave a depth pointing at rows no longer ours
}

//a CR that turned out to begin a redraw, resolved at the moment the redraw's first write
//lands: collapse the panel-side wrap so the new content overwrites the old line instead of
//piling up underneath it
static void displayStreamApplyPendingCarriageReturn(DisplayStreamState& st) {
    if (!st.crPending) {
        return;
    }
    st.crPending = false;
    displayStreamUnwindWrap(st);
    st.cursorCol = 0;
}

//CR homes the cursor to the start of the *logical* line. A real terminal only homes within
//the physical row, but the panel has no notion of the remote's rows: it reflows at its own
//much narrower pixel width, so one remote row routinely becomes several panel rows, and the
//continuation rows have to come off for a redraw to land on top of the old text rather than
//below it. Without that, submitting a message long enough to wrap cleared only the panel row
//the cursor happened to be on and left the earlier ones standing as a duplicate of the
//message (the reported "only the last line gets deleted" bug).
//
//But the unwind is deferred rather than done here, because a bare CR is not yet evidence of
//anything: nearly every CR in a remote stream is the front half of a CRLF, where the line is
//finished and its wrap rows are real content to keep. Unwinding eagerly threw those away and
//truncated every wrapped line to its first panel row -- wrapping looked broken outright. Only
//a CR followed by a write or an erase means a redraw, so the flag is set here and cashed in
//by whichever of those comes first; displayStreamCloseRow (newline/reset) drops it instead.
void displayStreamCarriageReturn(DisplayStreamState& st) {
    if (displayOpenRowOwner != &st) {
        return;
    }
    st.cursorCol = 0;
    st.crPending = (st.wrapDepth > 0);
}

void displayStreamErase(DisplayStreamState& st, DisplayEraseKind kind) {
    if (displayOpenRowOwner != &st || kind == DISPLAY_ERASE_NONE) {
        return;
    }

    displayStreamApplyPendingCarriageReturn(st);   //an erase after a CR is a redraw too

    if (kind == DISPLAY_ERASE_ALL) {
        //whole line, wrap included -- same reasoning as the CR above, except an explicit
        //"erase this line" needs no deferring: it can't be the half of anything else. The
        //cursor goes to column 0 rather than holding its old column, since with the row's
        //text gone there's nothing left for a column to index into, and every real emitter
        //of ESC[2K pairs it with a CR or an absolute cursor move anyway.
        displayStreamUnwindWrap(st);
        st.pendingRow = "";
        st.cursorCol = 0;
    } else if (kind == DISPLAY_ERASE_TO_START) {
        //blanked, not removed: erasing backwards leaves the cursor where it was, so the
        //cleared cells have to keep occupying their columns for the next write to land right
        size_t upTo = min(st.cursorCol, (size_t)st.pendingRow.length());
        for (size_t i = 0; i < upTo; i++) {
            st.pendingRow.setCharAt(i, ' ');
        }
    } else {
        if (st.cursorCol >= (size_t)st.pendingRow.length()) {
            return;
        }
        st.pendingRow.remove(st.cursorCol);
    }

    updateLastDisplayHistoryRow(st.pendingRow, displayHistoryRowColor(displayHistoryCount - 1));
}

void displayStreamBackspace(DisplayStreamState& st) {
    if (displayOpenRowOwner != &st) {
        return;
    }
    //an explicit delete settles the question a pending CR left open, and settles it its own
    //way: the merge-up below already walks back through the wrap one row at a time, so the
    //bulk unwind must not also fire later and take the rest of the line with it
    st.crPending = false;
    if (st.cursorCol == 0) {
        //at the left edge of the current panel row. If this logical line wrapped onto an
        //earlier panel row, peel this (now-empty) one off and keep deleting from the end of
        //the previous row -- otherwise backspace stalls here visually while the remote's own
        //line buffer keeps shrinking (the reported "deletes line 2 but not line 1" bug).
        if (st.wrapDepth == 0) {
            return;   //genuine start of the logical line -- nothing above it belongs to us
        }
        popLastDisplayHistoryRow();
        st.wrapDepth--;
        st.pendingRow = String(displayHistoryRowText(displayHistoryCount - 1));
        st.cursorCol = st.pendingRow.length();
        //displayOpenRowOwner stays &st -- we created the row we just re-adopted, too
    }
    st.cursorCol--;
    st.pendingRow.remove(st.cursorCol, 1);
    updateLastDisplayHistoryRow(st.pendingRow, displayHistoryRowColor(displayHistoryCount - 1));
}

//   ANSI/UTF-8 filter for raw remote streams -- display-only (telnet gets true
//   unfiltered passthrough, see Ssh.ino/TelnetClient.ino); ported from DOLL-OS's
//   ansi.ino, SGR colors now map onto real TFT_eSPI pixel constants instead of a
//   sprite-native palette pulled from a different graphics stack

static uint16_t ansiSgrColor(int code, uint16_t defaultColor) {
    switch (code) {
        case 0:               return defaultColor;
        case 30: case 90:     return TFT_BLACK;
        case 31: case 91:     return TFT_RED;
        case 32: case 92:     return TFT_GREEN;
        case 33: case 93:     return TFT_YELLOW;
        case 34: case 94:     return TFT_BLUE;
        case 35: case 95:     return TFT_MAGENTA;
        case 36: case 96:     return TFT_CYAN;
        case 37: case 97:     return TFT_WHITE;
        default:              return defaultColor;
    }
}

static uint16_t ansiApplySgr(const String& params, uint16_t currentColor, uint16_t defaultColor) {
    if (params.length() == 0) {
        return defaultColor;
    }
    uint16_t color = currentColor;
    int start = 0;
    while (start <= (int)params.length()) {
        int sep = params.indexOf(';', start);
        String token = (sep == -1) ? params.substring(start) : params.substring(start, sep);
        int code = token.length() ? token.toInt() : 0;
        color = ansiSgrColor(code, defaultColor);
        if (sep == -1) {
            break;
        }
        start = sep + 1;
    }
    return color;
}

bool ansiFilterByte(AnsiFilterState& st, uint8_t ch, uint16_t defaultColor, uint16_t& color, char& outCh, bool& colorChanged, bool& isBackspace, bool& isCarriageReturn, DisplayEraseKind& erase) {
    colorChanged = false;
    isBackspace = false;
    isCarriageReturn = false;
    erase = DISPLAY_ERASE_NONE;

    switch (st.state) {
        case ANSI_TEXT:
            if (ch == 0x1B) {
                st.state = ANSI_ESC;
                return false;
            }
            if (st.utf8Remaining > 0) {
                if ((ch & 0xC0) == 0x80) {
                    st.utf8Remaining--;
                    return false;
                }
                st.utf8Remaining = 0;
            }
            if (ch >= 0x80) {
                if ((ch & 0xE0) == 0xC0)      st.utf8Remaining = 1;
                else if ((ch & 0xF0) == 0xE0) st.utf8Remaining = 2;
                else if ((ch & 0xF8) == 0xF0) st.utf8Remaining = 3;
                outCh = '?';
                return true;
            }
            if (ch == 0x08 || ch == 0x7F) {
                isBackspace = true;
                return false;
            }
            if (ch == '\t' || (ch >= 0x20 && ch < 0x7F)) {
                outCh = (char)ch;
                return true;
            }
            return false;

        case ANSI_ESC:
            if (ch == '[') {
                st.state = ANSI_CSI;
                st.csiParams = "";
            } else if (ch == ']') {
                st.state = ANSI_OSC;
            } else {
                st.state = ANSI_TEXT;
            }
            return false;

        case ANSI_CSI:
            if (ch >= 0x40 && ch <= 0x7E) {
                if (ch == 'm') {
                    color = ansiApplySgr(st.csiParams, color, defaultColor);
                    colorChanged = true;
                } else if (ch == 'K') {
                    int mode = st.csiParams.length() ? st.csiParams.toInt() : 0;
                    erase = (mode == 1) ? DISPLAY_ERASE_TO_START
                          : (mode == 2) ? DISPLAY_ERASE_ALL
                                        : DISPLAY_ERASE_TO_END;
                } else if (ch == 'G' && (st.csiParams.length() == 0 || st.csiParams.toInt() <= 1)) {
                    //CHA to column 1 is a CR by another spelling, and line editors reach for it
                    //about as often. Any other column is a real horizontal move the panel's
                    //reflowed rows can't honor, so it stays dropped like the rest of CSI.
                    isCarriageReturn = true;
                }
                st.state = ANSI_TEXT;
            } else {
                st.csiParams += (char)ch;
            }
            return false;

        case ANSI_OSC:
            if (ch == 0x07) {
                st.state = ANSI_TEXT;
            } else if (ch == 0x1B) {
                st.state = ANSI_OSC_ESC;
            }
            return false;

        case ANSI_OSC_ESC:
            st.state = (ch == '\\') ? ANSI_TEXT : ANSI_OSC;
            return false;
    }

    return false;
}

//   Colour mapping -- outLine()'s own generated text uses this so it shows up in
//   roughly the same colour the ANSI code would produce on a real terminal.

uint16_t ansiCodeToPixelColor(int code) {
    switch (code) {
        case C_BLACK:   return TFT_BLACK;
        case C_RED:     return TFT_RED;
        case C_GREEN:   return TFT_GREEN;
        case C_YELLOW:  return TFT_YELLOW;
        case C_BLUE:    return TFT_BLUE;
        case C_MAGENTA: return TFT_MAGENTA;
        case C_CYAN:    return TFT_CYAN;
        case C_PINK:    return TFT_PINK;
        default:        return TFT_WHITE;
    }
}

//   Band rendering. Each of these paints into the back buffer only; drawDisplayFrame()
//   decides which ones ran and pushes exactly those bands.

void drawDisplayStatusBar() {
    frameSprite.fillRect(0, 0, DISPLAY_WIDTH, DISPLAY_STATUS_BAR_HEIGHT, TFT_BLACK);
    frameSprite.setFont(DISPLAY_STATUS_FONT);
    frameSprite.setTextDatum(top_left);
    frameSprite.setTextColor(TFT_PINK, TFT_BLACK);
    frameSprite.drawString("DOLL-OS", DISPLAY_PADDING, 4);

    char statusText[64];
    //MEM is ESP.getFreeHeap(), which this core defines as MALLOC_CAP_INTERNAL only --
    //PSR is the separate PSRAM pool the big buffers live in. Keep the battery slot
    //visible even when this board cannot measure it; "--" is honest where -1% is not.
    const unsigned long freeHeapKb = (unsigned long)(ESP.getFreeHeap() / 1000);
    const unsigned long freePsramKb = (unsigned long)(ESP.getFreePsram() / 1000);
    const int volume = radioGetVolume();
    const int batteryPercent = readBatteryPercent();
    if (batteryPercent >= 0) {
        snprintf(statusText, sizeof(statusText), "MEM:%luKB PSR:%luKB VOL:%02d BAT:%d%%",
                 freeHeapKb, freePsramKb, volume, batteryPercent);
    } else {
        snprintf(statusText, sizeof(statusText), "MEM:%luKB PSR:%luKB VOL:%02d BAT:--",
                 freeHeapKb, freePsramKb, volume);
    }
    frameSprite.setTextDatum(top_right);
    frameSprite.setTextColor(TFT_WHITE, TFT_BLACK);
    frameSprite.drawString(statusText, DISPLAY_WIDTH - DISPLAY_PADDING, 4);

    frameSprite.drawFastHLine(0, DISPLAY_STATUS_BAR_HEIGHT - 1, DISPLAY_WIDTH, TFT_PINK);
    frameSprite.setTextDatum(top_left);
    frameSprite.setFont(DISPLAY_TERMINAL_FONT);
}

void drawDisplayHistory() {
    const int top = displayTerminalY();
    const int height = displayTerminalHeight();

    frameSprite.fillRect(0, top, DISPLAY_WIDTH, height, TFT_BLACK);
    if (displayHistoryCount == 0) {
        return;
    }

    frameSprite.setFont(DISPLAY_TERMINAL_FONT);
    frameSprite.setTextDatum(top_left);
    //rows are drawn starting DISPLAY_PADDING below `top`, so the space actually available for
    //text is height - DISPLAY_PADDING. Dividing the full height counts one row too many for
    //the region and lets the bottom row clip into the command bar's divider.
    const int visibleLines = max(1, (height - DISPLAY_PADDING) / displayLineHeight);

    //displayScrollBy() walks this back; clamped here rather than there because the max
    //meaningful offset depends on how many lines actually fit on screen right now
    const int maxScrollOffset = max(0, displayHistoryCount - visibleLines);
    if (displayScrollOffset > maxScrollOffset) {
        displayScrollOffset = maxScrollOffset;
    }

    const int lastLine = displayHistoryCount - 1 - displayScrollOffset;
    const int firstLine = max(0, lastLine - visibleLines + 1);

    int y = top + DISPLAY_PADDING;
    for (int i = firstLine; i <= lastLine; i++) {
        frameSprite.setTextColor(displayHistoryRowColor(i), TFT_BLACK);
        frameSprite.drawString(displayHistoryRowText(i), DISPLAY_PADDING, y);
        y += displayLineHeight;
    }
    frameSprite.setTextColor(TFT_WHITE, TFT_BLACK);

    if (displayScrollOffset > 0) {
        //cheap "you're not looking at the live tail" hint, top-right of the terminal area
        frameSprite.setTextDatum(top_right);
        frameSprite.setTextColor(TFT_YELLOW, TFT_BLACK);
        frameSprite.drawString("SCROLL", DISPLAY_WIDTH - DISPLAY_PADDING, top + DISPLAY_PADDING);
        frameSprite.setTextDatum(top_left);
        frameSprite.setTextColor(TFT_WHITE, TFT_BLACK);
    }
}

void drawDisplayCommandBar() {
    const int y = displayCommandBarY();
    frameSprite.fillRect(0, y, DISPLAY_WIDTH, DISPLAY_COMMAND_BAR_HEIGHT, TFT_BLACK);
    frameSprite.drawFastHLine(0, y, DISPLAY_WIDTH, TFT_WHITE);
    frameSprite.setFont(DISPLAY_TERMINAL_FONT);
    frameSprite.setTextDatum(top_left);
    frameSprite.setTextColor(TFT_WHITE, TFT_BLACK);

    frameSprite.drawString(activeInputPrompt, DISPLAY_PADDING, y + DISPLAY_PADDING);
    int textX = DISPLAY_PADDING + (int)frameSprite.textWidth(activeInputPrompt);
    int maxWidth = max(0, DISPLAY_WIDTH - textX - DISPLAY_PADDING);

    String shown = activeInputText;
    if (activeInputMasked) {
        String masked;
        masked.reserve(shown.length());
        for (size_t i = 0; i < shown.length(); i++) {
            masked += '*';
        }
        shown = masked;
    }

    //a too-long line drops its head (shows the tail, where typing is happening). Track how
    //many leading chars were dropped so the caret below can be mapped from its buffer index
    //(commandCursorPos, into the full activeInputText) onto what is actually visible here.
    size_t droppedFromHead = 0;
    while (shown.length() > 0 && frameSprite.textWidth(shown) > maxWidth) {
        shown = shown.substring(1);
        droppedFromHead++;
    }
    frameSprite.drawString(shown, textX, y + DISPLAY_PADDING);

    //blinking caret at the edit position. commandCursorPos indexes the full buffer; subtract
    //the dropped head to land in `shown`, then clamp so a cursor scrolled off the left edge
    //parks at the start of the visible window rather than drawing off-panel.
    if (((millis() / DISPLAY_CURSOR_BLINK_MS) & 1UL) == 0) {
        int caretInShown = commandCursorPos - (int)droppedFromHead;
        if (caretInShown < 0) caretInShown = 0;
        if (caretInShown > (int)shown.length()) caretInShown = shown.length();
        int caretX = textX + (int)frameSprite.textWidth(shown.substring(0, caretInShown));
        if (caretX > textX + maxWidth) caretX = textX + maxWidth;
        frameSprite.drawFastVLine(caretX, y + DISPLAY_PADDING, frameSprite.fontHeight(), TFT_WHITE);
    }
}

//   paints a running .dapp's CANVAS grid over the terminal area (AppRunner.ino's FLIP,
//   Phase 4). The grid is scaled to fill the area rather than drawn at a fixed cell size:
//   a script picks its playfield in cells and gets the biggest version of it the panel can
//   show, which is the only way a 10x20 well and an 80x24 status screen both look right.
void drawDappCanvas() {
    const int top = displayTerminalY();
    const int height = displayTerminalHeight();
    frameSprite.fillRect(0, top, DISPLAY_WIDTH, height, TFT_BLACK);
    if (!dappCanvasCells || dappCanvasCols <= 0 || dappCanvasRows <= 0) {
        return;
    }

    const int cellW = max(1, (DISPLAY_WIDTH - DISPLAY_PADDING * 2) / dappCanvasCols);
    const int cellH = max(1, (height - DISPLAY_PADDING * 2) / dappCanvasRows);

    //pick the largest built-in face whose glyph box fits the cell. DS scales its 6x8 font
    //by an integer textSize; LovyanGFX's GFX faces are fixed-size, so this chooses among
    //them instead -- same intent, a small grid gets big glyphs rather than empty space.
    const lgfx::v1::IFont* cellFont = &fonts::Font0;
    if (cellW >= 40 && cellH >= 56)      cellFont = &fonts::FreeMonoBold24pt7b;
    else if (cellW >= 28 && cellH >= 40) cellFont = &fonts::FreeMonoBold18pt7b;
    else if (cellW >= 20 && cellH >= 28) cellFont = &fonts::FreeMonoBold12pt7b;
    else if (cellW >= 14 && cellH >= 20) cellFont = &fonts::FreeMonoBold9pt7b;
    frameSprite.setFont(cellFont);

    //center the grid in the area it did not divide evenly into
    const int originX = (DISPLAY_WIDTH - cellW * dappCanvasCols) / 2;
    const int originY = top + (height - cellH * dappCanvasRows) / 2;

    frameSprite.setTextDatum(middle_center);
    //drawString (not drawChar) because only drawString honours the datum, and a 2-byte stack
    //buffer keeps that from meaning a String allocation per cell per frame
    char glyph[2] = { ' ', '\0' };
    for (int row = 0; row < dappCanvasRows; row++) {
        for (int col = 0; col < dappCanvasCols; col++) {
            const DappCanvasCell& cell = dappCanvasCells[row * dappCanvasCols + col];
            if (cell.ch == ' ' || cell.ch == '\0') {
                continue;   //the area is already black; skipping blanks is most of the frame
            }
            //single-argument setTextColor draws no background box, so glyphs cannot clip
            //their neighbours when a cell is narrower than the font
            glyph[0] = cell.ch;
            frameSprite.setTextColor(ansiCodeToPixelColor(cell.color));
            frameSprite.drawString(glyph,
                                   originX + col * cellW + cellW / 2,
                                   originY + row * cellH + cellH / 2);
        }
    }

    frameSprite.setTextDatum(top_left);
    frameSprite.setFont(DISPLAY_TERMINAL_FONT);
    frameSprite.setTextColor(TFT_WHITE, TFT_BLACK);
}

void drawDisplayFrame() {
    if (!displayBufferReady) {
        return;
    }
    unsigned long now = millis();

    //the status readout ticks over on its own clock so MEM/PSR stay live while idle,
    //and the caret blinks on its own -- but each only dirties the band it affects.
    //Marking everything here is what made an idle board repaint 1024x600 twice a second.
    if ((now - displayLastStatusRefresh) >= DISPLAY_STATUS_REFRESH_MS) {
        displayLastStatusRefresh = now;
        displayStatusDirty = true;
        displayDirty = true;
    }
    bool cursorPhase = ((now / DISPLAY_CURSOR_BLINK_MS) & 1UL) == 0;
    if (cursorPhase != displayLastCursorPhase) {
        displayLastCursorPhase = cursorPhase;
        displayCommandDirty = true;
        displayDirty = true;
    }

    if (!displayDirty) {
        return;
    }
    displayDirty = false;

    if (displayStatusDirty) {
        drawDisplayStatusBar();
        pushDisplayBand(0, DISPLAY_STATUS_BAR_HEIGHT);
        displayStatusDirty = false;
    }
    if (displayTerminalDirty) {
        if (dappCanvasActive) {
            drawDappCanvas();
        } else {
            drawDisplayHistory();
        }
        pushDisplayBand(displayTerminalY(), displayTerminalHeight());
        displayTerminalDirty = false;
    }
    if (displayCommandDirty) {
        drawDisplayCommandBar();
        pushDisplayBand(displayCommandBarY(), DISPLAY_COMMAND_BAR_HEIGHT);
        displayCommandDirty = false;
    }
}
