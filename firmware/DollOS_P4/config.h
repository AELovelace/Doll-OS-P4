//   config.h
//   build-time configuration for the CrowPanel ESP32-P4 port of DOLL-OS.
//
//   DS's config.h carries Wi-Fi, FTP and MQTT settings. None of those mean anything
//   until the ESP32-C6 link is up (Phase 6), so this file is deliberately near-empty
//   rather than pre-populated with values nothing reads. It exists now so
//   DollOS_P4.ino's include list matches DS's and Phase 6 is an edit, not a new file.
#pragma once

//   Inbound shell port. Kept as a named constant so this file stays aligned with
//   DS and a future port change does not require touching shared global state.
const uint16_t TELNET_PORT = 23;

//Optional first-boot fallback. Leave blank in source; provision credentials with
//`wifi manager` or `wifi save` so secrets remain in LittleFS instead of Git.
const char* STA_DEFAULT_SSID = "";
const char* STA_DEFAULT_PASSWORD = "";

//   Later Phase 6 services add their own settings here:
//     FTP_USER / FTP_PASS
//     MOTOKO_DEFAULT_BROKER / MOTOKO_DEFAULT_PORT / MOTOKO_CLIENT_ID
