//   Watchdog.ino
//   Task-watchdog control and reset-reason reporting.
//
//   The disable here deliberately does NOT use disableCore0WDT()/disableCore1WDT().
//   DS learned that the hard way (../DS/Storage.ino, setTaskWdtTimeout): on this
//   IDF5-based core those legacy per-core shims fail to re-subscribe the idle tasks
//   and leave the watchdog itself in a broken state, which produced a *delayed*
//   panic about 20 seconds later instead of preventing one. Reconfiguring the
//   timeout and the panic flag does not touch task subscriptions at all, so it is
//   the safe way to take the watchdog out of the picture -- and the reversible one.
//
//   Note what disabling actually buys: a watchdog does not cause resets, it reports
//   them. If something was starving the loop task, it still is; the board will now
//   hang there instead of rebooting. reportResetReason() below is the half that
//   tells you which of those two just happened, so turning the watchdog off does not
//   also turn off the evidence.

#include <esp_task_wdt.h>
#include <esp_idf_version.h>
#include <esp_system.h>

//widens, or with trigger_panic=false effectively disables, the task watchdog.
static void setTaskWdtConfig(uint32_t timeoutMs, uint32_t idleCoreMask, bool panic) {
#if ESP_IDF_VERSION_MAJOR >= 5
    esp_task_wdt_config_t wdtConfig = {
        .timeout_ms = timeoutMs,
        .idle_core_mask = idleCoreMask,
        .trigger_panic = panic,
    };
    esp_err_t err = esp_task_wdt_reconfigure(&wdtConfig);
    if (err != ESP_OK) {
        Serial.printf("[wdt] reconfigure failed: %s\n", esp_err_to_name(err));
    }
#else
    esp_task_wdt_init(timeoutMs / 1000, panic);
#endif
}

//   Takes the task watchdog out of the picture: no idle-task subscriptions left to
//   miss a feed, and no panic even if one somehow did. Also unsubscribes the calling
//   task (the Arduino loop task) in case this build subscribed it.
void watchdogDisable() {
    setTaskWdtConfig(60000, 0x0, false);
    //only unsubscribe if this build actually subscribed the loop task. Calling delete
    //unconditionally is harmless but makes IDF log its own "task not found" error at
    //E level on every boot, which is noise in a log worth being able to read at a glance.
    if (esp_task_wdt_status(NULL) == ESP_OK) {
        esp_task_wdt_delete(NULL);
        Serial.println("[wdt] loop task unsubscribed");
    }
    Serial.println("[wdt] task watchdog disabled (no idle subscriptions, panic off)");
}

//   Restores the stock behaviour: both idle tasks watched, panic on starvation.
//   Nothing calls this yet -- it exists so the disable above is a switch rather than
//   a one-way door.
void watchdogEnable(uint32_t timeoutMs) {
    setTaskWdtConfig(timeoutMs, 0x3, true);
    Serial.printf("[wdt] task watchdog re-enabled at %lums\n", (unsigned long)timeoutMs);
}

//   Why the last boot happened. With the watchdog off, this is the only thing that
//   distinguishes "it panicked and rebooted" from "it hung" from "power browned out"
//   -- and a brownout is a live possibility on this board, where the backlight and a
//   1.2 MB framebuffer come up within a few hundred milliseconds of each other.
//   Shared with SysInfo.ino's crash postmortem, which prints the same reason above its
//   core dump. One switch rather than two so they cannot disagree.
const char* resetReasonName(esp_reset_reason_t reason) {
    const char* name = "unknown";
    switch (reason) {
        case ESP_RST_POWERON:   name = "power-on";                      break;
        case ESP_RST_EXT:       name = "external pin";                  break;
        case ESP_RST_SW:        name = "software restart";              break;
        case ESP_RST_PANIC:     name = "PANIC / exception";             break;
        case ESP_RST_INT_WDT:   name = "interrupt watchdog";            break;
        case ESP_RST_TASK_WDT:  name = "TASK WATCHDOG";                 break;
        case ESP_RST_WDT:       name = "other watchdog";                break;
        case ESP_RST_DEEPSLEEP: name = "deep sleep wake";               break;
        case ESP_RST_BROWNOUT:  name = "BROWNOUT (supply sagged)";      break;
        case ESP_RST_SDIO:      name = "SDIO";                          break;
        default: break;
    }
    return name;
}

void reportResetReason() {
    esp_reset_reason_t reason = esp_reset_reason();
    Serial.printf("[boot] last reset: %s (%d)\n", resetReasonName(reason), (int)reason);
}
