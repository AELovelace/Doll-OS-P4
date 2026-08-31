# Third-party notices

`firmware/DollOS_P4/BoardPins.h` and `DollPanel.h` retain hardware facts from
Elecrow's official CrowPanel Advance ESP32-P4 7.0-inch V1.1 examples, first
integrated on 2026-08-26. Their pin map and panel timings (`LCD_CLK_MHZ`, the
H/V porch values, and the MIPI lane count and rate) are the V1.1 hardware
description this port configures LovyanGFX from.

Source: <https://github.com/Elecrow-RD/CrowPanel-Advanced-7inch-ESP32-P4-HMI-AI-Display-1024x600-IPS-Touch-Screen/tree/master/example/V1.1/Arduino_Code/Lesson07-Turn_on_the_screen>

The V1.1 onboard microSD pin map and conservative bus settings in `BoardPins.h`
and `Storage.ino` come from Elecrow's Arduino/IDF SD-card example and are
corroborated by the V1.1 Eagle schematic: 1-bit SDMMC on GPIO43 CLK, GPIO44 CMD,
and GPIO39 D0, limited to 10 MHz with internal pull-ups and no auto-format.

Source: <https://github.com/Elecrow-RD/CrowPanel-Advanced-7inch-ESP32-P4-HMI-AI-Display-1024x600-IPS-Touch-Screen/tree/master/example/V1.1/Arduino_Code/Lesson08-SD_Card_File_Reading>

The V1.1 audio map in `BoardPins.h` and the active-low amplifier control in
`src/AudioHardware.cpp` come from Elecrow's repository README and V1.1 Eagle
schematic: GPIO21 LRCLK, GPIO22 BCLK, GPIO23 serial data, and GPIO30 control,
feeding two NS4168 digital amplifiers. The schematic's ES8311 and ES7210 parts
are marked NC, so this port does not treat them as fitted output hardware.

Source: <https://github.com/Elecrow-RD/CrowPanel-Advanced-7inch-ESP32-P4-HMI-AI-Display-1024x600-IPS-Touch-Screen/blob/master/readme.md>

Schematic: <https://github.com/Elecrow-RD/CrowPanel-Advanced-7inch-ESP32-P4-HMI-AI-Display-1024x600-IPS-Touch-Screen/blob/master/Eagle_SCH%26PCB/1.1/ESP32-P4%20Display%207.0%20inch%20V1.1.sch>

The rest of that example — Espressif's `esp_panel_*` configuration headers and
the LVGL v8 port layer — was removed once the port moved to LovyanGFX.

LovyanGFX is used under its upstream FreeBSD licence. Its EK79007 initialization
sequence is derived from Espressif's `esp_lcd_ek79007` component (Apache-2.0),
as noted in that driver's own header.

ArduinoJson 7.4.3 is used under the MIT licence.

ESP32Ping 1.6 is used under the GNU Lesser General Public License 2.1. esp32ARP
0.1.3 is used under the GNU General Public License 3.0. They provide the ICMP
and ARP implementations behind the ported `ping`, `ip scan`, and `ip arp`
commands.

LibSSH-ESP32 5.8.0 is used under the GNU Lesser General Public License 2.1. It
provides the protocol and cryptographic implementation behind the outbound
`ssh` command.

PubSubClient 2.8 is used under the MIT licence. It provides Motoko's MQTT
transport.

SimpleFTPServer 3.0.2 is used under the MIT licence. It provides the cooperative,
opt-in FTP service for the mounted SD card.

ESP32-audioI2S-master 3.4.4 is used under the GNU General Public License 3.0. It
provides stream and local-file decoding for the `radio` and `music` commands.

The `gb` command vendors the gnuboy core from `ducalex/retro-go` at commit
`4ced120669750ca7228fd0414211430c1d923166`, under the GNU General Public
License 2.0. The upstream credits, complete GPLv2 text, source provenance, and
local patch notes are retained in
`firmware/DollOS_P4/src/emulator/gnuboy/{CREDITS,COPYING,VENDORED.md}`.

The `gba` command's dedicated image vendors the gpSP-derived core from
`x213212/gba-p4` at commit `03aeeb07d026fe3138e8cf906e42fb14d00e48b7`,
under the GNU General Public License 2.0. Upstream provenance, port notes, and
the complete license text are retained in
`firmware/DollOS_P4_GBA/src/emulator/gpsp/{DOLL_OS_PORT.md,COPYING}`. The
CrowPanel host reuses the no-JIT ESP32-P4 interpreter and predecode work from
the DOLL-OS Tab5 port while replacing Tab5 display, storage, input, and audio
hardware adapters.
