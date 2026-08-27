//   DollOS_P4.ino
//   entry point -- the CrowPanel Advance ESP32-P4 7.0-inch V1.1 port of DS.
//
//   Where DS is driven by telnet with its panel as a mirror, this board has no radio
//   of its own yet, so the relationship inverts: the panel is the screen and the
//   DS-Slave BLE-keyboard bridge over UART1 is the keyboard. See
//   docs/PORT-FROM-DS.md for the full plan and what each phase adds.
//
//   Phase 1 (current): display, output seam, boot splash. Nothing reads input yet --
//   Phase 2 brings KeyboardSerial.ino and the command processor across.
#include <Arduino.h>
#include "BoardPins.h"
#include "config.h"
#include "global.h"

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

    //bring the co-processor link up and say whether the C6 answered. Nothing depends
    //on it yet -- the network stack is still Phase 6 -- but a silent failure here is
    //the thing that would make all of that look broken later.
    Serial.println("[boot] ESP32-C6 link...");
    Serial.flush();
    WiFi.mode(WIFI_STA);
    hostedReportStatusSerial();

    //   Phase 6 continues: connectToInternet(), telnetServer.begin().

    delay(600);           //let the splash actually be seen before the shell paints over it
    outClearScreen();

    outLine("DOLL-OS on " + String(DOLL_BOARD_NAME), C_PINK);
    outLine("");
    outLine("Type 'help' for commands. Keyboard is DS-Slave over UART1.", C_YELLOW);
    outLine("");
    setActiveInput(shellPrompt(), "", false);
    printPrompt();
    drawDisplayFrame();
}

void loop() {
    readKeyboardSerial();   //keystrokes from the DS-Slave BLE-keyboard bridge
    padButtonService();     //acts on a DS-Slave button-bar press parked by the reader above
    ledService();
    //   Phase 6: acceptTelnetClient(), readTelnetClient(), maintainInternetConnection(),
    //            ftpService().
    drawDisplayFrame();     //repaints only the bands that changed this tick
    delay(1);
}
