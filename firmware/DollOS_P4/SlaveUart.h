#pragma once

#include <Arduino.h>

void slaveUartBegin();                 // Opens the CrowPanel UART1 connector for the existing DS-Slave protocol.
void slaveUartPump();                  // Moves pending bytes between USB debug serial and DS-Slave without blocking.
uint32_t slaveUartRxCount();           // Returns bytes received from DS-Slave since boot.
uint32_t slaveUartTxCount();           // Returns bytes sent to DS-Slave since boot.
String slaveUartTakeDisplayText();     // Returns newly received display-safe keyboard text, then clears the queue.
