//   global.h
//   shared state used across DOLL-OS -- the CrowPanel ESP32-P4 port of DS.
//
//   Same role as DS's global.h: the Arduino sketch builder hoists every .ino's
//   function prototypes above all #includes, so any cross-file type has to be
//   visible here or the hoisted prototypes fail to parse. Kept deliberately
//   diffable against ../DS/global.h -- same names, same ordering.
//
//   Board-specific display, storage, hosted-network, and audio details stay behind
//   their platform seams. Portable command/app types remain aligned with DS so the
//   source tabs can stay diffable. Symbols for genuinely absent hardware live in
//   Pending.ino and fail explicitly. See docs/PORT-FROM-DS.md.
#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <ArduinoJson.h>
//Radio.ino has a callback whose parameter is Audio::msg_t. Arduino hoists that
//prototype above tab-local includes, so the type must be visible from global.h.
#include "Audio.h"
#include "BoardPins.h"

//   The telnet server and its one connected client. DOLL-OS permits a single
//   interactive session at a time.
//
//   These exist even though this board has no working radio yet, and that is
//   deliberate rather than premature: the Arduino WiFi API compiles and links fine
//   on the P4 (it is backed by esp_wifi_remote for the onboard C6), so declaring
//   them means every ported file's `telnetClient.connected()` guard resolves
//   normally and evaluates false. AppRunner.ino alone has fifteen such call sites.
//   Faking them would have meant editing ported code; this way nothing is edited
//   and Phase 6 is a matter of making the link actually carry traffic.
WiFiServer telnetServer(TELNET_PORT);
WiFiClient telnetClient;
//   P4Platform.h pulls in DollPanel.h and declares both the panel device and the
//   board bring-up entry point.
#include "P4Platform.h"

//   Back buffer. Every draw goes here and only finished bands are pushed to the
//   panel, exactly as DS does it -- see Display.ino's header for why drawing
//   straight into the DSI framebuffer did not work.
LGFX_Sprite frameSprite(&display);

//   Display geometry. DS derives this from its FNK0104* variant macro; here the
//   board is fixed, so it comes from the panel's own dimensions.
const int DISPLAY_WIDTH = PANEL_WIDTH;
const int DISPLAY_HEIGHT = PANEL_HEIGHT;

//   Bar heights and padding, re-derived for 1024x600. The status face remains 9pt
//   and the command band deliberately keeps breathing room around the 9pt terminal
//   face, so these bands need not shrink with the glyph-width adjustment.
const int DISPLAY_STATUS_BAR_HEIGHT = 28;
const int DISPLAY_COMMAND_BAR_HEIGHT = 36;
const int DISPLAY_PADDING = 8;

//command logic
String currentCommand = "";      //shell's live input buffer, filled by the line editor
int commandCursorPos = 0;        //index within the buffer currently being edited (shared -- only one buffer is ever active at a time)
const int COMMAND_MAX_LEN = 256; //cap on any single line-edited buffer (shell command, ssh password, ...)
String activeInputPrompt = "> "; //label for whichever buffer the line editor is currently editing -- set by
                                  //each call site right after calling it, so Display.ino's command bar
                                  //shows the right prompt/content/masking
bool activeInputMasked = false;  //true while the active buffer is a password prompt -- display shows '*' too
String activeInputText = "";     //current content of whichever buffer is active, mirrored for the display

//result of one line-editor call -- declared here rather than in LineEdit.ino because it is a
//custom type used as a hoisted function's return type, and callers in other files need it
//visible regardless of .ino concatenation order
enum LineInputResult { LINE_NO_INPUT, LINE_EDITING, LINE_SUBMITTED };

//per-input-source line-edit state (escape/CSI parsing + CRLF pairing). DS has two sources
//feeding one editor (telnet + DS-Slave); this port has only DS-Slave for now, but the type
//stays per-source so Phase 6 can add the telnet client back without reshaping it.
enum UserEscState { UESC_NONE, UESC_GOT_ESC, UESC_GOT_CSI };
struct LineEditState {
    UserEscState escState = UESC_NONE;
    String escParams = "";
    bool lastByteWasCR = false;
};

//WiFiManager.ino: ordered, file-backed station credentials. This type must live
//here because Arduino hoists prototypes for helpers accepting WifiCredential arrays
//above the tab-local implementation.
static const int WIFI_MAX_SAVED_NETWORKS = 16;
struct WifiCredential {
    String ssid;
    String password;
};

//   Shell command history ring, recalled with Up/Down at the prompt. commandHistoryDraft
//   holds whatever was half-typed when the first Up was pressed, so walking back down past
//   the newest entry restores it rather than leaving the line blank.
const int COMMAND_HISTORY_MAX = 30;
String commandHistory[COMMAND_HISTORY_MAX];
int commandHistoryCount = 0;
int commandHistoryHead = 0;
int commandHistoryIndex = -1;
String commandHistoryDraft = "";

//   ANSI SGR codes used as DOLL-OS's portable color vocabulary. outLine(text, C_*)
//   is the single colour API every ported file already calls; Display.ino maps these
//   onto panel pixels via ansiCodeToPixelColor().
const int C_RESET   = 0;
const int C_WHITE   = 37;
const int C_BLACK   = 30;
const int C_RED     = 31;
const int C_GREEN   = 32;
const int C_YELLOW  = 33;
const int C_BLUE    = 34;
const int C_MAGENTA = 35;
const int C_CYAN    = 36;
const int C_PINK    = 95;   //bright magenta stands in for DOLL-OS's PINK accent color

//   Panel colours. DS gets these from TFT_eSPI, which LovyanGFX does not provide, so
//   they are defined here once -- under TFT_eSPI's own names and RGB565 values rather
//   than a new vocabulary, so every file ported from DS compiles without a colour edit.
//   Edit.ino's syntax highlighter alone references six of them.
#define TFT_BLACK    0x0000
#define TFT_WHITE    0xFFFF
#define TFT_RED      0xF800
#define TFT_GREEN    0x07E0
#define TFT_BLUE     0x001F
#define TFT_YELLOW   0xFFE0
#define TFT_CYAN     0x07FF
#define TFT_MAGENTA  0xF81F
#define TFT_PINK     0xFC9F
#define TFT_ORANGE   0xFDA0
#define TFT_DARKGREY 0x7BEF
#define TFT_GREY     0x8410
#define TFT_NAVY     0x000F
#define TFT_MAROON   0x7800
#define TFT_PURPLE   0x780F
#define TFT_OLIVE    0x7BE0

//   .dapp canvas (AppRunner.ino, Phase 4) -- a fixed character grid a script addresses
//   by cell instead of appending scrolling lines. Declared here for the same reason
//   displayHistoryRows is: Display.ino renders the buffer directly, and .ino
//   concatenation order makes a file-static invisible to it. The lifetime rule that
//   keeps that safe is one-way: appCanvasEnd() clears dappCanvasActive *before* freeing
//   the cells, so the renderer can never see a live flag with a dead pointer.
struct DappCanvasCell {
    char ch;
    uint8_t color;   //ANSI SGR code (C_* above), converted at draw time
};
DappCanvasCell* dappCanvasCells = nullptr;
int dappCanvasCols = 0;
int dappCanvasRows = 0;
bool dappCanvasActive = false;

//drawDisplayFrame() (Display.ino) skips its redraw entirely unless this is set -- every
//history/command-bar mutation marks it via markDisplayDirty(), so a full repaint only
//happens when something actually changed instead of on every loop() tick.
bool displayDirty = true;   //starts true so the first frame after boot always draws

//   Which of the three horizontal bands actually needs repainting. The screen is
//   1024x600; repainting all of it because a caret blinked cost a visible flash twice
//   a second. markDisplayDirty() still marks everything, because that is what ported
//   DS code means by it, but the internal call sites mark only the band they touched.
bool displayStatusDirty = true;
bool displayTerminalDirty = true;
bool displayCommandDirty = true;
const unsigned long DISPLAY_STATUS_REFRESH_MS = 1000;   //separate timer so the MEM readout in the
                                                          //status bar still ticks over while idle
unsigned long displayLastStatusRefresh = 0;

//command-bar caret blink. Like DISPLAY_STATUS_REFRESH_MS above, this is a second reason
//drawDisplayFrame() may repaint an otherwise-clean frame.
const unsigned long DISPLAY_CURSOR_BLINK_MS = 500;   //half-period: on 500ms, off 500ms
bool displayLastCursorPhase = false;                 //phase drawn last frame, to detect a flip

//   Scrollback. DS caps at 200 rows because its rows share 8 MB of PSRAM with WiFi,
//   TLS, and audio. This board has 32 MB, so the ring is deeper. Row width stays at
//   DS's 128: the current 9pt font gives ~91 columns at
//   1024 px, so the per-row cap still does not need to grow.
const int DISPLAY_HISTORY_MAX_LINES = 500;
const int DISPLAY_HISTORY_ROW_MAX_CHARS = 128;
struct DisplayHistoryRow {
    char text[DISPLAY_HISTORY_ROW_MAX_CHARS];
    uint16_t color = TFT_WHITE;
};
//allocated at boot (initDisplay, via psramOrInternalCalloc) rather than as a static array
//so it lands in PSRAM -- ~65KB at 500 rows, kept out of internal SRAM.
DisplayHistoryRow* displayHistoryRows = nullptr;
int displayHistoryCount = 0;
int displayHistoryHead = 0;

//how many lines back from the live tail drawDisplayHistory() is currently showing -- 0 means
//pinned to the newest line. Nudged by Shift+Up/Down via displayScrollBy().
int displayScrollOffset = 0;

//ANSI/UTF-8 filtering for raw remote byte streams mirrored onto the display. Unused until
//Phase 6 brings ssh/telnet back, but the machinery is display-side and ports with Display.ino
//rather than with the network files that feed it.
enum AnsiParseState { ANSI_TEXT, ANSI_ESC, ANSI_CSI, ANSI_OSC, ANSI_OSC_ESC };

//which part of the current line a CSI K erase asks to clear. The parameter matters because a
//remote line editor redrawing its input line picks whichever spelling it likes -- "\rESC[K"
//and "ESC[2K\r" are both common, and treating the second as the first erased nothing at all.
enum DisplayEraseKind { DISPLAY_ERASE_NONE, DISPLAY_ERASE_TO_END, DISPLAY_ERASE_TO_START, DISPLAY_ERASE_ALL };

struct AnsiFilterState {
    AnsiParseState state = ANSI_TEXT;
    String csiParams = "";
    int utf8Remaining = 0;
};

//per-stream state for the display's incremental line-building API (Display.ino's
//displayStreamPutChar/Newline/...) -- one instance per independent byte stream so
//interleaved streams don't corrupt each other's in-progress row
struct DisplayStreamState {
    String pendingRow = "";
    size_t cursorCol = 0;
    //how many earlier panel rows the current logical line has wrapped onto (0 = this is the
    //line's first/only panel row). Lets displayStreamBackspace merge back up through a
    //panel-side wrap instead of stalling at column 0 while the remote keeps deleting.
    int wrapDepth = 0;
    //set the instant a width-wrap happens; consumed when the next panel row is actually
    //materialized, so that row is counted as a wrap-continuation rather than a fresh line.
    bool wrapPending = false;
    //a CR arrived on a line that had wrapped, and it isn't yet known whether it meant "redraw
    //this line" (collapse the wrap) or was just the CR half of a CRLF. Held until the next
    //write/erase/newline says which -- see displayStreamCarriageReturn.
    bool crPending = false;
};

extern WiFiClient remoteTelnetClient;
extern AnsiFilterState remoteTelnetAnsi;
extern DisplayStreamState remoteTelnetDisplayStream;

//which DisplayStreamState currently "owns" the last row in displayHistoryRows --
//nullptr = no stream owns an open row right now
DisplayStreamState* displayOpenRowOwner = nullptr;

void displayStreamReset(DisplayStreamState& st);
void displayStreamNewline(DisplayStreamState& st);
void displayStreamPutChar(DisplayStreamState& st, char ch, uint16_t color);
void displayStreamCarriageReturn(DisplayStreamState& st);
void displayStreamErase(DisplayStreamState& st, DisplayEraseKind kind);
void displayStreamBackspace(DisplayStreamState& st);
bool ansiFilterByte(AnsiFilterState& st, uint8_t ch, uint16_t defaultColor,
                    uint16_t& color, char& outCh, bool& colorChanged,
                    bool& isBackspace, bool& isCarriageReturn,
                    DisplayEraseKind& erase);

//Shared modal loop for character-oriented remote sessions. TelnetClient.ino uses
//it now; Ssh.ino will reuse the same transport-neutral input/display loop later in
//Phase 6. This must be visible here because Arduino hoists subclass prototypes.
class RemoteSession {
public:
    virtual ~RemoteSession() {}
    void run();

protected:
    virtual void pumpIncoming() = 0;
    virtual bool isClosed() = 0;
    virtual void sendBytes(const String& bytes) = 0;
    virtual void onClosed() {}
    virtual String backspaceBytes() { return "\x7f"; }

private:
    void runInlineCommandPrompt();
};

//   Storage. DOLL-OS presents one path namespace across two filesystems: LittleFS at the
//   root, and the SD card mounted under SD_MOUNT. routePath() (Storage.ino) maps an
//   absolute path in that namespace onto whichever physical filesystem owns it.
//
//   The V1.1 onboard slot is mounted as 1-bit SDMMC. The shell exposes it at /sd even
//   though Arduino's physical VFS mount remains /sdcard; routePath() strips the logical
//   prefix before handing paths to the FAT filesystem facade below.
#include <FS.h>
#include <LittleFS.h>
#include <SD_MMC.h>
#include <vfs_api.h>

// Storage.ino mounts with Elecrow's IDF configuration instead of SD_MMC.begin(),
// because the latter would pulse the generic Function-EV-Board's GPIO45 SD-power
// pin over this board's touch SDA. Once the safe mount succeeds, this narrow helper
// attaches the existing SD_MMC filesystem facade to that VFS mount. It changes no
// SDMMC driver state; it only gives ported code and SimpleFTPServer their expected
// Arduino FS object.
class DollFsMountpointAccess : public fs::FS {
public:
    static void set(fs::FS& target, const char* path) {
        auto implMember = &DollFsMountpointAccess::_impl;
        (target.*implMember)->mountpoint(path);
    }
};

bool sdCardMounted = false;
const String SD_MOUNT = "/sd";

struct RoutedPath {
    fs::FS* fs;
    String realPath;
    bool isSd;
};

//   Shell working directory, read fresh by shellPrompt() at every call site since "cd"
//   moves it underneath.
String cwd = "/";

//Alias.ino: file-backed shell aliases. The struct lives here because Alias.ino has
//static helpers with AliasEntry parameters, and Arduino hoists their prototypes above
//the tab's own declarations.
struct AliasEntry {
    String name;
    String expansion;
};

//Settings.ino: file-backed runtime settings overriding config.h defaults. The struct
//lives here for the same reason as AliasEntry above.
struct SettingsEntry {
    String key;
    String value;
};

//   Edit.ino: the editor's decoded-key vocabulary. Here rather than in Edit.ino because
//   the builder hoists prototypes for its static functions too, and a prototype
//   mentioning EditKey/EditKeyState lands above Edit.ino's own definitions -- the same
//   trap, and the same fix, as LineInputResult above.
//
//   Two EditKeyState instances exist (telnet, keyboard bridge) for the same reason
//   LineEditState is per-source: a half-finished escape sequence arriving on one input
//   source must not corrupt the other's parse.
enum EditKey {
    EK_NONE, EK_CHAR, EK_ENTER, EK_TAB, EK_BACKSPACE, EK_DELETE,
    EK_LEFT, EK_RIGHT, EK_UP, EK_DOWN,
    EK_HOME, EK_END, EK_PGUP, EK_PGDN,
    EK_SAVE, EK_EXIT, EK_CANCEL,
    EK_CUT, EK_UNCUT, EK_SEARCH, EK_GOTO, EK_UNDO, EK_HELP
};
struct EditKeyState {
    UserEscState esc = UESC_NONE;
    String params = "";
    bool lastByteWasCR = false;
};

//Dapper.ino: package/catalog types used by auto-generated prototypes. These must
//be visible here for the same Arduino prototype-hoisting reason as DappProgram.
struct DapperRecord {
    int packageFormat = 0;
    String id;
    String name;
    String summary;
    String version;
    String runtimeMin;
    String runtimeMaxExclusive;
    String sha256;
    String url;
    size_t size = 0;
    bool compatible = false;
    String incompatibility;
};

struct DapperInstalled {
    DapperRecord record;
    String repository;
    String installedPath;
};

//   Button bar (PadButtons.ino) -- the DS-Slave button bar's face buttons as the OS
//   sees them. Declared here rather than in PadButtons.ino for the usual hoisted-
//   prototype reason: KeyboardSerial.ino takes one as a parameter and sorts above
//   PadButtons.ino in the concatenated build.
enum PadButton { PAD_BTN_NONE, PAD_BTN_START, PAD_BTN_SELECT, PAD_BTN_B, PAD_BTN_A };

//   Background radio/player state. The P4 port uses the CrowPanel's direct-I2S
//   NS4168 amplifiers; the command/task state remains identical to DS.
enum RadioState { RADIO_OFF, RADIO_CONNECTING, RADIO_PLAYING, RADIO_PAUSED, RADIO_STOPPED, RADIO_ERROR };
void ledSetRadioState(RadioState state);

const int RADIO_VOLUME_MAX = 21;

enum RadioCommandKind {
    RADIO_CMD_NONE,
    RADIO_CMD_PLAY,
    RADIO_CMD_PLAY_FILE,
    RADIO_CMD_PAUSE,
    RADIO_CMD_STOP,
    RADIO_CMD_VOLUME,
    RADIO_CMD_SEEK,
    RADIO_CMD_RELEASE
};

//   Music library/player. Fixed-width catalog records keep its large, long-lived
//   allocation in one PSRAM slab rather than fragmenting internal memory.
const int MUSIC_LIBRARY_MAX_TRACKS = 1024;
const int MUSIC_PATH_MAX = 256;
const int MUSIC_METADATA_MAX = 96;
struct MusicTrack {
    char path[MUSIC_PATH_MAX];
    char title[MUSIC_METADATA_MAX];
    char artist[MUSIC_METADATA_MAX];
    char album[MUSIC_METADATA_MAX];
    uint32_t fileSize;
    uint16_t trackNumber;
};

struct MusicAlbum {
    uint16_t firstTrack;
    uint16_t trackCount;
};

struct MusicArtist {
    uint16_t firstAlbum;
    uint16_t albumCount;
    uint16_t firstTrack;
    uint16_t trackCount;
};

enum MusicView { MUSIC_VIEW_ROOT, MUSIC_VIEW_ARTISTS, MUSIC_VIEW_ALBUMS, MUSIC_VIEW_TRACKS };
const int MUSIC_VIEW_COUNT = 4;
const int MUSIC_ROOT_ROWS = 3;

enum MusicKey {
    MK_NONE, MK_CHAR, MK_ENTER, MK_ESCAPE, MK_ABORT, MK_BACKSPACE,
    MK_UP, MK_DOWN, MK_LEFT, MK_RIGHT, MK_PAGE_UP, MK_PAGE_DOWN
};
struct MusicKeyState {
    UserEscState esc = UESC_NONE;
    String params = "";
    unsigned long escAtMs = 0;
    bool lastByteWasCR = false;
};

//   .dapp runtime types (AppRunner.ino). All of these live here for the same Arduino
//   prototype-hoisting reason: the builder lifts prototypes for AppRunner's static
//   helpers above the tab that would otherwise define their parameter types.
//   Ported verbatim from ../DS/global.h.

//   One script line, decoded once at load. It used to hold nothing but the raw source text,
//   which appExecute then re-trimmed, re-split and re-matched against a chain of ~70 String
//   comparisons every single time the line ran. See the opcode table in AppRunner.ino.
struct DappLine {
    String arg;          //everything after the opcode, trimmed; empty when there is none
    String opText;       //source spelling, kept only for DAPP_OP_UNKNOWN's error message
    uint8_t opcode;      //DAPP_OP_* -- DAPP_OP_LABEL covers blanks, comments and ':' labels
    int16_t jumpTarget;  //pre-resolved destination line for GOTO/GOSUB/IF/IFEQ/IFNE, else -1
};

struct DappLabel {
    String name;
    int lineIndex;
};

struct DappVar {
    String name;
    long value;
    bool used;
};

struct DappStringVar {
    String name;
    String value;
    bool used;
};

//a DIM'd numeric array. `values` doesn't own its memory -- every array is carved out of
//DappProgram::arrayPool by a bump pointer, so there is one PSRAM block for all of them
//and nothing to free per-array. See appDimArray in AppRunner.ino.
struct DappArray {
    String name;
    long* values;
    int size;
    bool used;
};

//a loaded .dapp program plus its interpreter state. Every array here is a PSRAM
//allocation rather than a stack array. The elements hold Strings, so alloc()
//placement-news them and the destructor unwinds them; that destructor is what makes the
//early-return paths in handleRunCommand leak-free, so keep this stack-scoped and never copy it.
struct DappProgram {
    DappLine* lines = nullptr;
    DappLabel* labels = nullptr;
    DappVar* vars = nullptr;
    DappStringVar* stringVars = nullptr;
    DappArray* arrays = nullptr;
    long* arrayPool = nullptr;      //backing cells every DIM'd array carves from
    int* callStack = nullptr;       //GOSUB return addresses (line indices)
    int lineCount = 0;
    int labelCount = 0;
    int arrayPoolUsed = 0;
    int callDepth = 0;
    bool echoInput = true;

    //out-of-band error channel. Value lookup happens several frames deep inside text
    //expansion (appExpandText -> appStringValueOf -> appArrayCell), where there is no way
    //to return a failure -- so a bad array index records itself here and appExecute checks
    //it after every instruction. Without this, an out-of-range read would quietly evaluate
    //to 0, which is the one bug a script driving a few hundred array cells cannot find.
    String fault = "";

    bool alloc();
    ~DappProgram();

    DappProgram() {}
    DappProgram(const DappProgram&) = delete;
    DappProgram& operator=(const DappProgram&) = delete;
};

//per-input-source escape state for the .dapp runtime's KEY opcode. Two instances exist
//(telnet, keyboard bridge) so a half-arrived arrow key on one source cannot corrupt the
//other's parse -- the rule LineEditState follows too.
enum DappKeyPhase { DKEY_NORMAL, DKEY_ESC, DKEY_CSI };
struct DappKeyState {
    DappKeyPhase phase = DKEY_NORMAL;
    String params = "";
    unsigned long escAtMs = 0;
};

//shared helpers used across app/file command tabs. DOLL_BOARD_ID is what a .dapp package
//declares compatibility against, so it names the board family rather than the panel.
#define DOLL_BOARD_ID "crowpanel-p4"
#define DAPP_RUNTIME_VERSION "1.9.0"

//Runtime-owned PCM synth used by the .dapp WAVE/WAVESTOP opcodes.
enum DappWaveType : uint8_t {
  DAPP_WAVE_OFF = 0,
  DAPP_WAVE_SINE,
  DAPP_WAVE_TRIANGLE,
  DAPP_WAVE_SQUARE,
  DAPP_WAVE_SAWTOOTH,
  DAPP_WAVE_NOISE
};
bool dappSynthSetChannel(int channelNumber, String waveform, long frequency, long level);
void dappSynthEnd();
bool dappSynthLastOk();
#define DAPP_PACKAGE_FORMAT 1

int splitCommand(const String& input, String parts[], int maxParts);
bool dappStorageMkdir(const String& resolvedPath);
bool dappStorageCopy(const String& sourceResolved, const String& destResolved);
bool dappStorageMove(const String& sourceResolved, const String& destResolved);

//SysInfo.ino: `free details` heap history. Checkpoints are recorded at named points in
//boot and at the start/end of expensive operations, so a fragmentation problem can be
//attributed to whatever ran between two of them rather than guessed at.
const int HEAP_CHECKPOINT_MAX = 12;
struct HeapCheckpoint {
    const char* tag;
    uint32_t freeHeap;
    uint32_t largestBlock;
    uint32_t minFreeHeap;
};
HeapCheckpoint heapCheckpoints[HEAP_CHECKPOINT_MAX];
int heapCheckpointCount = 0;
int heapCheckpointHead = 0;
