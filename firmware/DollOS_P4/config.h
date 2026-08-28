//   config.h
//   build-time configuration for the CrowPanel ESP32-P4 port of DOLL-OS.
//
//   Network features take deployment-specific values from the settings store.
//   Source defaults remain blank for credentials and service hosts so a build never
//   publishes secrets or exposes a freshly flashed board with a known login.
#pragma once

//   Inbound shell port. Kept as a named constant so this file stays aligned with
//   DS and a future port change does not require touching shared global state.
const uint16_t TELNET_PORT = 23;

//Optional first-boot fallback. Leave blank in source; provision credentials with
//`wifi manager` or `wifi save` so secrets remain in LittleFS instead of Git.
const char* STA_DEFAULT_SSID = "";
const char* STA_DEFAULT_PASSWORD = "";

//FTP is plaintext and must be explicitly provisioned into LittleFS before use:
//  settings set ftp.user <name>
//  settings set ftp.pass <password>
//Blank source defaults prevent a freshly flashed board from exposing a known login.
const char* FTP_USER = "";
const char* FTP_PASS = "";

//Motoko has no source-controlled site broker. Supply one as `motoko <host>` or
//persist it with `settings set motoko.broker <host>`.
const char* MOTOKO_DEFAULT_BROKER = "";
const int MOTOKO_DEFAULT_PORT = 1883;
const char* MOTOKO_CLIENT_ID = "MOTOKO-DOLL-OS-P4";

//Radio defaults are public endpoints from DS; both can be overridden without a
//rebuild through `settings set radio.url ...` and `radio.directory_url ...`.
const char* RADIO_DEFAULT_URL = "https://sadgirlsclub.wtf/rr/sgc";
const char* RADIO_DIRECTORY_URL = "https://sadgirlsclub.wtf/rr/healthz";
const int RADIO_DEFAULT_VOLUME = 12;

//ASUKA talks directly to a raw llama.cpp-compatible chat-completions endpoint.
//Keep every deployment-specific host and API key out of source; provision them with
//`settings set asuka.*` or pass the LLM host/port to the command at runtime.
const char* ASUKA_DEFAULT_LLM_HOST = "";
const uint16_t ASUKA_DEFAULT_LLM_PORT = 9090;
const char* ASUKA_DEFAULT_LLM_PATH = "/v1/chat/completions";
const char* ASUKA_BRAVE_SEARCH_URL = "https://api.search.brave.com/res/v1/web/search";
const char* ASUKA_BRAVE_API_KEY = "";
const char* ASUKA_OPENWEATHER_WEATHER_URL = "https://api.openweathermap.org/data/2.5/weather";
const char* ASUKA_OPENWEATHER_API_KEY = "";
const char* ASUKA_OPENWEATHER_LOCATION_LABEL = "";
const double ASUKA_OPENWEATHER_LAT = 0.0;
const double ASUKA_OPENWEATHER_LON = 0.0;
const char* ASUKA_DEVICE_TIME_ZONE = "UTC0";
const char* ASUKA_NTP_SERVER_PRIMARY = "pool.ntp.org";
const char* ASUKA_NTP_SERVER_SECONDARY = "time.nist.gov";
const char* ASUKA_SYSTEM_PROMPT =
    "You are ASUKA, a concise local assistant running through DOLL-OS.";
const char* ASUKA_CLASSIFIER_PROMPT =
    "You are ASUKA's tool-selection pass running on DOLL-OS. If the user's request needs live information, weather, a page, URL inspection, or the current date/time, respond with only one JSON object and no markdown. For current web search, use exactly {\"tool\":\"brave_search\",\"arguments\":{\"query\":\"...\",\"count\":5}}. For current weather at the configured location, use exactly {\"tool\":\"openweather_current\",\"arguments\":{\"units\":\"metric\"}} or {\"tool\":\"openweather_current\",\"arguments\":{\"units\":\"imperial\"}}. For reading a specific URL, use exactly {\"tool\":\"fetch_url\",\"arguments\":{\"url\":\"https://...\",\"max_chars\":4000}}. For current local date/time, use exactly {\"tool\":\"current_datetime\",\"arguments\":{}}. If no live tool is needed, answer normally.";
