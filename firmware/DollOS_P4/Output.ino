//   Output.ino
//   Line output helpers -- the single seam every ported file writes through.
//
//   These fan out to two places: real ANSI down the telnet socket, and
//   pixel-wrapped rows onto the panel.
//
//   Both halves are ported in full, including the socket one, even though this
//   board cannot reach a network yet. The Arduino WiFi API compiles on the P4
//   (global.h explains why), so `telnetClient` is a real object that simply never
//   connects -- every guard below evaluates false and the socket writes are dead
//   code until the ESP32-C6 link is up. Writing them now rather than stubbing them
//   means Phase 6 has nothing to come back and fill in here.

static inline bool outTelnetAttached() {
    return telnetClient && telnetClient.connected();
}

void outLine(const String& text) {
    outLine(text, C_WHITE);
}

void outLine(const String& text, int color) {
    addDisplayLine(text, ansiCodeToPixelColor(color));

    if (!outTelnetAttached()) {
        return;
    }
    if (color != C_WHITE) {
        telnetClient.print("\x1b[");
        telnetClient.print(color);
        telnetClient.print("m");
    }
    telnetClient.print(text);
    if (color != C_WHITE) {
        telnetClient.print("\x1b[0m");
    }
    telnetClient.print("\r\n");
}

//clears the terminal and homes the cursor (ANSI CSI 2J + CSI H)
void outClearScreen() {
    clearDisplayHistory();

    if (!outTelnetAttached()) {
        return;
    }
    telnetClient.print("\x1b[2J\x1b[H");
}

//the shell's prompt, path-aware like a real shell: "/sd/roms > ". Single source of truth for
//the places a prompt shows up -- the panel's command bar (setActiveInput call sites), the
//telnet prompt (printPrompt below), and the echo of each submitted command
//(echoCommandLine below) -- so all three always agree on where "here" is. Read fresh at
//every call site rather than cached, since "cd" moves cwd underneath.
const int SHELL_PROMPT_PATH_MAX = 24;

String shellPrompt() {
    String path = cwd;
    if (path.length() > SHELL_PROMPT_PATH_MAX) {
        //keep the tail -- the deepest segments are the ones that say where you are, and an
        //unbounded prompt would eat the command bar (drawDisplayCommandBar splits the bar's
        //width between the prompt and the text being typed)
        path = "..." + path.substring(path.length() - (SHELL_PROMPT_PATH_MAX - 3));
    }
    return path + " > ";
}

void printPrompt() {
    if (!outTelnetAttached()) {
        return;
    }
    //telnet-only by design: the panel's own prompt is the command bar, which
    //setActiveInput() already keeps current
    telnetClient.print(shellPrompt());
}

//echoes a submitted command into the scrollback so the transcript reads like a real shell
//instead of showing output with no record of what asked for it.
//
//The two surfaces need different halves of the line: the panel's history never sees typed
//input at all (the live buffer lives in the command bar, which is cleared on submit), so it
//gets the whole "path > cmd" line. The telnet client already has the prompt on screen --
//printPrompt() wrote it and the line editor is deliberately not echoing keystrokes back --
//so it gets just the command text, completing that line.
void echoCommandLine(const String& entered) {
    addDisplayLine(shellPrompt() + entered, ansiCodeToPixelColor(C_CYAN));

    if (!outTelnetAttached()) {
        return;
    }
    telnetClient.print("\x1b[");
    telnetClient.print(C_CYAN);
    telnetClient.print("m");
    telnetClient.print(entered);
    telnetClient.print("\x1b[0m\r\n");
}
