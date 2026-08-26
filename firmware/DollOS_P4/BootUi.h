#pragma once

#include <Arduino.h>

void bootUiBegin(); // Creates the initial Doll-OS P4 display and UART diagnostic widgets.
void bootUiUpdate(uint32_t rxBytes, uint32_t txBytes, const String &newText); // Refreshes counters and terminal activity.
