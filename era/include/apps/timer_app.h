// ============================================================
// timer_app.h — offline countdown timer application (renderer)
//
// Non-blocking: the model advances from update(now, ev); the end-of-
// time buzzer alert plays through a TuneSequencer started on the
// justFinished() edge. Audio absent -> the timer still works, the
// alert is silent, nothing crashes.
// ============================================================
#pragma once

#include <Adafruit_GFX.h>

#include "apps/app.h"
#include "apps/timer_model.h"
#include "hal/audio_hal.h"
#include "hal/tune.h"

namespace os {

class TimerApp : public App {
 public:
  TimerApp() = default;
  const char* id() const override { return "timer"; }
  const char* title() const override { return "Timer"; }
  void begin() override;
  void update(uint32_t now, hal::InputEvent ev) override;
  void draw(Adafruit_GFX& gfx) override;

  // Wired by the shell after the audio HAL is created (may be nullptr).
  void bindAudio(hal::AudioOutput* audio) { audio_ = audio; }

  // 0.7.0 gyro list navigation: ONLY the SET phase is a selectable
  // list (the duration presets). RUNNING/PAUSED/DONE report false, so
  // a tilt can never disturb an active countdown or the alert.
  bool acceptsGyroNav() const override {
    return model_.phase() == TimerPhase::SET;
  }

  // Test / introspection accessors.
  const TimerModel& model() const { return model_; }
  bool alertActive() const { return tune_.active(); }

 private:
  TimerModel model_;
  hal::TuneSequencer tune_;
  hal::AudioOutput* audio_ = nullptr;
};

}  // namespace os
