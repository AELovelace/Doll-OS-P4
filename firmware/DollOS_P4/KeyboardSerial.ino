//   KeyboardSerial.ino
//   the UART that receives keystrokes from DS-Slave -- the companion ESP32-S3 that
//   bridges a BLE HID keyboard to a serial line (see ../DS-Slave/DS-Slave.ino).
//   Ported from DS's KeyboardSerial.ino, which works here nearly verbatim: the
//   protocol, the wiring convention and 115200 8N1 are identical, and Milestone 1
//   already proved this link on the CrowPanel's HY2.0 connector.
//
//   The one change of substance is what this file *is*. On DS the BLE keyboard is a
//   second way in alongside telnet; here it is the only way in, so this is the whole
//   input path rather than a supplement to one.
//
//   DS-Slave decodes each BLE key report into a plain byte stream: printable ASCII,
//   CR for Enter, 0x08 for Backspace, and ESC/CSI sequences for the arrows, Home,
//   End, Delete and function keys. That is exactly the vocabulary the shared line
//   editor speaks, so received bytes go straight into processLineEditByte()
//   (LineEdit.ino).
//
//   DS-Slave can also send private out-of-band controls: 0xF4 volume up, 0xF5 volume
//   down, 0xF6 paired sleep, 0xF7 wake beacon, plus one byte per button-bar press --
//   0xF8 Start, 0xF9 Select, 0xFA B, 0xFB A. Those are consumed here before line
//   editing so they can never reach the buffer as garbage characters. What most of
//   them *do* is not wired up yet (see the per-byte notes below); decoding them now
//   is what keeps them from being typed into the shell in the meantime.
//
//   Wiring (this board <-> DS-Slave), from BoardPins.h:
//     CrowPanel RX = KEYBOARD_SERIAL_RX_PIN (GPIO48) <- DS-Slave TX = GPIO17
//     CrowPanel TX = SLAVE_LINK_TX_PIN      (GPIO47) -> DS-Slave RX = GPIO18
//     GND <-> GND, shared ground required.
//   Power DS-Slave from its own USB during bring-up; do not tie the HY2.0 3V3 pin to
//   DS-Slave's 5V/VIN (see docs/HARDWARE_BUILD_GUIDE.md).

//UART peripheral 1 -- UART0 backs the USB serial console (Serial), so the keyboard link
//gets its own peripheral. UART1 is full-duplex: RX carries keystrokes from DS-Slave and
//TX carries commands back to it.
HardwareSerial KeyboardSerial(1);

static const uint8_t KEYBOARD_LINK_VOLUME_UP = 0xF4;
static const uint8_t KEYBOARD_LINK_VOLUME_DOWN = 0xF5;
static const uint8_t KEYBOARD_LINK_SYSTEM_SLEEP = 0xF6;
static const uint8_t KEYBOARD_LINK_SYSTEM_WAKE = 0xF7;
//one byte per button-bar press edge -- no release event, because every action these drive
//is a one-shot (skip a track, toggle pause, open an app), not a held state
static const uint8_t KEYBOARD_LINK_PAD_START = 0xF8;
static const uint8_t KEYBOARD_LINK_PAD_SELECT = 0xF9;
static const uint8_t KEYBOARD_LINK_PAD_B = 0xFA;
static const uint8_t KEYBOARD_LINK_PAD_A = 0xFB;

//own line-edit parse state so a mid-escape keystroke can't tangle with another source's
//in-progress parse. Phase 6 adds a second one of these for the telnet client.
static LineEditState keyboardLineState;

static PadButton keyboardLinkPadButton(uint8_t ch) {
    switch (ch) {
        case KEYBOARD_LINK_PAD_START:  return PAD_BTN_START;
        case KEYBOARD_LINK_PAD_SELECT: return PAD_BTN_SELECT;
        case KEYBOARD_LINK_PAD_B:      return PAD_BTN_B;
        case KEYBOARD_LINK_PAD_A:      return PAD_BTN_A;
        default:                       return PAD_BTN_NONE;
    }
}

//counters kept from the Milestone 1 bring-up bridge -- `slave` (Phase 3) reports them,
//and they are the cheapest way to tell "the link is dead" from "nothing was typed"
static uint32_t keyboardRxBytes = 0;
static uint32_t keyboardTxBytes = 0;

static bool handleKeyboardLinkControl(uint8_t ch) {
    switch (ch) {
        case KEYBOARD_LINK_VOLUME_UP:
            radioAdjustVolume(1);
            ledPulseInput();
            return true;
        case KEYBOARD_LINK_VOLUME_DOWN:
            radioAdjustVolume(-1);
            ledPulseInput();
            return true;
        case KEYBOARD_LINK_SYSTEM_SLEEP:
            //   Phase 3: enterSystemLightSleep(). Ignoring it leaves the panel awake,
            //   which is the safe direction to be wrong in.
            return true;
        case KEYBOARD_LINK_SYSTEM_WAKE:
            return true;   //redundant wake bytes after a GPIO wakeup; always just consumed
        case KEYBOARD_LINK_PAD_START:
        case KEYBOARD_LINK_PAD_SELECT:
        case KEYBOARD_LINK_PAD_B:
        case KEYBOARD_LINK_PAD_A:
            //what a press *means* depends on what owns the screen and the audio, which is
            //PadButtons.ino's job -- here they are only decoded and parked
            padButtonPost(keyboardLinkPadButton(ch));
            ledPulseInput();
            return true;
        default:
            return false;
    }
}

static int keyboardReadUserByte() {
    while (KeyboardSerial.available() > 0) {
        uint8_t ch = (uint8_t)KeyboardSerial.read();
        keyboardRxBytes++;
        if (handleKeyboardLinkControl(ch)) {
            continue;
        }
        return ch;
    }
    return -1;
}

void initKeyboardSerial() {
    KeyboardSerial.setRxBufferSize(2048);   //absorb bursts of key reports without dropping
    KeyboardSerial.begin(KEYBOARD_SERIAL_BAUD, SERIAL_8N1,
                         KEYBOARD_SERIAL_RX_PIN, SLAVE_LINK_TX_PIN);
    Serial.printf("[boot] keyboard UART RX=%d TX=%d baud=%lu\n",
                  KEYBOARD_SERIAL_RX_PIN, SLAVE_LINK_TX_PIN,
                  (unsigned long)KEYBOARD_SERIAL_BAUD);
}

//drains whatever DS-Slave has sent this tick, feeding each byte through the line editor.
//Mirrors DS's submit/reprompt dance.
void readKeyboardSerial() {
    while (true) {
        int raw = keyboardReadUserByte();
        if (raw < 0) {
            break;
        }
        uint8_t ch = (uint8_t)raw;
        LineInputResult r = processLineEditByte(currentCommand, ch, keyboardLineState, false);
        if (r == LINE_NO_INPUT) {
            continue;
        }
        setActiveInput(shellPrompt(), currentCommand, false);
        if (r == LINE_SUBMITTED) {
            commandProcessor(currentCommand);
            setActiveInput(shellPrompt(), currentCommand, false);   //commandProcessor() clears the
                                                                     //buffer, and a "cd" just moved
                                                                     //the prompt -- reflect both
            printPrompt();
        }
    }
}

//reads and applies one keyboard byte to a line-edited buffer. readKeyboardSerial() above
//can't be reused for this: the modal input phases that need it (Phase 6's ssh password
//prompt) block loop(), so they poll one source at a time themselves rather than running
//the whole shell reader.
LineInputResult readKeyboardLineEditedInput(String& text) {
    int raw = keyboardReadUserByte();
    if (raw < 0) {
        return LINE_NO_INPUT;
    }
    return processLineEditByte(text, (uint8_t)raw, keyboardLineState, false);
}

//reads one raw keyboard byte for the RemoteSession raw-passthrough phase (Phase 6), or -1
//if none is waiting. No line editing here -- the raw session classifies bytes itself.
int keyboardReadRawByte() {
    return keyboardReadUserByte();
}

//looks at the next keyboard byte without consuming it, or -1 if none is waiting. Used by
//the .dapp runtime's abort check (Phase 4), which must not steal bytes the app's own
//KEY/INPUT reads are about to consume.
int keyboardPeekRawByte() {
    while (KeyboardSerial.available() > 0) {
        uint8_t ch = (uint8_t)KeyboardSerial.peek();
        if (!handleKeyboardLinkControl(ch)) {
            return ch;
        }
        KeyboardSerial.read();
        keyboardRxBytes++;
    }
    return -1;
}

//sends one byte to DS-Slave. The outbound half of the link (DS's SlaveLink.ino) is not
//ported yet; this is the primitive it will be built on, and `slave` uses it to probe.
void keyboardSerialWrite(uint8_t ch) {
    KeyboardSerial.write(ch);
    keyboardTxBytes++;
}

// Sends one newline-terminated command to DS-Slave. Gameboy.ino uses GAME 1/0
// to switch the shared UART from edge-only keystrokes to held-button reports
// for the duration of the emulator.
void slaveLinkSendLine(const String& line) {
    ledPulseInput();
    KeyboardSerial.write(reinterpret_cast<const uint8_t*>(line.c_str()), line.length());
    KeyboardSerial.write('\n');
    keyboardTxBytes += line.length() + 1;
}

uint32_t keyboardSerialRxCount() { return keyboardRxBytes; }
uint32_t keyboardSerialTxCount() { return keyboardTxBytes; }
