#include "AudioHardware.h"
#include <Arduino.h>
#include "../BoardPins.h"

namespace {

bool prepared = false;

}  // namespace

bool DollAudioHardware::prepare() {
  if (prepared) return true;

  pinMode(AUDIO_AMP_ENABLE_PIN, OUTPUT);
  digitalWrite(AUDIO_AMP_ENABLE_PIN, AUDIO_AMP_DISABLED_LEVEL);
  prepared = true;
  return true;
}

void DollAudioHardware::setAmplifierEnabled(bool enabled) {
  if (!prepare()) return;
  digitalWrite(AUDIO_AMP_ENABLE_PIN,
               enabled ? AUDIO_AMP_ENABLED_LEVEL : AUDIO_AMP_DISABLED_LEVEL);
}
