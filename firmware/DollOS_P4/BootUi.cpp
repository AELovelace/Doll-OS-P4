#include "BootUi.h"

#include <lvgl.h>

#include "board_config.h"
#include "lvgl_v8_port.h"

namespace {
lv_obj_t *uartStatusLabel = nullptr;            // Display live UART byte counters.
lv_obj_t *terminalLabel = nullptr;              // Display recent keyboard/control traffic.
String terminalText;                            // Retain a bounded rolling terminal transcript.
uint32_t shownRxBytes = UINT32_MAX;             // Force a counter refresh on the first update.
uint32_t shownTxBytes = UINT32_MAX;             // Force a counter refresh on the first update.

void styleLabel(lv_obj_t *label, lv_color_t color, const lv_font_t *font) {
    lv_obj_set_style_text_color(label, color, LV_PART_MAIN); // Apply the requested foreground colour.
    lv_obj_set_style_text_font(label, font, LV_PART_MAIN);   // Apply a legible built-in Montserrat font.
    lv_obj_set_style_bg_opa(label, LV_OPA_TRANSP, LV_PART_MAIN); // Leave the terminal background visible.
}
} // namespace

void bootUiBegin() {
    if (!lvgl_port_lock(-1)) {                   // Serialize object creation with LVGL's render task.
        Serial.println("[ui] unable to lock LVGL"); // Keep a diagnostic path if the screen cannot update.
        return;                                  // Avoid modifying LVGL objects without the mutex.
    }

    lv_obj_t *screen = lv_scr_act();             // Use LVGL's active root screen.
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x08090D), LV_PART_MAIN); // Paint the Doll-OS dark background.
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, LV_PART_MAIN); // Make the background fully opaque.

    lv_obj_t *title = lv_label_create(screen);   // Create the primary product title.
    lv_label_set_text(title, "DOLL-OS // P4 BRING-UP"); // Mark this as the hardware-port milestone build.
    styleLabel(title, lv_color_hex(0xFF5FB7), &lv_font_montserrat_40); // Use Doll-OS pink for the title.
    lv_obj_set_pos(title, 32, 24);               // Place the title at the upper-left safe margin.

    lv_obj_t *boardLabel = lv_label_create(screen); // Create the immutable board identification line.
    lv_label_set_text_fmt(boardLabel, "%s  |  1024x600 MIPI-DSI", DOLL_BOARD_NAME); // Show exact target/revision.
    styleLabel(boardLabel, lv_color_hex(0xB9C0CE), &lv_font_montserrat_20); // Use a subdued metadata colour.
    lv_obj_set_pos(boardLabel, 34, 82);          // Align metadata underneath the title.

    lv_obj_t *readyLabel = lv_label_create(screen); // Create the display success marker.
    lv_label_set_text(readyLabel, "DISPLAY  OK    TOUCH  ONLINE"); // Prove the panel path reached the UI layer.
    styleLabel(readyLabel, lv_color_hex(0x72F1B8), &lv_font_montserrat_24); // Use green for working hardware.
    lv_obj_set_pos(readyLabel, 34, 126);         // Keep status visually separate from metadata.

    uartStatusLabel = lv_label_create(screen);   // Create the live UART status line.
    styleLabel(uartStatusLabel, lv_color_hex(0xF8E16C), &lv_font_montserrat_20); // Use yellow for pending I/O.
    lv_obj_set_pos(uartStatusLabel, 34, 174);    // Place it above the terminal activity box.

    lv_obj_t *terminalBox = lv_obj_create(screen); // Create a framed area for received DS-Slave traffic.
    lv_obj_set_size(terminalBox, 956, 330);      // Fill the lower screen while retaining a safe margin.
    lv_obj_set_pos(terminalBox, 34, 220);        // Anchor the activity box below hardware status.
    lv_obj_set_style_bg_color(terminalBox, lv_color_hex(0x11151D), LV_PART_MAIN); // Use a raised dark panel.
    lv_obj_set_style_bg_opa(terminalBox, LV_OPA_COVER, LV_PART_MAIN); // Hide content beneath the panel.
    lv_obj_set_style_border_color(terminalBox, lv_color_hex(0x3C4558), LV_PART_MAIN); // Define the boundary.
    lv_obj_set_style_border_width(terminalBox, 2, LV_PART_MAIN); // Keep the terminal boundary crisp.
    lv_obj_set_style_radius(terminalBox, 8, LV_PART_MAIN); // Slightly soften the diagnostic panel.
    lv_obj_clear_flag(terminalBox, LV_OBJ_FLAG_SCROLLABLE); // Keep the bring-up transcript fixed in place.

    terminalLabel = lv_label_create(terminalBox); // Create the rolling transcript label inside the panel.
    lv_label_set_text(terminalLabel, "Waiting for DS-Slave keyboard bytes on UART1..."); // Explain the idle state.
    lv_label_set_long_mode(terminalLabel, LV_LABEL_LONG_WRAP); // Wrap long control sequences inside the panel.
    lv_obj_set_width(terminalLabel, 916);        // Leave padding on both sides of the panel.
    styleLabel(terminalLabel, lv_color_hex(0xDDE3EE), &lv_font_montserrat_20); // Use high-contrast terminal text.
    lv_obj_align(terminalLabel, LV_ALIGN_TOP_LEFT, 0, 0); // Begin the transcript at the panel's padded origin.

    lvgl_port_unlock();                         // Allow LVGL's task to render the completed screen.
    bootUiUpdate(0, 0, "");                     // Populate the first UART counter values.
}

void bootUiUpdate(uint32_t rxBytes, uint32_t txBytes, const String &newText) {
    if ((uartStatusLabel == nullptr) || (terminalLabel == nullptr)) { // Wait until object creation succeeds.
        return;                                  // Ignore early traffic instead of dereferencing null labels.
    }
    if (newText.length() > 0) {                  // Append only when the UART pump supplied fresh text.
        terminalText += newText;                 // Extend the rolling on-screen transcript.
        constexpr size_t maxTerminalChars = 900; // Bound heap use and label rendering time.
        if (terminalText.length() > maxTerminalChars) { // Trim old traffic once the buffer fills.
            terminalText.remove(0, terminalText.length() - maxTerminalChars); // Preserve newest bytes.
        }
    }

    const bool countersChanged = (rxBytes != shownRxBytes) || (txBytes != shownTxBytes); // Avoid needless redraws.
    if (!countersChanged && newText.length() == 0) { // Skip LVGL locking when nothing visible changed.
        return;                                  // Keep the main UART pump responsive.
    }
    if (!lvgl_port_lock(20)) {                   // Wait briefly without stalling serial traffic indefinitely.
        return;                                  // Retry the same visible state on a later loop.
    }

    lv_label_set_text_fmt(uartStatusLabel,
                          "UART1  RX GPIO48 <- SLAVE GPIO17  [%lu bytes]    "
                          "TX GPIO47 -> SLAVE GPIO18  [%lu bytes]",
                          static_cast<unsigned long>(rxBytes),
                          static_cast<unsigned long>(txBytes)); // Keep physical wiring visible during testing.
    if (newText.length() > 0) {                  // Replace terminal text only when its backing buffer changed.
        lv_label_set_text(terminalLabel, terminalText.c_str()); // Render the newest bounded transcript.
    }
    shownRxBytes = rxBytes;                      // Record the values now visible on screen.
    shownTxBytes = txBytes;                      // Record the values now visible on screen.
    lvgl_port_unlock();                          // Release LVGL for its render task.
}
