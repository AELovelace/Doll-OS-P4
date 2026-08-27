# Third-party notices

`firmware/DollOS_P4/BoardPins.h` and `DollPanel.h` retain hardware facts from
Elecrow's official CrowPanel Advance ESP32-P4 7.0-inch V1.1 examples, first
integrated on 2026-08-26. Their pin map and panel timings (`LCD_CLK_MHZ`, the
H/V porch values, and the MIPI lane count and rate) are the V1.1 hardware
description this port configures LovyanGFX from.

Source: <https://github.com/Elecrow-RD/CrowPanel-Advanced-7inch-ESP32-P4-HMI-AI-Display-1024x600-IPS-Touch-Screen/tree/master/example/V1.1/Arduino_Code/Lesson07-Turn_on_the_screen>

The rest of that example — Espressif's `esp_panel_*` configuration headers and
the LVGL v8 port layer — was removed once the port moved to LovyanGFX.

LovyanGFX is used under its upstream FreeBSD licence. Its EK79007 initialization
sequence is derived from Espressif's `esp_lcd_ek79007` component (Apache-2.0),
as noted in that driver's own header.

ArduinoJson 7.4.2 is used under the MIT licence.

ESP32Ping 1.6 is used under the GNU Lesser General Public License 2.1. esp32ARP
0.1.3 is used under the GNU General Public License 3.0. They provide the ICMP
and ARP implementations behind the ported `ping`, `ip scan`, and `ip arp`
commands.
