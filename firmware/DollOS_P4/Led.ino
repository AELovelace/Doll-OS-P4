//   Led.ino
//   the DOLL-OS indicator surface, present as API only.
//
//   DS drives a rear WS2812 pixel on the FNK0104 board: transient pulses for
//   storage/network/input activity, persistent states for what the board is doing
//   while idle, and an app override so a .dapp's LED opcode behaves like a direct
//   light command. All of it is already guarded by `#if REAR_RGB_LED_PIN >= 0`,
//   because DS's own design says availability is queryable and setters are no-ops
//   when unavailable (see ../DS/global.h, "Shared rear-LED API").
//
//   No such pixel is known on the CrowPanel Advance V1.1 -- see
//   docs/PORT-FROM-DS.md, "Risks and open questions". So rather than carry 323
//   lines of RMT waveform encoding for a pin that does not exist, this file
//   implements the same surface as no-ops. Every ledPulse*/ledSet* call site in
//   Storage.ino, Alias.ino and Settings.ino ports unchanged and simply does
//   nothing here.
//
//   If V1.1 turns out to have one: set REAR_RGB_LED_PIN in BoardPins.h and copy
//   ../DS/Led.ino over this file. Its guards make it work as-is; nothing else in
//   the tree needs to change.

bool rearLedAvailable() {
    return false;
}

void rearLedSetRgb(uint8_t red, uint8_t green, uint8_t blue) {}
void rearLedSetRgbLong(long red, long green, long blue) {}
void rearLedOff() {}

void ledBegin() {
    Serial.println("[boot] rear RGB LED: none on this board, indicator calls are no-ops");
}

void ledService() {}

void ledPulseStorageRead(bool isSd) {}
void ledPulseStorageWrite(bool isSd) {}
void ledPulseNetwork() {}
void ledPulseInput() {}
void ledPulseError() {}

void ledSetSdMounted(bool mounted) {}
void ledSetWifiConnected(bool connected) {}
void ledSetFtpActive(bool active) {}
void ledSetTelnetConnected(bool connected) {}
void ledSetKeyboardActive(bool active) {}
void ledSetRadioState(RadioState state) {}

void ledSetAppOverrideRgb(uint8_t red, uint8_t green, uint8_t blue) {}
void ledSetAppOverrideRgbLong(long red, long green, long blue) {}
void ledClearAppOverride() {}
void ledPrepareForSleep() {}
