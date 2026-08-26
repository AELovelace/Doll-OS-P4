#include <Arduino.h>

#include "BootUi.h"
#include "P4Platform.h"
#include "SlaveUart.h"
#include "board_config.h"

void setup() {
    Serial.begin(115200);                        // Start the USB/debug console before hardware bring-up messages.
    delay(300);                                  // Give the host a moment to enumerate the debug connection.
    Serial.println();                            // Separate this boot from any ROM-loader output.
    Serial.printf("[boot] %s\n", DOLL_BOARD_NAME); // Identify the exact supported hardware revision.

    if (!p4PlatformBegin()) {                    // Power and initialize the MIPI panel, GT911 touch, and LVGL port.
        Serial.println("[fatal] display bring-up failed"); // Leave a useful failure on the debug console.
        while (true) {                           // Stop before touching uninitialized display state.
            delay(1000);                         // Yield to the RTOS watchdog while halted.
        }
    }

    slaveUartBegin();                            // Attach UART1 to CrowPanel GPIO48 RX and GPIO47 TX.
    bootUiBegin();                               // Draw the first Doll-OS P4 diagnostic screen.
    Serial.println("[boot] display and DS-Slave UART1 ready"); // Confirm the first milestone completed.
}

void loop() {
    slaveUartPump();                             // Bridge UART traffic and collect keyboard bytes without blocking.
    bootUiUpdate(slaveUartRxCount(), slaveUartTxCount(), slaveUartTakeDisplayText()); // Refresh diagnostics when needed.
    delay(2);                                    // Share CPU time with LVGL and the panel driver tasks.
}
