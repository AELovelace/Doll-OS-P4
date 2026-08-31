// Minimal ota_1 image for Game Boy Advance emulation on CrowPanel P4 V1.1.
// It intentionally starts no shell, LittleFS, Wi-Fi/C6, telnet, FTP, radio,
// Dapper, or original Game Boy services.

#include <Arduino.h>
#include <FS.h>
#include <SD_MMC.h>
#include <esp_err.h>
#include <esp_heap_caps.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <esp_vfs_fat.h>
#include <sdmmc_cmd.h>
#include <driver/sdmmc_host.h>
#include <hal/axi_icm_ll.h>

#include "BoardPins.h"
#include "DollPanel.h"
#include "src/AudioHardware.h"
#include "src/EmulatorBoot.h"

constexpr int DISPLAY_WIDTH = PANEL_WIDTH;
constexpr int DISPLAY_HEIGHT = PANEL_HEIGHT;
constexpr int DISPLAY_TEXT_SIZE = 2;
constexpr int RADIO_VOLUME_MAX = 21;
constexpr int C_RESET = 0;
constexpr int C_WHITE = 37;
constexpr int C_RED = 31;
constexpr int C_GREEN = 32;
constexpr int C_YELLOW = 33;
constexpr int C_CYAN = 36;

DollPanel display;
auto& tft = display;
LGFX_Sprite frameSprite(&display); // Only satisfies dormant shell-side helpers.
bool displayDirty = false;
bool dappCanvasActive = false;
bool sdCardMounted = false;
String cwd = "/";
const String SD_MOUNT = "/sd";
String currentCommand;

enum LineInputResult { LINE_NO_INPUT, LINE_EDITING, LINE_SUBMITTED };
enum UserEscState { UESC_NONE, UESC_GOT_ESC, UESC_GOT_CSI };
struct LineEditState {
    UserEscState escState = UESC_NONE;
    String escParams;
    bool lastByteWasCR = false;
};
struct RoutedPath {
    fs::FS* fs;
    String realPath;
    bool isSd;
};

namespace {
HardwareSerial gbaControllerUart(1);
sdmmc_card_t* gbaSdCard = nullptr;
int gbaVolume = 12;
bool gbaDisplayReady = false;

bool gbaStartDisplay() {
    if (!display.init()) return false;
    axi_icm_ll_set_dw_gdma_qos_arbiter_prio(0, 0, 15);
    axi_icm_ll_set_dw_gdma_qos_arbiter_prio(1, 0, 15);
    axi_icm_ll_set_cpu_qos_arbiter_prio(14, 14);
#if DOLL_SCREEN_ROTATION == 0
    display.setRotation(0);
#else
    display.setRotation(2);
#endif
    display.setBrightness(255);
    gbaDisplayReady = true;
    return true;
}

bool gbaMountSd() {
    esp_vfs_fat_sdmmc_mount_config_t mountConfig = {
        .format_if_mount_failed = false,
        .max_files = 5,
        .allocation_unit_size = 16 * 1024,
        .disk_status_check_enable = false,
        .use_one_fat = false,
    };
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    host.slot = SDMMC_HOST_SLOT_0;
    host.max_freq_khz = SD_MMC_FREQUENCY_KHZ;
    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    slot.clk = static_cast<gpio_num_t>(SD_MMC_CLK_PIN);
    slot.cmd = static_cast<gpio_num_t>(SD_MMC_CMD_PIN);
    slot.d0 = static_cast<gpio_num_t>(SD_MMC_D0_PIN);
    slot.width = 1;
    slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
    const esp_err_t result = esp_vfs_fat_sdmmc_mount(
        "/sdcard", &host, &slot, &mountConfig, &gbaSdCard);
    sdCardMounted = result == ESP_OK;
    Serial.printf("[emulator] SD %s (%s)\n",
                  sdCardMounted ? "ready" : "unavailable",
                  esp_err_to_name(result));
    return sdCardMounted;
}

[[noreturn]] void gbaReturnToOs(const char* reason) {
    Serial.printf("[emulator boot] %s; returning to Doll-OS\n", reason);
    doll::emulator::clear();
    String error;
    if (!doll::emulator::selectPartition(
            doll::emulator::kOsPartitionLabel, &error)) {
        Serial.printf("[emulator boot] %s\n", error.c_str());
    }
    if (gbaDisplayReady) {
        display.setBrightness(0);
        display.sleep();
    }
    DollAudioHardware::setAmplifierEnabled(false);
    Serial.flush();
    delay(50);
    esp_restart();
    for (;;) delay(1000);
}
}  // namespace

int radioGetVolume() { return gbaVolume; }
void radioAdjustVolume(int delta) {
    gbaVolume = constrain(gbaVolume + delta, 0, RADIO_VOLUME_MAX);
}
bool radioReleaseAudio() { return true; }
void ledPulseError() { Serial.println("[emulator] activity error"); }
void ledPulseInput() {}
void ledPulseStorageRead(bool) {}
void ledSetKeyboardActive(bool) {}
void ledSetSdMounted(bool) {}
void ledService() {}
void displayInvalidateShadow() {}
void pushDisplayFrame() { display.display(); }
void drawDisplayFrame() { pushDisplayFrame(); }
void printPrompt() {}
void setActiveInput(const String&, const String&, bool) {}
String shellPrompt() { return "> "; }
void commandProcessor(String&) {}
int telnetReadFilteredByte() { return -1; }
LineInputResult processLineEditByte(String&, uint8_t, LineEditState&, bool) {
    return LINE_NO_INPUT;
}
void outLine(const String& line, int = C_WHITE) { Serial.println(line); }
String resolvePath(const String& base, const String& input) {
    if (input.startsWith("/")) return input;
    return base == "/" ? "/" + input : base + "/" + input;
}
RoutedPath routePath(const String& path) {
    const bool isSd = path == SD_MOUNT || path.startsWith(SD_MOUNT + "/");
    String real = isSd ? path.substring(SD_MOUNT.length()) : path;
    if (real.isEmpty()) real = "/";
    return {&SD_MMC, real, isSd};
}

void initControllerUart() {
    gbaControllerUart.begin(KEYBOARD_SERIAL_BAUD, SERIAL_8N1,
                            KEYBOARD_SERIAL_RX_PIN, SLAVE_LINK_TX_PIN);
}
int controllerUartReadRawByte() {
    return gbaControllerUart.available() ? gbaControllerUart.read() : -1;
}
void slaveLinkSendLine(const String& line) {
    gbaControllerUart.write(reinterpret_cast<const uint8_t*>(line.c_str()), line.length());
    gbaControllerUart.write('\n');
}

static constexpr uint8_t GB_EVT_QUIT = 0x01;
static constexpr uint8_t GB_EVT_MENU = 0x02;
static uint8_t gbaPumpUartInput(uint8_t& buttons) {
    static uint8_t phase = 0;
    uint8_t events = 0;
    int value = 0;
    while ((value = controllerUartReadRawByte()) >= 0) {
        const uint8_t byte = static_cast<uint8_t>(value);
        if (phase == 1) {
            buttons |= byte;
            phase = 0;
        } else if (phase == 2) {
            buttons &= ~byte;
            phase = 0;
        } else if (byte == 0xF0) {
            phase = 1;
        } else if (byte == 0xF1) {
            phase = 2;
        } else if (byte == 0xF2 || byte == 0x14) {
            events |= GB_EVT_QUIT;
        } else if (byte == 0xF3) {
            events |= GB_EVT_MENU;
        }
    }
    return events;
}

static String gbSiblingPath(const String& romPath, const char* extension) {
    const int dot = romPath.lastIndexOf('.');
    const int slash = romPath.lastIndexOf('/');
    return dot > slash ? romPath.substring(0, dot) + extension
                       : romPath + extension;
}
static bool gbNameLess(const String& left, const String& right) {
    String a = left;
    String b = right;
    a.toLowerCase();
    b.toLowerCase();
    return a < b;
}
static String gbBaseName(const String& path) {
    const int slash = path.lastIndexOf('/');
    return slash >= 0 ? path.substring(slash + 1) : path;
}
static String gbJoinChildPath(const String& parent, const String& child) {
    return parent.isEmpty() || parent == "/" ? "/" + child
                                               : parent + "/" + child;
}
static String gbJoinRelativePath(const String& parent, const String& child) {
    return parent.isEmpty() ? child : parent + "/" + child;
}
static String gbFitMenuText(String value, int maxWidth) {
    while (value.length() > 1 && frameSprite.textWidth(value + "~") > maxWidth) {
        value.remove(value.length() - 1);
    }
    return value;
}
static bool gbIsHelpArg(const String& argument) {
    return argument == "help" || argument == "-h" ||
           argument == "--help" || argument == "?";
}
static String gbVfsPath(const String& path) {
    return path.startsWith("/sdcard/") ? path : String();
}

void displayPrepareForRestart() {
    if (!gbaDisplayReady) return;
    display.setBrightness(0);
    display.sleep();
    delay(20);
}

void setup() {
    Serial.begin(115200);
    delay(50);
    // C/core diagnostics use stdout on this target, while Arduino Serial may
    // enumerate as a separate HW-CDC interface. Keep the build identity on the
    // same console as gpSP's printf telemetry so it is always visible together.
    const esp_partition_t* runningPartition = esp_ota_get_running_partition();
    printf("[emulator boot] image=gba-audio-smp-v1 partition=%s@0x%lx async_audio=%u perf_window=300\n",
           runningPartition ? runningPartition->label : "?",
           static_cast<unsigned long>(runningPartition ? runningPartition->address : 0),
           DOLL_GBA_ASYNC_AUDIO ? 1U : 0U);
    const uint16_t chipRevision = ESP.getChipRevision();
    Serial.printf("[emulator boot] chip rev=%u.%02u cpu=%luMHz\n",
                  chipRevision / 100, chipRevision % 100,
                  static_cast<unsigned long>(ESP.getCpuFreqMHz()));

    doll::emulator::LaunchRecord launch{};
    String launchError;
    if (!doll::emulator::claim(launch, launchError)) {
        gbaReturnToOs(launchError.c_str());
    }
    gbaVolume = launch.volume;
    if (psramFound()) heap_caps_malloc_extmem_enable(512);
    DollAudioHardware::prepare();
    if (!gbaStartDisplay()) gbaReturnToOs("display unavailable");
    if (!gbaMountSd()) gbaReturnToOs("SD card unavailable");
    initControllerUart();

    const esp_err_t validation = esp_ota_mark_app_valid_cancel_rollback();
    if (validation != ESP_OK) gbaReturnToOs(esp_err_to_name(validation));

    gbaInitMinimalDisplay();
    gbaRunBootMode(launch);
    gbaReturnToOs("GBA session returned unexpectedly");
}

void loop() { delay(1000); }
