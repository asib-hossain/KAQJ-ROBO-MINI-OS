// ============================================================
// test_tune.cpp — non-blocking melody sequencer over AudioOutput
// (host build; LEDC calls are compiled out, the scheduling logic is
// what guards the hardware path)
// ============================================================
#include "hal/tune.h"

#include "os_config/hardware_profiles_gen.h"

#include "test_main.h"

void run_tune_tests() {
  const hw::HardwareProfile& pwmP =
      hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER;
  const hw::HardwareProfile& noneP = hw::profiles::PROFILE_C3_SSD1306;

  // ---- absent audio: schedule still walks, never crashes ----
  hal::AudioOutput none(noneP);
  hal::TuneSequencer t0;
  static const hal::TuneNote seq0[] = {{1000, 50}, {1200, 50}};
  t0.play(seq0, 2);
  CHECK(t0.active());
  t0.tick(0, none);   // starts note 0 (startTone no-op)
  CHECK(t0.step() == 0);
  t0.tick(49, none);  // still inside note 0
  CHECK(t0.active() && t0.step() == 0);
  t0.tick(50, none);  // note 0 over -> note 1
  CHECK(t0.active() && t0.step() == 1);
  t0.tick(100, none);  // note 1 over -> done
  CHECK(!t0.active());
  t0.tick(200, none);  // idle ticks are safe
  CHECK(!t0.active());

  // ---- pwm profile: full schedule with silent pause notes ----
  hal::AudioOutput pwm(pwmP);
  CHECK(pwm.begin());
  hal::TuneSequencer t;
  static const hal::TuneNote seq[] = {
      {880, 100}, {0, 50}, {1175, 100},  // note, pause, note
  };
  t.play(seq, 3);
  CHECK(t.active());
  t.tick(1000, pwm);
  CHECK(t.active() && t.step() == 0);
  CHECK(pwm.toneActive());  // 880 Hz started
  t.tick(1099, pwm);
  CHECK(t.step() == 0);
  t.tick(1100, pwm);        // advance to the pause note (no startTone)
  CHECK(t.step() == 1);
  pwm.tick(1100);           // the shell stops the expired tone this loop
  CHECK(!pwm.toneActive()); // previous tone window ended at 1100
  t.tick(1149, pwm);        // pause running
  CHECK(t.step() == 1);
  t.tick(1150, pwm);        // pause over -> note 2 starts
  CHECK(t.step() == 2);
  CHECK(pwm.toneActive());
  t.tick(1249, pwm);
  CHECK(t.step() == 2);
  t.tick(1250, pwm);        // finished
  CHECK(!t.active());
  pwm.tick(1250);           // last tone window over -> silent
  t.tick(2000, pwm);        // idle ticks safe
  CHECK(!t.active());
  CHECK(!pwm.toneActive()); // silent when idle (buzzer protection)

  // ---- stop() silences the schedule immediately ----
  t.play(seq, 3);
  t.tick(3000, pwm);
  CHECK(t.active());
  t.stop();
  CHECK(!t.active());
  t.tick(4000, pwm);
  CHECK(!t.active());

  // ---- empty / null melody is a no-op ----
  t.play(nullptr, 0);
  CHECK(!t.active());
  t.tick(5000, pwm);
  CHECK(!t.active());

  // ---- 0.7.1: per-note intensity rides in the note struct ----
  // Legacy two-field initializers keep the full drive level (level
  // 100); mood patterns may set a lower per-note level and the
  // sequencer forwards it to startTone() unchanged.
  const hal::TuneNote shaped{440, 60, 30};
  CHECK(shaped.hz == 440 && shaped.ms == 60);
  CHECK(shaped.level == 30);
  const hal::TuneNote plain{440, 60};
  CHECK(plain.level == 100);  // NSDMI default = historical behavior
}
