//   DollOS_P4.ino
//   entry point -- the CrowPanel Advance ESP32-P4 7.0-inch V1.1 port of DS.
//
//   Where DS is driven by telnet with its panel as a mirror, this board uses the
//   hosted C6 for networking: the panel is the screen and the DS-Slave
//   BLE-keyboard bridge over UART1 is the keyboard. See
//   docs/PORT-FROM-DS.md for the full plan and what each phase adds.
//
//   Phases 1-5 provide the local shell and apps. Phase 6 networking and Phase 7
//   audio are code-complete and awaiting their live-device validation passes.
#include <Arduino.h>
#include "BoardPins.h"
#include "config.h"
#include "global.h"
#include "src/AudioHardware.h"

void setup() {
    Serial.begin(115200);

    unsigned long serialStart = millis();
    while (!Serial && millis() - serialStart < 3000) {
        delay(10);
    }

    Serial.println();
    Serial.printf("Starting DOLL-OS on %s...\n", DOLL_BOARD_NAME);
    Serial.flush();   //force this out over UART now, in case something below hangs

    //watchdog off first, before anything long-running can trip it. reportResetReason()
    //runs alongside it because once the watchdog is gone it is the only thing left that
    //can say whether the previous boot panicked, hung, or browned out -- see Watchdog.ino.
    reportResetReason();
    watchdogDisable();

    //report PSRAM up front -- on this board it is not optional. LovyanGFX allocates a
    //1.2 MB framebuffer for the DSI panel and there is nowhere else to put it.
    reportPsramStatus();

    //flip the general heap over to PSRAM before anything big allocates
    enablePsramHeap();

    ledBegin();
    DollAudioHardware::prepare();   //hold the active-low speaker amplifiers in shutdown until playback

    //   Correct the ESP32-C6 SDIO pin map before anything can touch WiFi. The core
    //   latches the map when the bus first comes up and refuses to change it after,
    //   so this has to be the earliest thing that knows about the co-processor.
    hostedApplyBoardPins();

    //panel power and the MIPI/GT911 bring-up. Has to run before any drawing, and is
    //board setup rather than terminal setup, so it stays in P4Platform.cpp.
    Serial.println("[boot] p4PlatformBegin()...");
    Serial.flush();
    //deliberately not fatal any more. This used to halt in a delay() loop, which on the
    //glass is indistinguishable from a panel that came up and drew nothing -- blank either
    //way, with only the serial line telling them apart. Carry on and let the rest of boot
    //report what it actually finds.
    if (!p4PlatformBegin()) {
        Serial.println("[warn] display bring-up reported failure -- continuing anyway");
    }

    Serial.println("[boot] initDisplay()...");
    Serial.flush();
    initDisplay();
    drawDisplayBootSplash();
    Serial.println("[boot] display OK");
    Serial.flush();

    //UART for the DS-Slave BLE-keyboard bridge -- this port's only input path
    //(KeyboardSerial.ino) until the C6 brings telnet back in Phase 6.
    Serial.println("[boot] initKeyboardSerial()...");
    Serial.flush();
    initKeyboardSerial();

    recordHeapCheckpoint("setup start");
    reserveHotStrings();

    Serial.println("[boot] initStorage()...");
    Serial.flush();
    initStorage();
    seedBundledApps();
    recordHeapCheckpoint("after storage");
    Serial.println("[boot] storage OK");
    Serial.flush();

    //Bring the co-processor link up, report whether the C6 answered, then try the
    //saved network list. No source-controlled credentials are used; an empty store
    //simply leaves the local panel/keyboard shell available for `wifi manager`.
    Serial.println("[boot] ESP32-C6 link...");
    Serial.flush();
    WiFi.mode(WIFI_STA);
    hostedReportStatusSerial();
    connectToInternet();

    telnetServer.begin();
    telnetServer.setNoDelay(true);
    Serial.printf("[boot] telnet server listening on port %u\n", TELNET_PORT);
    if (wifiIsConnected() == 1) {
        Serial.printf("[boot] station IP: %s\n", WiFi.localIP().toString().c_str());
    } else {
        Serial.println("[boot] Wi-Fi not connected; use `wifi manager` locally");
    }

    delay(600);           //let the splash actually be seen before the shell paints over it
    outClearScreen();

    outLine("DOLL-OS on " + String(DOLL_BOARD_NAME), C_PINK);
    outLine("");
    outLine("Type 'help' for commands. Keyboard is DS-Slave over UART1.", C_YELLOW);
    if (wifiIsConnected() == 1) {
        outLine("Telnet: " + WiFi.localIP().toString() + ":" + String(TELNET_PORT), C_GREEN);
    } else {
        outLine("Wi-Fi offline. Run 'wifi manager' to provision it.", C_YELLOW);
    }
    outLine("");
    setActiveInput(shellPrompt(), "", false);
    printPrompt();
    drawDisplayFrame();
}

void loop() {
    acceptTelnetClient();
    readTelnetClient();
    readKeyboardSerial();   //keystrokes from the DS-Slave BLE-keyboard bridge
    padButtonService();     //acts on a DS-Slave button-bar press parked by the reader above
    ftpService();           //advances an active FTP transfer without blocking the shell
    radioService();         //prints task-side playback notices without blocking the decoder
    ledService();
    maintainInternetConnection();
    drawDisplayFrame();     //repaints only the bands that changed this tick
    delay(1);
}
