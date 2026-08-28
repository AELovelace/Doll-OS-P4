//   LineEdit.ino
//   the shared line editor -- every buffered-input feature reads through this.
//
//   In DS this lives inside TelnetServer.ino, because telnet was the input path it
//   was written for. Here it is extracted into its own file: telnet is blocked
//   until the C6 is up (Phase 6), but the DS-Slave keyboard needs exactly this
//   editor now. Extracting it rather than copying it is what keeps Phase 6 from
//   having to reconcile two divergent copies.
//
//   Byte-source agnostic on purpose. Transport concerns (telnet's IAC filtering)
//   are handled before a byte ever reaches here, which is why DS can feed it from
//   two sources at once. DS-Slave emits exactly this vocabulary -- printable ASCII,
//   CR for Enter, 0x08 for Backspace, and ESC/CSI for the arrows and Delete (see
//   ../DS-Slave/DS-Slave.ino emitKey()) -- so the BLE keyboard shares it verbatim.
//
//   Reads and consumes at most one semantic input unit per call (one printable
//   char, one control action, or one escape sequence). `text` is the live buffer
//   being edited, indexed by the shared commandCursorPos (global.h) -- only one
//   buffer is ever active at a time, the same assumption DOLL-OS's single physical
//   keyboard made. Edits are never echoed back to the source; call sites repaint
//   the panel themselves right after each call.

static void insertChar(String& text, char ch) {
    if (text.length() >= COMMAND_MAX_LEN) {
        return;
    }
    text = text.substring(0, commandCursorPos) + ch + text.substring(commandCursorPos);
    commandCursorPos++;
}

static void backspaceChar(String& text) {
    if (commandCursorPos <= 0) {
        return;
    }
    text.remove(commandCursorPos - 1, 1);
    commandCursorPos--;
}

static void deleteForwardChar(String& text) {
    if (commandCursorPos >= (int)text.length()) {
        return;
    }
    text.remove(commandCursorPos, 1);
}

static void moveCursorLeft() {
    if (commandCursorPos <= 0) {
        return;
    }
    commandCursorPos--;
}

static void moveCursorRight(const String& text) {
    if (commandCursorPos >= (int)text.length()) {
        return;
    }
    commandCursorPos++;
}

static void historyRecall(String& text, int step) {
    recallCommandHistory(step, text);
    commandCursorPos = text.length();
}

static void cancelLine(String& text) {
    text = "";
    commandCursorPos = 0;
    commandHistoryIndex = -1;
}

//pending CSI final byte, decoded against whichever buffer is currently being edited
static void handleCsiSequence(String& text, const String& params, char finalByte) {
    //Ctrl+Up/Down nudges the shared audio volume; Shift+Up/Down scrolls terminal
    //history. Both take priority over the plain-arrow cases below.
    if (params == "1;5" && (finalByte == 'A' || finalByte == 'B')) {
        radioAdjustVolume(finalByte == 'A' ? 1 : -1);
    } else if (params == "1;2" && (finalByte == 'A' || finalByte == 'B')) {
        displayScrollBy(finalByte == 'A' ? 1 : -1);
    } else if (finalByte == 'A') {
        historyRecall(text, -1);
    } else if (finalByte == 'B') {
        historyRecall(text, 1);
    } else if (finalByte == 'C') {
        moveCursorRight(text);
    } else if (finalByte == 'D') {
        moveCursorLeft();
    } else if (finalByte == '~' && params == "3") {
        deleteForwardChar(text);
    }
    //other CSI sequences (Home/End/PgUp/PgDn/function keys) have no local binding yet --
    //silently dropped, same policy DOLL-OS's ansi.ino used
}

//applies one already-fetched input byte to `text`, threading escape/CR context through `st`
//so each input source keeps its own parse. Telnet prompts ask this shared editor to echo
//the accepted newline; the shell path leaves it false because echoCommandLine() owns that
//line ending.
LineInputResult processLineEditByte(String& text, uint8_t ch, LineEditState& st, bool echoCrlfToTelnet) {
    if (st.escState == UESC_GOT_ESC) {
        if (ch == '[') {
            st.escState = UESC_GOT_CSI;
            st.escParams = "";
        } else {
            st.escState = UESC_NONE;
        }
        return LINE_EDITING;
    }
    if (st.escState == UESC_GOT_CSI) {
        if (ch >= 0x40 && ch <= 0x7E) {
            handleCsiSequence(text, st.escParams, (char)ch);
            st.escState = UESC_NONE;
        } else {
            st.escParams += (char)ch;
        }
        return LINE_EDITING;
    }
    if (ch == 0x1B) {
        st.escState = UESC_GOT_ESC;
        return LINE_EDITING;
    }

    if (ch == '\r') {
        st.lastByteWasCR = true;
        if (echoCrlfToTelnet && telnetClient && telnetClient.connected()) {
            telnetClient.print("\r\n");
        }
        return LINE_SUBMITTED;
    }
    if (ch == '\n') {
        if (st.lastByteWasCR) {
            st.lastByteWasCR = false;   //swallow the LF half of a CRLF pair already handled above
            return LINE_EDITING;
        }
        if (echoCrlfToTelnet && telnetClient && telnetClient.connected()) {
            telnetClient.print("\r\n");
        }
        return LINE_SUBMITTED;
    }
    st.lastByteWasCR = false;

    if (ch == 0x03) {   //Ctrl+C
        cancelLine(text);
        return LINE_EDITING;
    }
    if (ch == 0x08 || ch == 0x7F) {   //backspace / DEL
        backspaceChar(text);
        return LINE_EDITING;
    }
    if (ch >= 0x20 && ch < 0x7F) {   //printable ASCII
        insertChar(text, (char)ch);
        return LINE_EDITING;
    }
    //other control bytes: no local binding, dropped
    return LINE_EDITING;
}
