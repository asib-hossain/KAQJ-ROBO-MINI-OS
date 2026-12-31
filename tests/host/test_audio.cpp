// ============================================================
// test_audio.cpp — audio HAL pure-logic tests (host build)
//
// The host build has no LEDC/Arduino layer (compiled out via
// #ifdef ARDUINO), so these tests exercise exactly the logic that
// guards the hardware path: profile gating, begin() idempotency,
// tone() range validation, volume clamping and the non-blocking
// startTone()/tick() state machine (idle = silent).
// ============================================================
#include "hal/audio_hal.h"

#include "os_config/hardware_profiles_gen.h"

#include "test_main.h"

void run_audio_tests() {
  const hw::HardwareProfile& pwmP =
      hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PAM8403;
  const hw::HardwareProfile& noneP = hw::profiles::PROFILE_C3_SSD1306;
  const hw::HardwareProfile& buzzerP =
      hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER;

  // ---- NONE profile: audio is absent, every call is a safe no-op ----
  hal::AudioOutput none(noneP);
  CHECK(none.begin() == false);
  CHECK(none.present() == false);
  CHECK(none.tone(1000, 10) == false);
  CHECK(none.startTone(1000, 10, 0) == false);
  CHECK(none.toneActive() == false);
  none.silence();  // must not crash
  none.tick(1000); // must not crash
  none.setVolume(10);
  CHECK(none.volume() == 10);

  // ---- PWM profile: config validation + clamping (no LEDC on host) ----
  hal::AudioOutput pwm(pwmP);
  CHECK(pwm.volume() == 50);  // profile default
  CHECK(pwm.begin() == true);
  CHECK(pwm.begin() == true);  // idempotent
  CHECK(pwm.present() == true);
  CHECK(pwm.tone(0, 10) == false);        // below 20 Hz
  CHECK(pwm.tone(19, 10) == false);       // below 20 Hz
  CHECK(pwm.tone(20001, 10) == false);    // above 20 kHz
  CHECK(pwm.tone(440, 10) == true);       // valid tone
  CHECK(pwm.tone(1000, 999999) == true);  // ms clamped internally
  CHECK(pwm.toneActive() == false);       // blocking tone leaves idle state
  pwm.silence();

  pwm.setVolume(150);
  CHECK(pwm.volume() == 100);  // clamped high
  pwm.setVolume(0);
  CHECK(pwm.volume() == 0);
  pwm.setVolume(75);
  CHECK(pwm.volume() == 75);

  // Volume is taken from the profile default for a fresh instance.
  hal::AudioOutput fresh(pwmP);
  CHECK(fresh.volume() == 50);
  CHECK(fresh.present() == false);  // begin() not called yet

  // ---- non-blocking startTone() / tick() state machine ----
  hal::AudioOutput nb(pwmP);
  CHECK(nb.begin() == true);
  CHECK(nb.toneActive() == false);

  CHECK(nb.startTone(0, 50, 1000) == false);     // invalid frequency
  CHECK(nb.startTone(30000, 50, 1000) == false);  // invalid frequency
  CHECK(nb.toneActive() == false);               // rejected: stays idle

  CHECK(nb.startTone(1200, 40, 1000) == true);   // touch beep shape
  CHECK(nb.toneActive() == true);
  nb.tick(1039);                                  // still inside the window
  CHECK(nb.toneActive() == true);
  nb.tick(1040);                                  // window over -> silent
  CHECK(nb.toneActive() == false);

  // Retrigger overwrites the pending window (no stuck active state).
  CHECK(nb.startTone(1600, 70, 2000) == true);
  CHECK(nb.startTone(1600, 70, 2030) == true);
  nb.tick(2100);
  CHECK(nb.toneActive() == false);

  // silence() clears an in-flight non-blocking tone immediately.
  CHECK(nb.startTone(2000, 500, 3000) == true);
  CHECK(nb.toneActive() == true);
  nb.silence();
  CHECK(nb.toneActive() == false);
  nb.tick(5000);  // no late stop events after silence
  CHECK(nb.toneActive() == false);

  // ---- duty / volume limits (pwmDutyFor, host-testable protection) ----
  // 0.6.4 BUZZER FIX: the ceiling is clamped to 50% (the symmetric
  // square wave = the maximum acoustic output of a single-ended GPIO
  // drive, the same depth Espressif's ledcWriteTone() uses).
  // Amplifier profile: 50% ceiling (duty = 512 * volume / 100;
  // volume 100 = symmetric square wave).
  CHECK(pwmP.audioMaxDutyPercent == 50);
  CHECK(hal::pwmDutyFor(pwmP, 0) == 0);      // volume 0 = silent
  CHECK(hal::pwmDutyFor(pwmP, 50) == 256);
  CHECK(hal::pwmDutyFor(pwmP, 100) == 512);  // ceiling, never above
  // Passive-buzzer profile: 50% ceiling (0.6.4: the old 40% cap
  // compounded with the old 50% default volume left the pin at ~20%
  // duty depth — the effectively-silent buzzer defect) and profile
  // default volume 100 so the first boot drives the full symmetric
  // square wave. The series resistor (wiring doc) still protects
  // peak current; duty depth controls loudness only.
  CHECK(buzzerP.audioMaxDutyPercent == 50);
  CHECK(buzzerP.audioVolume == 100);
  CHECK(hal::pwmDutyFor(buzzerP, 0) == 0);      // idle silence
  CHECK(hal::pwmDutyFor(buzzerP, 50) == 256);   // half volume = 25% duty
  CHECK(hal::pwmDutyFor(buzzerP, 100) == 512);  // full symmetric drive
  // Duty is monotonic in volume and never exceeds the profile ceiling.
  uint32_t prev = 0;
  for (uint8_t v = 0; v <= 100; v++) {
    const uint32_t d = hal::pwmDutyFor(buzzerP, v);
    CHECK(d >= prev);
    CHECK(d <= hal::pwmDutyFor(buzzerP, 100));
    prev = d;
  }

  // ---- per-tone intensity (pwmDutyForLevel, 0.7.1 mood-sound) ----
  // Level 100 is the exact identity for every volume (the historical
  // behavior of every pre-existing caller); lower levels scale the
  // duty depth down monotonically; 0 is silent; >100 clamps.
  CHECK(hal::pwmDutyForLevel(buzzerP, 100, 100) ==
        hal::pwmDutyFor(buzzerP, 100));
  CHECK(hal::pwmDutyForLevel(buzzerP, 50, 100) ==
        hal::pwmDutyFor(buzzerP, 50));
  CHECK(hal::pwmDutyForLevel(buzzerP, 0, 100) == 0);      // silent volume
  CHECK(hal::pwmDutyForLevel(buzzerP, 100, 50) == 256);   // half drive
  CHECK(hal::pwmDutyForLevel(buzzerP, 100, 25) == 128);   // whisper
  CHECK(hal::pwmDutyForLevel(buzzerP, 100, 0) == 0);      // level silence
  CHECK(hal::pwmDutyForLevel(buzzerP, 100, 200) == 512);  // clamped to 100
  for (uint8_t lvl = 0; lvl < 100; lvl++) {
    CHECK(hal::pwmDutyForLevel(buzzerP, 100, lvl) <=
          hal::pwmDutyForLevel(buzzerP, 100, lvl + 1));  // monotone
  }
  // A fresh buzzer-profile instance starts, runs and returns to
  // idle-silent exactly like the amplifier profile.
  hal::AudioOutput bz(buzzerP);
  CHECK(bz.volume() == 100);  // profile default (0.6.4: full drive)
  CHECK(bz.begin() == true);
  CHECK(bz.present() == true);
  CHECK(bz.startTone(1000, 30, 10) == true);
  CHECK(bz.toneActive() == true);
  bz.tick(39);  // inside window
  CHECK(bz.toneActive() == true);
  bz.tick(40);  // window over -> silent (duty 0 by design)
  CHECK(bz.toneActive() == false);
  // The 4-argument startTone() keeps the same scheduling contract
  // (the per-tone level only shapes the duty depth on hardware).
  CHECK(bz.startTone(150, 40, 100, 30) == true);  // soft growl note
  CHECK(bz.toneActive() == true);
  bz.tick(139);
  CHECK(bz.toneActive() == true);
  bz.tick(140);  // window over -> silent
  CHECK(bz.toneActive() == false);
}
