#pragma once

// CrowPanel V1.1 audio-power seam shared by the streaming and PCM backends.
// The board's fitted NS4168 amplifiers consume I2S directly, so there is no
// codec register bus to initialise. GPIO30 is their active-low shutdown rail.
namespace DollAudioHardware {

bool prepare();
void setAmplifierEnabled(bool enabled);

}  // namespace DollAudioHardware
