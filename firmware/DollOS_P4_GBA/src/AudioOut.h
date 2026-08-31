#pragma once

#include <Arduino.h>

// PCM sink shared by the .dapp synth and, later, the Game Boy APU. The CrowPanel
// V1.1 drives its two NS4168 amplifiers directly from standard I2S.
//
// Radio.ino owns the streaming I2S engine. A synth/game first asks it to release
// that engine, then begin() claims one controller directly. end() disables the
// amplifier before returning the controller so handoff cannot pop the speakers.
//
// Everything here is failure-soft: if the channel can't be had,
// ready stays false, onSamples() drops silently, and the game runs mute --
// exactly the path cube-boy takes on boards with no audio.
namespace AudioOut {
// 2^21 / 64 exactly -- the only rate where gnuboy's integer cycles-per-sample
// divider comes out whole, so pitch is true. GameBoyHost hands this to
// gnuboy_init and the I2S channel below runs at it, so the emulator's clock and
// the codec's barely drift.
constexpr uint32_t kSampleRate = 32768;

bool begin();
void end();
bool available();
void onSamples(void* buf, size_t len);   // gb_audio_cb_t shape; len = mono int16 count
void onStereoSamples(const int16_t* samples, size_t producedFrames,
                     size_t clockedFrames, int volume); // GBA stereo, safe for core-0 sink task
void setDiscard(bool on);                // true = swallow samples (paused/quitting)
void stats(uint32_t& pushed, uint32_t& dropped, uint32_t& underruns);
}  // namespace AudioOut
