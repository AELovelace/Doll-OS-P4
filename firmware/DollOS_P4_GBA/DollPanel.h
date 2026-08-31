#pragma once

// CrowPanel Advance ESP32-P4 7.0-inch V1.1 as a LovyanGFX device.
//
// Doll-OS renders its terminal with LGFX_Sprite (see DOLL-OS/terminal.ino), so the
// P4 port drives this panel through LovyanGFX directly rather than through LVGL.
// The emulator image configures only Bus_DSI and Panel_EK79007. Touch is
// intentionally absent; all controls arrive through the DS-Slave UART.

#include <LovyanGFX.hpp>

#if !defined(CONFIG_IDF_TARGET_ESP32P4)
#error "Doll-OS P4 targets the ESP32-P4 only. Select an ESP32P4 board before building."
#endif

#include <lgfx/v1/platforms/esp32p4/Bus_DSI.hpp>
#include <lgfx/v1/platforms/esp32p4/Panel_EK79007.hpp>

#include "BoardPins.h"

class DollPanel : public lgfx::LGFX_Device {
    lgfx::Bus_DSI       _bus;    // Owns the MIPI-DSI host and the 2.5 V D-PHY regulator.
    lgfx::Panel_EK79007 _panel;  // Applies the EK79007AD vendor initialization sequence.
    lgfx::Light_PWM     _light;  // Drives the backlight through LEDC so brightness is adjustable.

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

        setPanel(&_panel);                          // Hand the assembled panel to LGFX_Device.
    }
};
