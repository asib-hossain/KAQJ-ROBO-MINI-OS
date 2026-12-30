// ============================================================
// sound_test_app.h — PWM audio test application (brand-free)
//
// Plays a short sequence of clearly distinguishable test tones through
// the profile's PWM audio path (LEDC square wave -> analog amplifier
// input such as the PAM8403, or directly into a passive buzzer).
// Non-blocking: notes are scheduled with AudioOutput::startTone() and
// ticked from the shell loop, so the UI never stalls. Audio absent ->
// screen still renders and reports "audio: none"; nothing crashes.
// ============================================================
#pragma once

#include <Adafruit_GFX.h>

#include "apps/app.h"
#include "hal/audio_hal.h"

namespace os {

class SoundTestApp : public App {
 public:
  explicit SoundTestApp(hal::AudioOutput* audio) : audio_(audio) {}

  const char* id() const override { return "sound-test"; }
  const char* title() const override { return "Sound Test"; }
  void begin() override;
  void update(uint32_t now, hal::InputEvent ev) override;
  void draw(Adafruit_GFX& gfx) override;

  // Wired by the shell after the audio HAL is created (may be nullptr).
  void bindAudio(hal::AudioOutput* audio) { audio_ = audio; }

  // Pure sequencing state (exposed for tests / shell introspection).
  bool melodyActive() const { return melodyActive_; }
  uint8_t melodyStep() const { return melodyStep_; }

 private:
  void tickMelody(uint32_t now);

  hal::AudioOutput* audio_;
  bool melodyActive_;
  uint8_t melodyStep_;
  uint32_t nextNoteAt_;
};

}  // namespace os
