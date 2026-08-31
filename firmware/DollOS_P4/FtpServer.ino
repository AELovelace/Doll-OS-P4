//   FtpServer.ino
//   exposes the mounted onboard SD card over FTP. Ported from DS after the V1.1
//   SDMMC wiring was identified and Storage.ino gained a real /sd backend.
//
//   The service is opt-in and cooperative: `ftp on` starts it, ftpService() advances
//   one non-blocking state-machine tick from loop()/long-running UI paths, and `ftp
//   off` tears it down. SimpleFTPServer is configured for STORAGE_SD_MMC by
//   ps/setup-toolchain.ps1; Storage.ino safely mounts that facade without invoking
//   the generic ESP32-P4 board profile's incorrect GPIO45 SD-power definition.
//
//   FTP is plaintext and intended only for a trusted LAN. Credentials are deliberately
//   blank in source. Set them in LittleFS with `settings set ftp.user ...` and
//   `settings set ftp.pass ...` before enabling the server.
#include <Arduino.h>
#include <SimpleFTPServer.h>
#include <esp_heap_caps.h>
#include <new>

#if DEFAULT_STORAGE_TYPE_ESP32 != STORAGE_SD_MMC
#error "SimpleFTPServer must use STORAGE_SD_MMC; run ps/setup-toolchain.ps1 before building."
#endif

static FtpServer* ftpSrv = nullptr;
static bool ftpActive = false;
static const uint32_t FTP_SERVICE_INTERVAL_MS = 4;
static uint32_t ftpLastServiceAt = 0;

// FtpServer retains these pointers rather than copying them, so their String storage
// must outlive the running server.
static String ftpUser;
static String ftpPass;

static bool ftpCredentialUsable(const String& value) {
    return value.length() > 0 && value.length() < FTP_CRED_SIZE;
}

static bool ftpEnsureServer() {
    if (ftpSrv != nullptr) {
        return true;
    }

    //FtpServer embeds NetworkClient objects whose shared receive-buffer ownership is
    //mutated while a data socket closes. Keep that state in internal RAM: forcing the
    //whole C++ object into PSRAM corrupted its receive-buffer pointer during STOR and
    //made NetworkClient::stop() pass a non-heap address to free(). The general heap's
    //4KB threshold only *prefers* internal RAM and may fall back to PSRAM, so require
    //the capability here and fail cleanly if no internal block is available.
    void* storage = heap_caps_malloc(
        sizeof(FtpServer), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (storage == nullptr) {
        return false;
    }
    ftpSrv = new (storage) FtpServer();
    Serial.printf("[heap] ftpServer: %u bytes -> internal RAM (required)\n",
                  (unsigned)sizeof(FtpServer));
    return ftpSrv != nullptr;
}

static void ftpReleaseServer() {
    if (ftpSrv == nullptr) {
        return;
    }
    ftpSrv->~FtpServer();
    heap_caps_free(ftpSrv);
    ftpSrv = nullptr;
}

void ftpService() {
    if (ftpActive && ftpSrv != nullptr) {
        const uint32_t now = millis();
        if ((uint32_t)(now - ftpLastServiceAt) >= FTP_SERVICE_INTERVAL_MS) {
            ftpLastServiceAt = now;
            ftpSrv->handleFTP();
        }
    }
    ledSetFtpActive(ftpActive);
}

static void ftpStart() {
    if (ftpActive) {
        outLine("ftp: already running", C_YELLOW);
        return;
    }
    if (!sdCardMounted) {
        outLine("ftp: SD card not mounted", C_RED);
        return;
    }

    ftpUser = settingsGet("ftp.user", FTP_USER);
    ftpPass = settingsGet("ftp.pass", FTP_PASS);
    if (!ftpCredentialUsable(ftpUser) || !ftpCredentialUsable(ftpPass)) {
        outLine("ftp: configure a 1-" + String(FTP_CRED_SIZE - 1) + " character user and password", C_RED);
        outLine("  settings set ftp.user <name>");
        outLine("  settings set ftp.pass <password>");
        return;
    }
    if (!wifiIsConnected()) {
        outLine("ftp: Wi-Fi is not connected", C_RED);
        return;
    }
    if (!ftpEnsureServer()) {
        outLine("ftp: not enough memory for server", C_RED);
        return;
    }

    ftpSrv->begin(ftpUser.c_str(), ftpPass.c_str());
    ftpLastServiceAt = millis() - FTP_SERVICE_INTERVAL_MS;
    ftpActive = true;
    ledSetFtpActive(true);

    outLine("FTP server on", C_GREEN);
    outLine("  ftp://" + WiFi.localIP().toString() + "/");
    outLine("  user: " + ftpUser + "   password: configured");
    outLine("  serving /sd -- use 'ftp off' to stop");
}

static void ftpStop() {
    if (!ftpActive) {
        outLine("ftp: not running", C_YELLOW);
        return;
    }
    ftpSrv->end();
    ftpActive = false;
    ftpReleaseServer();
    ledSetFtpActive(false);
    outLine("FTP server off");
}

static void ftpStatus() {
    if (!ftpActive) {
        outLine("FTP: off  ('ftp on' to start)");
        return;
    }
    outLine("FTP: on", C_GREEN);
    if (wifiIsConnected()) {
        outLine("  ftp://" + WiFi.localIP().toString() + "/");
    } else {
        outLine("  Wi-Fi disconnected; server is temporarily unreachable", C_YELLOW);
    }
    outLine("  user: " + ftpUser + "   password: configured");
}

void handleFtpCommand(const String parts[], int partCount) {
    String sub = (partCount > 1) ? parts[1] : "";
    sub.toLowerCase();

    if (sub == "on" || sub == "start") {
        ftpStart();
    } else if (sub == "off" || sub == "stop") {
        ftpStop();
    } else if (sub == "" || sub == "status") {
        ftpStatus();
    } else {
        outLine("Usage: ftp [on|off|status]");
    }
}
