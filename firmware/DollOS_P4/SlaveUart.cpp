#include "SlaveUart.h"

#include "board_config.h"

namespace {
uint32_t receivedBytes = 0;                    // Count traffic arriving from DS-Slave GPIO17 TX.
uint32_t transmittedBytes = 0;                 // Count traffic sent toward DS-Slave GPIO18 RX.
String displayText;                            // Queue a compact, human-readable copy for the bring-up screen.

void appendDisplayByte(uint8_t value) {
    if (value == '\r') {                        // Normalize carriage returns so CRLF is not displayed twice.
        return;                                 // Wait for a following LF or another printable byte.
    }
    if (value == '\n' || value == '\t' || (value >= 0x20 && value <= 0x7e)) { // Keep ordinary terminal text.
        displayText += static_cast<char>(value); // Preserve printable input for the on-screen activity window.
    } else {
        char escaped[7] = {};                   // Reserve space for an escaped byte such as <1B>.
        snprintf(escaped, sizeof(escaped), "<%02X>", value); // Make control sequences visible during bring-up.
        displayText += escaped;                 // Append the diagnostic representation.
    }

    constexpr size_t maxQueuedText = 256;       // Bound temporary heap use while the UI is busy.
    if (displayText.length() > maxQueuedText) { // Drop the oldest diagnostic characters first.
        displayText.remove(0, displayText.length() - maxQueuedText); // Retain the newest activity.
    }
}
} // namespace

void slaveUartBegin() {
    Serial1.setRxBufferSize(2048);              // Absorb bursts of keyboard and controller reports.
    Serial1.begin(DOLL_SLAVE_UART_BAUD, SERIAL_8N1,
                  DOLL_SLAVE_UART_RX_PIN, DOLL_SLAVE_UART_TX_PIN); // Route UART1 to the HY2.0 connector.
    Serial.printf("[uart1] RX GPIO%d, TX GPIO%d, %d 8N1\n",
                  DOLL_SLAVE_UART_RX_PIN, DOLL_SLAVE_UART_TX_PIN,
                  DOLL_SLAVE_UART_BAUD);        // Print the wiring source of truth at boot.
}

void slaveUartPump() {
    while (Serial1.available() > 0) {           // Drain DS-Slave without waiting for a full line.
        const int value = Serial1.read();       // Read one raw keyboard/protocol byte.
        if (value < 0) {                        // Guard against an empty UART race.
            break;                              // Try again on the next loop iteration.
        }
        const uint8_t byte = static_cast<uint8_t>(value); // Preserve all eight data bits.
        Serial.write(byte);                     // Mirror traffic to USB for early hardware debugging.
        appendDisplayByte(byte);                // Also expose activity on the CrowPanel itself.
        ++receivedBytes;                        // Update the diagnostic receive counter.
    }

    while (Serial.available() > 0) {            // Treat USB console input as a temporary UART bridge.
        const int value = Serial.read();        // Read one byte typed in the host serial monitor.
        if (value < 0) {                        // Guard against an empty console race.
            break;                              // Try again after the next scheduler pass.
        }
        Serial1.write(static_cast<uint8_t>(value)); // Forward commands such as STATUS to DS-Slave.
        ++transmittedBytes;                     // Update the diagnostic transmit counter.
    }
}

uint32_t slaveUartRxCount() {
    return receivedBytes;                       // Expose the current receive count to the UI.
}

uint32_t slaveUartTxCount() {
    return transmittedBytes;                    // Expose the current transmit count to the UI.
}

String slaveUartTakeDisplayText() {
    String pending = displayText;               // Copy pending activity before clearing the producer queue.
    displayText = "";                           // Ensure each received byte is appended to the UI only once.
    return pending;                             // Give the UI ownership of this update batch.
}
