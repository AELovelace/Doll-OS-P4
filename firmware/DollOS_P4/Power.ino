//   Power.ino
//   Paired low-power mode initiated by DS-Slave's rotary Settings menu. The P4
//   keeps RAM and execution state in light sleep; DS-Slave performs a deep-sleep
//   reset and wakes this board by sending repeated UART wake beacons on GPIO48.
#include <driver/gpio.h>
#include <esp_sleep.h>

static bool systemLightSleepActive = false;

void enterSystemLightSleep() {
    if (systemLightSleepActive) {
        return;                                    // Ignore duplicate protocol bytes during transition.
    }
    systemLightSleepActive = true;

    const gpio_num_t wakePin = gpio_num_t(KEYBOARD_SERIAL_RX_PIN);
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);  // Give this manual sleep one wake owner.
    const esp_err_t pinResult = gpio_wakeup_enable(wakePin, GPIO_INTR_LOW_LEVEL);
    const esp_err_t sourceResult = pinResult == ESP_OK
        ? esp_sleep_enable_gpio_wakeup()
        : pinResult;
    if (sourceResult != ESP_OK) {
        Serial.printf("[sleep] GPIO%d wake setup failed: %d\n",
                      KEYBOARD_SERIAL_RX_PIN, int(sourceResult));
        gpio_wakeup_disable(wakePin);
        systemLightSleepActive = false;
        return;
    }

    Serial.println("[sleep] slave requested paired low-power mode");
    Serial.flush();
    telnetClient.stop();                           // Close the socket before intentionally stopping Wi-Fi.
    ledSetTelnetConnected(false);
    WiFi.disconnect(false, false);                 // Preserve saved credentials while releasing the C6 radio.
    WiFi.mode(WIFI_OFF);
    ledSetWifiConnected(false);

    const bool ampWasEnabled =
        digitalRead(AUDIO_AMP_ENABLE_PIN) == AUDIO_AMP_ENABLED_LEVEL;
    DollAudioHardware::setAmplifierEnabled(false); // GPIO30 shutdown is active high on CrowPanel V1.1.
    ledPrepareForSleep();
    displaySetSleeping(true);

    const esp_err_t sleepResult = esp_light_sleep_start();  // Returns with RAM and tasks preserved.

    gpio_wakeup_disable(wakePin);                  // Ordinary keyboard traffic is no longer a wake source.
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_GPIO);
    displaySetSleeping(false);
    DollAudioHardware::setAmplifierEnabled(ampWasEnabled);

    WiFi.mode(WIFI_STA);                           // Reconnect without holding the restored display here.
    WiFi.setAutoReconnect(false);
    WiFi.reconnect();                              // Existing maintenance logic handles a slow association.
    telnetServer.begin();
    telnetServer.setNoDelay(true);
    ledService();

    Serial.printf("[sleep] main unit awake (cause=%d, result=%d)\n",
                  int(esp_sleep_get_wakeup_cause()), int(sleepResult));
    systemLightSleepActive = false;
}
