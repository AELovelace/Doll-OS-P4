#include "P4Platform.h"

#include <Arduino.h>
#include <esp_err.h>
#include <esp_ldo_regulator.h>

#include "ESP_Panel_Library.h"
#include "lvgl_v8_port.h"

using esp_panel::board::Board;

namespace {
Board *panelBoard = nullptr;                    // Keep the panel object alive for the lifetime of Doll-OS.
esp_ldo_channel_handle_t dsiLdo = nullptr;      // Hold ownership of the 2.5 V MIPI D-PHY rail.
esp_ldo_channel_handle_t touchLdo = nullptr;    // Hold ownership of the 3.3 V touch pull-up rail.

bool acquireLdo(int channel, int millivolts, esp_ldo_channel_handle_t *handle) {
    const esp_ldo_channel_config_t config = {   // Describe one ESP32-P4 internal LDO channel.
        .chan_id = channel,                     // Select the board-wired regulator channel.
        .voltage_mv = millivolts,               // Request the voltage required by the attached peripheral.
    };

    const esp_err_t result = esp_ldo_acquire_channel(&config, handle); // Enable the rail and retain its handle.
    if (result != ESP_OK) {                     // Report regulator failures before panel initialization.
        Serial.printf("[display] LDO%d at %dmV failed: %s\n", channel, millivolts,
                      esp_err_to_name(result));  // Include the IDF error name for troubleshooting.
        return false;                           // Prevent a likely-corrupt panel start.
    }
    return true;                                // Tell the caller that the rail is stable.
}
} // namespace

bool p4PlatformBegin() {
    if (!acquireLdo(3, 2500, &dsiLdo)) {        // LDO3 powers the ESP32-P4 MIPI D-PHY.
        return false;                           // Do not initialize MIPI without its PHY supply.
    }
    if (!acquireLdo(4, 3300, &touchLdo)) {      // LDO4 supplies the GT911 I2C pull-up domain.
        return false;                           // Do not start touch with an unpowered bus.
    }

    panelBoard = new Board();                   // Build the board from Elecrow's V1.1 custom configuration.
    if ((panelBoard == nullptr) || !panelBoard->init()) { // Allocate and initialize EK79007/GT911 drivers.
        Serial.println("[display] panel init failed");   // Keep failure visible over USB serial.
        return false;                           // Leave setup in a safe halted state.
    }

#if LVGL_PORT_AVOID_TEARING_MODE
    panelBoard->getLCD()->configFrameBufferNumber(LVGL_PORT_DISP_BUFFER_NUM); // Match LCD buffers to the LVGL port.
#endif

    if (!panelBoard->begin()) {                 // Start the MIPI panel, backlight, and touch controller.
        Serial.println("[display] panel begin failed");  // Distinguish bus start from object initialization.
        return false;                           // Avoid starting LVGL against a failed LCD.
    }
    if (!lvgl_port_init(panelBoard->getLCD(), panelBoard->getTouch())) { // Bind LVGL to display and touch.
        Serial.println("[display] LVGL port init failed"); // Identify the final bring-up boundary.
        return false;                           // Prevent UI calls without a working LVGL task.
    }

    return true;                                // The UI layer can now safely create objects.
}
