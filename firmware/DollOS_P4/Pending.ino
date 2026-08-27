//   Pending.ino
//   the symbols ported code calls that later phases own.
//
//   AppRunner.ino is 4,049 lines and was taken across verbatim -- editing it to
//   remove calls into subsystems this board does not have yet would have meant
//   4,000 lines of divergence from DS for the sake of a handful of functions. This
//   file supplies those functions instead, so the port stays diffable and the
//   absent hardware is described in exactly one place.
//
//   Every entry names the file that replaces it. When that phase lands, its real
//   implementation arrives with the ported file and the entry here is deleted --
//   nothing else in the tree changes.
//
//   The rule these follow: fail in the direction that tells the truth. A .dapp
//   asking $wifi gets 0, not a fabricated address; WAVE reports failure rather than
//   silently playing nothing and letting a script think it worked.

//   ---- Phase 6: WiFiManager.ino ----

//   DS returns 1 connected, 0 disconnected, -1 no credentials saved. With no radio
//   link there is nothing to connect to, and 0 is what every caller already handles.
int wifiIsConnected() {
    return 0;
}

//   Called once per loop() in DS to re-establish a dropped link. Nothing to maintain.
void maintainInternetConnection() {
}

//   ---- Phase 6: TelnetServer.ino ----

//   The telnet client's own byte source and line editor. LineEdit.ino already holds the
//   editor itself, shared by both sources; these two are the telnet-side feed into it.
//   With no client ever connected they report "nothing waiting", which is exactly what
//   AppRunner's INPUT and KEY opcodes do with them when only the keyboard is attached.
int telnetReadFilteredByte() {
    return -1;
}

LineInputResult readLineEditedInput(String& text) {
    return LINE_NO_INPUT;
}

//   The full-screen Wi-Fi manager a .dapp can launch. Reports rather than silently
//   returning, because a script that opened it deserves to know why nothing appeared.
void runWifiManagerApp() {
    outLine("wifi: no network hardware available on this board yet", C_RED);
}

//   ---- Phase 7: PadButtons.ino transport hooks ----

//   PadButtons.ino routes a button-bar press to whatever owns the screen and the audio.
//   Both consumers are audio subsystems that do not exist yet; returning false means
//   "not handled", so the press falls through to PadButtons' own default.
bool radioPadTransport(PadButton button) {
    return false;
}

bool musicPadTransportBackground(PadButton button) {
    return false;
}

//   ---- Phase 6: FtpServer.ino ----

//   Called once per loop() and from appRuntimeYield(). No server, nothing to service.
void ftpService() {
}

//   ---- Phase 6: SysInfo.ino's NTP helpers ----

//   Real-clock sync over the network, used by the .dapp TIME opcode and by Dapper's
//   certificate validation. Reports the reason rather than a bare false so TIME can
//   print something a user can act on.
bool ntpEnsureClock(String& error, unsigned long timeoutMs, void (*yieldFn)()) {
    error = "no network on this board yet";
    return false;
}

//   ---- Phase 7: Radio.ino ----

void radioService() {
}

void radioAdjustVolume(int delta) {
}

int radioGetVolume() {
    return 0;
}

//   ---- Phase 7: DappSynth.ino ----

//   The .dapp WAVE/WAVESTOP opcodes. Returning false is what makes $audiook report 0,
//   which is the documented way a script checks whether sound is available before
//   relying on it.
bool dappSynthSetChannel(int channelNumber, String waveform, long frequency, long level) {
    return false;
}

void dappSynthEnd() {
}

bool dappSynthLastOk() {
    return false;
}

//   ---- No battery/ADC divider known on V1.1 ----

//   Used by the status bar in DS and by the .dapp $battery builtin. -1 rather than 0
//   or 100: a script comparing against a threshold should see an obviously invalid
//   reading rather than a plausible-looking wrong one.
int readBatteryPercent() {
    return -1;
}

float readBatteryVoltage() {
    return -1.0f;
}
