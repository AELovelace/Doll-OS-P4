#pragma once

// CrowPanel Advance ESP32-P4 7.0-inch V1.1 as a LovyanGFX device.
//
// Doll-OS renders its terminal with LGFX_Sprite (see DOLL-OS/terminal.ino), so the
// P4 port drives this panel through LovyanGFX directly rather than through LVGL.
// LovyanGFX ships native ESP32-P4 support for all three parts of this board:
// Bus_DSI for the MIPI host, Panel_EK79007 for the LCD controller, and
// Touch_GT911 for the digitiser.

#include <LovyanGFX.hpp>

#if !defined(CONFIG_IDF_TARGET_ESP32P4)
#error "Doll-OS P4 targets the ESP32-P4 only. Select an ESP32P4 board before building."
#endif

#include <lgfx/v1/platforms/esp32p4/Bus_DSI.hpp>
#include <lgfx/v1/platforms/esp32p4/Panel_EK79007.hpp>
#include <lgfx/v1/touch/Touch_GT911.hpp>

#include "BoardPins.h"

class DollPanel : public lgfx::LGFX_Device {
    lgfx::Bus_DSI       _bus;    // Owns the MIPI-DSI host and the 2.5 V D-PHY regulator.
    lgfx::Panel_EK79007 _panel;  // Applies the EK79007AD vendor initialization sequence.
    lgfx::Light_PWM     _light;  // Drives the backlight through LEDC so brightness is adjustable.
    lgfx::Touch_GT911   _touch;  // Reads the capacitive digitiser over I2C.

public:
    DollPanel() {
        {
            auto cfg = _bus.config();
            cfg.lane_num = MIPI_LANE_NUM;                       // V1.1 wires the EK79007 for two MIPI data lanes.
            cfg.lane_mbps = MIPI_LANE_MBPS;                   // Per-lane bit rate Elecrow validated for this panel.
            cfg.ldo_chan_id = 3;                    // LDO3 is the ESP32-P4 channel feeding the MIPI D-PHY.
            cfg.ldo_voltage_mv = 2500;              // D-PHY rail voltage required by the P4 datasheet.
            _bus.config(cfg);                       // Bus_DSI acquires this rail itself during init().
            _panel.setBus(&_bus);                   // Bind the controller to the DSI host.
        }

        {
            auto cfg = _panel.config();
            cfg.pin_rst = DOLL_DISPLAY_RESET_PIN;             // Allow a hardware reset before the init sequence runs.
            cfg.memory_width = PANEL_WIDTH;              // The EK79007 addresses exactly the visible width.
            cfg.memory_height = PANEL_HEIGHT;             // The EK79007 addresses exactly the visible height.
            cfg.panel_width = PANEL_WIDTH;               // 1024 visible columns.
            cfg.panel_height = PANEL_HEIGHT;              // 600 visible rows.
            cfg.readable = false;                   // DPI framebuffer panels are written, never read back.
            _panel.config(cfg);
        }

        {
            auto cfg = _panel.config_detail();
            cfg.dpi_freq_mhz = LCD_CLK_MHZ;         // Pixel clock shared with the porch timings below.
            cfg.hsync_pulse_width = LCD_HPW;        // Horizontal sync width from the V1.1 timing table.
            cfg.hsync_back_porch = LCD_HBP;         // Horizontal back porch from the V1.1 timing table.
            cfg.hsync_front_porch = LCD_HFP;        // Horizontal front porch from the V1.1 timing table.
            cfg.vsync_pulse_width = LCD_VPW;        // Vertical sync width from the V1.1 timing table.
            cfg.vsync_back_porch = LCD_VBP;         // Vertical back porch from the V1.1 timing table.
            cfg.vsync_front_porch = LCD_VFP;        // Vertical front porch from the V1.1 timing table.
            _panel.config_detail(cfg);              // Panel_DSI allocates the framebuffer from PSRAM itself.
        }

        {
            auto cfg = _light.config();
            cfg.pin_bl = DOLL_DISPLAY_BACKLIGHT_PIN;           // Backlight enable/PWM pin on V1.1.
            cfg.freq = DOLL_DISPLAY_BACKLIGHT_HZ;               // Keep PWM well above the audible and visible flicker range.
            cfg.invert = (DOLL_DISPLAY_BACKLIGHT_ON_LEVEL == 0);    // Track the board's active level rather than assuming it.
            _light.config(cfg);
            _panel.setLight(&_light);               // Route setBrightness() through the LEDC channel.
        }

        {
            auto cfg = _touch.config();
            cfg.i2c_port = 0;                       // GT911 sits on I2C0 alongside nothing else Doll-OS uses.
            cfg.pin_scl = I2C_SCL_PIN;             // GPIO46 per board_config.h.
            cfg.pin_sda = I2C_SDA_PIN;             // GPIO45 per board_config.h.
            cfg.pin_int = TOUCH_INT_PIN;           // GPIO42; also selects the GT911 address during reset.
            cfg.pin_rst = TOUCH_RESET_PIN;           // GPIO40 releases the controller from reset.
            cfg.freq = 400000;                      // GT911 supports fast-mode I2C; keeps polling cheap.
            cfg.bus_shared = false;                 // Touch is on I2C while the panel is on DSI, so no arbitration.
            cfg.x_min = 0;                          // GT911 reports screen coordinates directly, not raw ADC.
            cfg.x_max = PANEL_WIDTH - 1;                 // Report 0..1023 across the panel.
            cfg.y_min = 0;                          // GT911 reports screen coordinates directly, not raw ADC.
            cfg.y_max = PANEL_HEIGHT - 1;                 // Report 0..599 down the panel.
            _touch.config(cfg);
            _panel.setTouch(&_touch);               // Let getTouch() resolve through the panel.
        }

        setPanel(&_panel);                          // Hand the assembled panel to LGFX_Device.
    }
};
