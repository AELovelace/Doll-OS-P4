//   config.h
//   build-time configuration for the CrowPanel ESP32-P4 port of DOLL-OS.
//
//   DS's config.h carries Wi-Fi, FTP and MQTT settings. None of those mean anything
//   until the ESP32-C6 link is up (Phase 6), so this file is deliberately near-empty
//   rather than pre-populated with values nothing reads. It exists now so
//   DollOS_P4.ino's include list matches DS's and Phase 6 is an edit, not a new file.
#pragma once

//   Phase 6 -- Wi-Fi over the onboard ESP32-C6 (ESP-Hosted):
//     STA_DEFAULT_SSID / STA_DEFAULT_PASSWORD, first-boot defaults only
//     FTP_USER / FTP_PASS
//     MOTOKO_DEFAULT_BROKER / MOTOKO_DEFAULT_PORT / MOTOKO_CLIENT_ID
//     TELNET_PORT
