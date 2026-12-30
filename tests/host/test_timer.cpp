// ============================================================
// test_timer.cpp — offline timer model + app gesture mapping
// (host build; the alert path is exercised against a PWM-profile
// AudioOutput whose LEDC calls are compiled out)
// ============================================================
#include <string.h>

#include "apps/timer_app.h"
#include "apps/timer_model.h"

#include "os_config/hardware_profiles_gen.h"

#include "test_main.h"

using hal::InputEvent;
using os::TimerModel;
using os::TimerPhase;

namespace {

// ---- model: presets + phases ----
void runTimerModelTests() {
  TimerModel m;
  m.reset(0);
  CHECK(m.phase() == TimerPhase::SET);
  CHECK(m.presetIndex() == 0);
  CHECK(m.durationMs() == 10000);
  CHECK(m.remainingMs() == 10000);

  // Preset cycling wraps over all 7 slots.
  m.nextPreset(0);
  CHECK(m.presetIndex() == 1);
  CHECK(m.durationMs() == 30000);
  m.nextPreset(0);  // 60s
  m.nextPreset(0);  // 120s
  m.nextPreset(0);  // 180s
  m.nextPreset(0);  // 300s
  m.nextPreset(0);  // 600s
  CHECK(m.durationMs() == 600000);
  m.nextPreset(0);  // wrap to 10s
  CHECK(m.presetIndex() == 0);
  m.nextPreset(0);
  CHECK(m.durationMs() == 30000);

  // nextPreset ignored outside SET.
  m.start(1000);
  CHECK(m.phase() == TimerPhase::RUNNING);
  m.nextPreset(1000);
  CHECK(m.durationMs() == 30000);

  // Countdown advances; pause freezes; resume continues.
  m.tick(2000);
  CHECK(m.remainingMs() == 29000);
  m.pause(2000);
  CHECK(m.phase() == TimerPhase::PAUSED);
  m.tick(5000);
  CHECK(m.remainingMs() == 29000);  // frozen
  m.resume(5000);
  CHECK(m.phase() == TimerPhase::RUNNING);
  m.tick(5100);
  CHECK(m.remainingMs() == 28900);

  // Reset returns to SET with the full duration restored.
  m.resetToSet();
  CHECK(m.phase() == TimerPhase::SET);
  CHECK(m.remainingMs() == m.durationMs());

  // Completion: phase DONE exactly once, edge flag fires once.
  m.start(10000);
  CHECK(m.phase() == TimerPhase::RUNNING);
  m.tick(10000 + 29999);
  CHECK(m.phase() == TimerPhase::RUNNING);
  CHECK(!m.justFinished());
  m.tick(10000 + 30000);
  CHECK(m.phase() == TimerPhase::DONE);
  CHECK(m.remainingMs() == 0);
  CHECK(m.justFinished());   // edge fires
  CHECK(!m.justFinished());  // ... exactly once

  // Reset from DONE acknowledges.
  m.resetToSet();
  CHECK(m.phase() == TimerPhase::SET);

  // formatRemaining output shape.
  char buf[8];
  m.nextPreset(0);  // 60s preset (index 1 after wrap above: 30s?)
  // (preset index currently 2 after the nextPreset above; just check shape)
  m.formatRemaining(buf, sizeof(buf));
  CHECK(buf[0] >= '0' && buf[0] <= '9');
  TimerModel f;
  f.reset(0);
  f.formatRemaining(buf, sizeof(buf));
  CHECK(strcmp(buf, "0:10") == 0);
}

// App-level gesture mapping against a PWM-profile audio (present) so
// the alert path runs, plus a NONE-profile path where the alert is
// silent but the timer still works.
void runTimerAppScenario(hal::AudioOutput& audio) {
  os::TimerApp app;
  app.bindAudio(&audio);
  app.begin();
  CHECK(app.model().phase() == TimerPhase::SET);

  // SET: TAP cycles, MEDIUM_HOLD starts.
  const uint8_t p0 = app.model().presetIndex();
  app.update(1000, InputEvent::TAP);
  CHECK(app.model().presetIndex() == (uint8_t)((p0 + 1) % TimerModel::PRESET_COUNT));
  app.update(1100, InputEvent::MEDIUM_HOLD);
  CHECK(app.model().phase() == TimerPhase::RUNNING);

  // RUNNING: TAP pauses, TAP resumes, MEDIUM_HOLD resets.
  app.update(2000, InputEvent::TAP);
  CHECK(app.model().phase() == TimerPhase::PAUSED);
  app.update(2500, InputEvent::TAP);
  CHECK(app.model().phase() == TimerPhase::RUNNING);
  app.update(3000, InputEvent::MEDIUM_HOLD);
  CHECK(app.model().phase() == TimerPhase::SET);

  // Drive to completion (30 s preset is index 1).
  app.update(3100, InputEvent::MEDIUM_HOLD);  // start (30 s)
  uint32_t t = 3100;
  while (app.model().phase() != TimerPhase::DONE && t < 40000) {
    app.update(t, InputEvent::NONE);
    t += 100;
  }
  CHECK(app.model().phase() == TimerPhase::DONE);
  // Alert scheduled when audio is present; with absent audio the timer
  // still completes but the alert is silent by design.
  CHECK(app.alertActive() == audio.present());

  // Alert melody is silent again after the acknowledge tap.
  app.update(t, InputEvent::TAP);
  CHECK(app.model().phase() == TimerPhase::SET);
  CHECK(!app.alertActive());

  // Idle: the buzzer is silent when no melody runs (present audio).
  app.update(t + 1000, InputEvent::NONE);
  CHECK(!app.alertActive());
}

}  // namespace

void run_timer_tests() {
  runTimerModelTests();

  // ---- app-level gesture mapping (alert audible: PWM profile) ----
  {
    const hw::HardwareProfile& pwmP =
        hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER;
    hal::AudioOutput pwm(pwmP);
    CHECK(pwm.begin());
    runTimerAppScenario(pwm);
    // Idle silence: after everything is acknowledged, no tone runs.
    CHECK(!pwm.toneActive());
  }

  // ---- app-level gesture mapping with audio ABSENT (graceful) ----
  {
    const hw::HardwareProfile& noneP = hw::profiles::PROFILE_C3_SSD1306;
    hal::AudioOutput none(noneP);
    runTimerAppScenario(none);  // timer works, alert is silent
  }
}
