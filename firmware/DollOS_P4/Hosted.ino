//   Hosted.ino
//   the ESP32-C6 Wi-Fi co-processor link. No counterpart in DS, which has a radio
//   on the same die.
//
//   The P4 has no Wi-Fi of its own. V1.1 bolts on an ESP32-C6 reached over 4-bit
//   SDIO, and the Arduino core already carries ESP-Hosted for exactly this
//   arrangement (CONFIG_ESP_HOSTED_ENABLED=y, slave target esp32c6, SDIO slot 1,
//   4-bit, 40 MHz). What it does not carry is this board's pinout: the generic
//   esp32p4 variant hardcodes Espressif's Function-EV-Board map, whose data lines
//   run the opposite way and whose slave reset is GPIO54 rather than GPIO32.
//
//   So the whole job here is to correct the pins before anything touches WiFi, and
//   to report enough at boot to tell "the C6 answered" from "it did not" -- which is
//   the only question worth answering before porting the network stack on top.
//
//   Ordering matters: hostedSetPins() must run before the first WiFi call, because
//   the core latches the pin map into the peripheral manager when the SDIO bus is
//   first brought up and refuses to change it afterwards.

#include "esp32-hal-hosted.h"

static bool hostedPinsApplied = false;

//   Applies this board's SDIO map. Safe to call before anything else in setup();
//   nothing here talks to the C6 yet, it only records where it is.
bool hostedApplyBoardPins() {
    hostedPinsApplied = hostedSetPins(
        C6_SDIO_CLK_PIN, C6_SDIO_CMD_PIN,
        C6_SDIO_D0_PIN, C6_SDIO_D1_PIN, C6_SDIO_D2_PIN, C6_SDIO_D3_PIN,
        C6_SDIO_RESET_PIN);

    if (!hostedPinsApplied) {
        //the core rejects a pin map once the bus is live, so this almost always means
        //something already started Wi-Fi -- worth saying plainly rather than leaving a
        //silent fallback to the wrong (Function-EV-Board) pins
        Serial.println("[c6] hostedSetPins() refused -- SDIO already configured, "
                       "board pins NOT applied");
        return false;
    }
    Serial.printf("[c6] SDIO pins set: clk=%d cmd=%d d0=%d d1=%d d2=%d d3=%d rst=%d\n",
                  C6_SDIO_CLK_PIN, C6_SDIO_CMD_PIN, C6_SDIO_D0_PIN, C6_SDIO_D1_PIN,
                  C6_SDIO_D2_PIN, C6_SDIO_D3_PIN, C6_SDIO_RESET_PIN);
    return true;
}

//   Prints what the link looks like. The slave version is the interesting number: the
//   core refuses anything below 2.12.2, and V1.1 ships 2.12.3, so a version that reads
//   back as 0.0.0 means the C6 never answered rather than that it is out of date.
void hostedReportStatus(void (*emit)(const String&, int)) {
    uint32_t hMaj = 0, hMin = 0, hPatch = 0;
    uint32_t sMaj = 0, sMin = 0, sPatch = 0;
    hostedGetHostVersion(&hMaj, &hMin, &hPatch);
    hostedGetSlaveVersion(&sMaj, &sMin, &sPatch);

    int8_t clk = -1, cmd = -1, d0 = -1, d1 = -1, d2 = -1, d3 = -1, rst = -1;
    hostedGetPins(&clk, &cmd, &d0, &d1, &d2, &d3, &rst);

    emit("ESP32-C6 co-processor", C_CYAN);
    emit("---------------------", C_CYAN);
    emit("SDIO: clk=" + String(clk) + " cmd=" + String(cmd)
         + " d0=" + String(d0) + " d1=" + String(d1)
         + " d2=" + String(d2) + " d3=" + String(d3)
         + " rst=" + String(rst), C_WHITE);
    emit("Board pins applied: " + String(hostedPinsApplied ? "yes" : "NO"),
         hostedPinsApplied ? C_GREEN : C_RED);
    emit("Initialized: " + String(hostedIsInitialized() ? "yes" : "no"),
         hostedIsInitialized() ? C_GREEN : C_YELLOW);
    emit("Wi-Fi active: " + String(hostedIsWiFiActive() ? "yes" : "no"),
         hostedIsWiFiActive() ? C_GREEN : C_YELLOW);

    emit("Host ESP-Hosted: " + String(hMaj) + "." + String(hMin) + "." + String(hPatch), C_WHITE);
    if (sMaj == 0 && sMin == 0 && sPatch == 0) {
        emit("Slave firmware:  not reporting -- C6 did not answer", C_RED);
    } else {
        emit("Slave firmware:  " + String(sMaj) + "." + String(sMin) + "." + String(sPatch), C_GREEN);
        const char* target = hostedGetSlaveTargetName();
        emit("Slave target:    " + String(target ? target : "unknown"), C_WHITE);
    }
}

static void hostedEmitSerial(const String& text, int color) {
    Serial.println(text);
}

void hostedReportStatusSerial() {
    hostedReportStatus(hostedEmitSerial);
}

//   `c6` -- the shell's view of the same report. This is the command to run first when
//   the network misbehaves: it separates "the C6 is not talking" from every software
//   problem above it, which is otherwise a long way to guess.
void handleC6Command(const String parts[], int partCount) {
    outLine("");
    hostedReportStatus(outLine);
    outLine("");
}
