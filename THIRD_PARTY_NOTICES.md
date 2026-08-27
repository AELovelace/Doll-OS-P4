# Third-party notices

`firmware/DollOS_P4/board_config.h` was copied from Elecrow's official CrowPanel
Advance ESP32-P4 7.0-inch V1.1 `Lesson07-Turn_on_the_screen` Arduino example on
2026-08-26, then extended with Doll-OS UART data. Its pin map and panel timings
(`LCD_CLK_MHZ`, the H/V porch values, and the MIPI lane count and rate) remain
the authoritative V1.1 hardware description this port configures LovyanGFX from.

Source: <https://github.com/Elecrow-RD/CrowPanel-Advanced-7inch-ESP32-P4-HMI-AI-Display-1024x600-IPS-Touch-Screen/tree/master/example/V1.1/Arduino_Code/Lesson07-Turn_on_the_screen>

The rest of that example — Espressif's `esp_panel_*` configuration headers and
the LVGL v8 port layer — was removed once the port moved to LovyanGFX.

LovyanGFX is used under its upstream FreeBSD licence. Its EK79007 initialization
sequence is derived from Espressif's `esp_lcd_ek79007` component (Apache-2.0),
as noted in that driver's own header.
