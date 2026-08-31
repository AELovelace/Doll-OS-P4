#include "P4Platform.h"

#include <Arduino.h>
#include <esp_err.h>
#include <esp_ldo_regulator.h>

//Builds default to upside-down landscape; ps/build.ps1 can override this in degrees.
#ifndef DOLL_SCREEN_ROTATION
#define DOLL_SCREEN_ROTATION 180
#endif

#if DOLL_SCREEN_ROTATION != 0 && DOLL_SCREEN_ROTATION != 180
#error "DOLL_SCREEN_ROTATION must be 0 or 180 so the UI remains 1024x600."
#endif

DollPanel display;                              // Constructed at startup; init happens in p4PlatformBegin().

namespace {
esp_ldo_channel_handle_t touchLdo = nullptr;    // Hold ownership of the 3.3 V touch pull-up rail.
constexpr uint8_t displayRotation = DOLL_SCREEN_ROTATION == 180 ? 2 : 0; // Convert degrees to LovyanGFX quarter-turns.

// The 2.5 V MIPI D-PHY rail on LDO3 is acquired by lgfx::Bus_DSI during display.init(),
// so this layer only powers the rail LovyanGFX does not manage itself.
bool acquireLdo(int channel, int millivolts, esp_ldo_channel_handle_t *handle) {
    const esp_ldo_channel_config_t config = {   // Describe one ESP32-P4 internal LDO channel.
        .chan_id = channel,                     // Select the board-wired regulator channel.
        .voltage_mv = millivolts,               // Request the voltage required by the attached peripheral.
        .flags = {},                            // Use fixed-voltage, software-owned defaults.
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
    if (!acquireLdo(4, 3300, &touchLdo)) {      // LDO4 supplies the GT911 I2C pull-up domain.
        return false;                           // Do not start touch with an unpowered bus.
    }

    if (!display.init()) {                      // Start the DSI host, EK79007, backlight, and GT911 together.
        Serial.println("[display] LovyanGFX init failed"); // Keep failure visible over USB serial.
        return false;                           // Leave setup in a safe halted state.
    }

    display.setRotation(displayRotation);       // Rotate the framebuffer and GT911 touch coordinates together.
    Serial.printf("[display] rotation %d degrees\n", DOLL_SCREEN_ROTATION); // Report the selected build orientation.
    display.setBrightness(255);                 // Bring the backlight up only once there is a valid framebuffer.

    return true;                                // The UI layer can now safely draw.
}
