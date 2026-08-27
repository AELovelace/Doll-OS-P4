//   SysInfo.ino
//   PSRAM placement, heap instrumentation (`free`), and the crash postmortem
//   (`crash`). Ported from DS's SysInfo.ino.
//
//   This file absorbs what Phase 1 kept in Memory.ino -- psramOrInternalCalloc(),
//   enablePsramHeap() and reportPsramStatus() -- which is where DS keeps them and
//   where that file's header always said they would end up.
//
//   The crash reporter is the one part that is a rewrite rather than a port. DS
//   decodes an Xtensa exception: `ex_info.exc_cause`, `exc_vaddr`, and a resolved
//   `bt[]` backtrace. The ESP32-P4 is RISC-V, where the same summary struct carries
//   `mcause`/`mtval`/`ra`/`sp` and -- because a RISC-V backtrace cannot be walked on
//   device without DWARF -- a raw stack dump instead of frame addresses. So the
//   cause names, the faulting-address logic and the backtrace section are all new;
//   only the shape of the function survives. Resolving a dump therefore means
//   feeding the stack words to GDB rather than reading frames off the screen.
//
//   Not ported: `battery` (no known battery/ADC divider on V1.1).

#include <esp_core_dump.h>
#include <esp_heap_caps.h>
#include <time.h>

//   Network time (NTP), shared by Dapper's TLS path and the .dapp TIME opcode.
bool ntpClockReady() {
    return time(nullptr) >= 1700000000;
}

bool ntpEnsureClock(String& error, unsigned long timeoutMs, void (*yieldFn)()) {
    if (ntpClockReady()) return true;
    if (wifiIsConnected() != 1) {
        error = "Wi-Fi is not connected";
        return false;
    }
    configTime(0, 0, "pool.ntp.org", "time.nist.gov");
    unsigned long started = millis();
    while (!ntpClockReady() && millis() - started < timeoutMs) {
        yieldFn();
    }
    if (!ntpClockReady()) {
        error = "clock synchronization failed; NTP time is not available";
        return false;
    }
    return true;
}

//   PSRAM placement

//   Allocations at or above this size get routed to PSRAM once enablePsramHeap() runs.
//   Small allocations stay in internal SRAM where latency matters; large ones spill out
//   to where there is room.
static const size_t PSRAM_MALLOC_EXTMEM_LIMIT = 4096;

//   Named allocation that prefers PSRAM but does not fail without it. The tag is printed
//   so the boot log proves where each big buffer actually landed.
void* psramOrInternalCalloc(size_t count, size_t size, const char* tag) {
    void* p = heap_caps_calloc(count, size, MALLOC_CAP_SPIRAM);
    if (p != nullptr) {
        Serial.printf("[psram] %s: %u bytes -> PSRAM\n", tag, (unsigned)(count * size));
        return p;
    }
    p = heap_caps_calloc(count, size, MALLOC_CAP_8BIT);
    Serial.printf("[psram] %s: %u bytes -> INTERNAL RAM (PSRAM unavailable)\n",
                  tag, (unsigned)(count * size));
    return p;
}

void reportPsramStatus() {
    if (psramFound()) {
        Serial.printf("[psram] enabled: total=%u free=%u\n",
                      (unsigned)ESP.getPsramSize(), (unsigned)ESP.getFreePsram());
    } else {
        //on this board that is not a tuning problem but a broken build: the 1024x600
        //RGB565 framebuffer LovyanGFX allocates for the DSI panel is 1.2 MB and has
        //nowhere else to go
        Serial.println("[psram] NOT available -- enable PSRAM in the board menu, or build "
                       "with ps/build.ps1, which pins it");
    }
    Serial.printf("[psram] heap: internal free=%u, spiram free=%u\n",
                  (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                  (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}

//   Flips the general heap over to PSRAM before anything big allocates.
void enablePsramHeap() {
    if (!psramFound()) {
        Serial.println("[psram] general heap stays on internal RAM (no PSRAM present)");
        return;
    }
    heap_caps_malloc_extmem_enable(PSRAM_MALLOC_EXTMEM_LIMIT);
    Serial.printf("[psram] general heap: allocations >= %u bytes now land in PSRAM\n",
                  (unsigned)PSRAM_MALLOC_EXTMEM_LIMIT);
}

//   Crash postmortem

//   RISC-V machine trap causes. Only the exception half is decoded here: interrupts set
//   the high bit of mcause and are not what lands in a core dump.
static const char* riscvMcauseName(uint32_t cause) {
    if (cause & 0x80000000UL) {
        return "interrupt";
    }
    switch (cause) {
        case 0:  return "instruction address misaligned";
        case 1:  return "instruction access fault";
        case 2:  return "illegal instruction";
        case 3:  return "breakpoint";
        case 4:  return "load address misaligned";
        case 5:  return "load access fault";
        case 6:  return "store/AMO address misaligned";
        case 7:  return "store/AMO access fault";
        case 8:  return "ecall from U-mode";
        case 9:  return "ecall from S-mode";
        case 11: return "ecall from M-mode";
        case 12: return "instruction page fault";
        case 13: return "load page fault";
        case 15: return "store/AMO page fault";
        default: return "unknown";
    }
}

//mtval carries the faulting address only for the access/misalign/page-fault causes;
//for anything else it is not an address and printing it would invite chasing a ghost
static bool riscvMtvalIsAddress(uint32_t cause) {
    switch (cause) {
        case 0: case 1: case 4: case 5: case 6: case 7:
        case 12: case 13: case 15:
            return true;
        default:
            return false;
    }
}

static void crashEmitSerial(const String& text, int color) {
    Serial.println(text);
}

void reportLastCrash(void (*emit)(const String&, int)) {
    emit("LAST RESET: " + String(resetReasonName(esp_reset_reason())), C_CYAN);

    //a clean boot still checks the partition: a dump from an *earlier* crash is retained
    //deliberately, and silently skipping it would hide it forever
    if (esp_core_dump_image_check() != ESP_OK) {
        emit("  no core dump stored", C_CYAN);
        return;
    }

    esp_core_dump_summary_t summary;
    if (esp_core_dump_get_summary(&summary) != ESP_OK) {
        emit("  core dump present but unreadable", C_RED);
        return;
    }

    emit("CORE DUMP:", C_RED);
    emit("  task: " + String(summary.exc_task), C_RED);
    emit("  PC:   0x" + String(summary.exc_pc, HEX), C_RED);
    emit("  mcause: " + String(summary.ex_info.mcause) + " ("
         + String(riscvMcauseName(summary.ex_info.mcause)) + ")", C_RED);
    if (riscvMtvalIsAddress(summary.ex_info.mcause)) {
        emit("  faulting addr: 0x" + String(summary.ex_info.mtval, HEX), C_RED);
    } else {
        emit("  mtval: 0x" + String(summary.ex_info.mtval, HEX) + " (not an address for this cause)", C_RED);
    }
    emit("  RA: 0x" + String(summary.ex_info.ra, HEX)
         + "  SP: 0x" + String(summary.ex_info.sp, HEX), C_RED);

    //RISC-V cannot walk its own backtrace on device without DWARF, so the summary carries
    //raw stack words instead of resolved frames. Print the first few: any that look like
    //text addresses are candidate return sites, and GDB resolves the rest properly.
    String stackHead = "  stack:";
    const uint32_t words = summary.exc_bt_info.dump_size / sizeof(uint32_t);
    const uint32_t* stack = (const uint32_t*)summary.exc_bt_info.stackdump;
    for (uint32_t i = 0; i < words && i < 12; i++) {
        stackHead += " 0x" + String(stack[i], HEX);
    }
    emit(stackHead, C_RED);
    emit("  " + String((unsigned)summary.exc_bt_info.dump_size) + " bytes of stack captured", C_CYAN);
    emit("  resolve with riscv32-esp-elf-gdb .build/DollOS_P4.ino.elf", C_CYAN);
}

//no-arg wrapper so DollOS_P4.ino can call this the way it calls reportPsramStatus() --
//Arduino auto-generates prototypes, and a plain void() is the reliable shape
void reportLastCrashSerial() {
    reportLastCrash(crashEmitSerial);
}

void handleCrashCommand(const String parts[], int partCount) {
    if (partCount > 1 && parts[1] == "clear") {
        //dump to serial before erasing -- this is the last moment the data exists, and a
        //copy in the serial scrollback beats losing a crash to a mistyped command
        Serial.println("[crash] erasing stored core dump -- final copy follows");
        reportLastCrash(crashEmitSerial);
        Serial.flush();
        if (esp_core_dump_image_erase() == ESP_OK) {
            outLine("crash: core dump erased (copy printed to serial)", C_PINK);
        } else {
            outLine("crash: nothing to erase", C_RED);
        }
        return;
    }
    if (partCount > 1) {
        outLine("usage: crash [clear]");
        return;
    }
    reportLastCrash(outLine);
}

//   Heap instrumentation

static void showStringState(const char* label, const String& value) {
    outLine(String(label) + " len=" + String(value.length()), C_CYAN);
}

static void showHeapCapsSummary(const char* label, uint32_t caps) {
    multi_heap_info_t info;
    heap_caps_get_info(&info, caps);

    size_t freeHeap = heap_caps_get_free_size(caps);
    size_t largest = heap_caps_get_largest_free_block(caps);
    if (freeHeap == 0 && largest == 0 && info.total_allocated_bytes == 0) {
        return;
    }

    int fragPct = freeHeap == 0 ? 0 : 100 - (int)((largest * 100) / freeHeap);
    outLine(String(label)
        + " free=" + String(freeHeap)
        + " largest=" + String(largest)
        + " frag=" + String(fragPct) + "%"
        + " alloc=" + String(info.total_allocated_bytes), C_CYAN);
}

//   Every task stack is carved out of internal RAM. "unused" is the high-water mark:
//   stack bytes never touched since the task started, i.e. exactly what could be handed
//   back to the internal pool by lowering that task's stack size. Read it after real work,
//   not at idle.
static void showTaskStacks() {
    UBaseType_t taskCount = uxTaskGetNumberOfTasks();
    if (taskCount == 0) return;
    //snapshot buffer in PSRAM so measuring the internal pool doesn't disturb it
    TaskStatus_t* tasks = (TaskStatus_t*)heap_caps_calloc(
        taskCount, sizeof(TaskStatus_t), MALLOC_CAP_SPIRAM);
    if (tasks == nullptr) return;

    taskCount = uxTaskGetSystemState(tasks, taskCount, NULL);
    outLine("TASK STACKS (unused bytes):", C_CYAN);
    for (UBaseType_t i = 0; i < taskCount; i++) {
        outLine(String(tasks[i].pcTaskName)
            + " unused=" + String((unsigned)(tasks[i].usStackHighWaterMark * sizeof(StackType_t))),
            C_CYAN);
    }
    heap_caps_free(tasks);
}

//Phase 6's ssh and radio tasks record checkpoints from their own threads, so the ring
//needs a lock even though nothing but loop() writes it today
static portMUX_TYPE heapCheckpointMux = portMUX_INITIALIZER_UNLOCKED;

void recordHeapCheckpoint(const char* tag) {
    //sampled before the critical section: the heap_caps_* calls take the heap's own lock,
    //which must not be nested inside this spinlock.
    //MALLOC_CAP_INTERNAL, not 8BIT: with PSRAM in the heap, 8BIT includes it, and 32MB of
    //PSRAM headroom swamps the number that actually matters -- the scarce internal pool
    //DMA and (later) Wi-Fi/TLS must allocate from
    uint32_t freeHeap = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    uint32_t largestBlock = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
    uint32_t minFreeHeap = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL);

    portENTER_CRITICAL(&heapCheckpointMux);
    int slot;
    if (heapCheckpointCount < HEAP_CHECKPOINT_MAX) {
        slot = (heapCheckpointHead + heapCheckpointCount) % HEAP_CHECKPOINT_MAX;
        heapCheckpointCount++;
    } else {
        slot = heapCheckpointHead;
        heapCheckpointHead = (heapCheckpointHead + 1) % HEAP_CHECKPOINT_MAX;
    }

    HeapCheckpoint& checkpoint = heapCheckpoints[slot];
    checkpoint.tag = tag;
    checkpoint.freeHeap = freeHeap;
    checkpoint.largestBlock = largestBlock;
    checkpoint.minFreeHeap = minFreeHeap;
    portEXIT_CRITICAL(&heapCheckpointMux);
}

void reserveHotStrings() {
    currentCommand.reserve(COMMAND_MAX_LEN);
    commandHistoryDraft.reserve(128);
    cwd.reserve(64);
    //   Phase 6 adds sshInputBuffer, motokoChannel and motokoInputBuffer here.

    for (int i = 0; i < COMMAND_HISTORY_MAX; i++) {
        commandHistory[i].reserve(64);
    }
}

void handleFreeCommand(const String parts[], int partCount) {
    if (partCount == 1) {
        showFree();
    } else if (parts[1] == "details") {
        showFreeDetailed();
    } else {
        showFreeHelp();
    }
}

void showFree() {
    outLine("TOTAL FREE: " + String(ESP.getFreeHeap()), C_RED);
    outLine("MAXALLOCHEAP: " + String(ESP.getMaxAllocHeap()), C_RED);
    outLine("MINALLOCHEAP: " + String(ESP.getMinFreeHeap()), C_RED);
}

void showFreeDetailed() {
    //headline numbers are INTERNAL only (same reasoning as recordHeapCheckpoint) --
    //the per-pool breakdown below still shows PSRAM via the caps summaries
    multi_heap_info_t info;
    heap_caps_get_info(&info, MALLOC_CAP_INTERNAL);

    size_t freeHeap = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    size_t largest = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
    size_t minFree = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL);
    int fragPct = freeHeap == 0 ? 0 : 100 - (int)((largest * 100) / freeHeap);

    outLine("FREE: " + String(freeHeap));
    outLine("LARGEST: " + String(largest));
    outLine("MIN FREE: " + String(minFree));
    outLine("FRAG: " + String(fragPct) + "%");
    outLine("ALLOC BYTES: " + String(info.total_allocated_bytes));
    outLine("FREE BLOCKS: " + String(info.free_blocks));
    outLine("ALLOC BLOCKS: " + String(info.allocated_blocks));

    outLine("HEAP CAPS:", C_CYAN);
    showHeapCapsSummary("INTERNAL", MALLOC_CAP_INTERNAL);
    showHeapCapsSummary("DMA", MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    showHeapCapsSummary("8BIT", MALLOC_CAP_8BIT);
    showHeapCapsSummary("32BIT", MALLOC_CAP_32BIT);
    showHeapCapsSummary("SPIRAM", MALLOC_CAP_SPIRAM);

    showTaskStacks();

    outLine("STRING STATE:", C_CYAN);
    showStringState("currentCommand", currentCommand);
    showStringState("commandDraft", commandHistoryDraft);
    showStringState("cwd", cwd);
    outLine("commandHistory used=" + String(commandHistoryCount)
        + "/" + String(COMMAND_HISTORY_MAX), C_CYAN);

    if (heapCheckpointCount > 0) {
        outLine("HEAP CHECKPOINTS:", C_CYAN);
        for (int i = 0; i < heapCheckpointCount; i++) {
            const HeapCheckpoint& checkpoint = heapCheckpoints[(heapCheckpointHead + i) % HEAP_CHECKPOINT_MAX];
            outLine(
                String(checkpoint.tag)
                + " free=" + String(checkpoint.freeHeap)
                + " largest=" + String(checkpoint.largestBlock)
                + " min=" + String(checkpoint.minFreeHeap),
                C_CYAN
            );
        }
    }
}

void showFreeHelp() {
    outLine("free: Shows free RAM", C_CYAN);
    outLine("free details: show details", C_CYAN);
}
