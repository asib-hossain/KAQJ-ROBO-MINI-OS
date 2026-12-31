// ============================================================
// audio_hal.h — PWM/LEDC audio output HAL (brand-free)
//
// The ESP32-C3 has NO built-in DAC. One LEDC square-wave output on a
// single GPIO feeds the audio device selected by the hardware profile:
//   "amplifier"       — analog-input amplifier board (e.g. PAM8403),
//                       square wave AC-coupled into the amp input
//   "passive-buzzer"  — buzzer driven directly from the GPIO (no amp)
// The tone path is identical; only the load and the duty-depth ceiling
// differ. See BOARD-SUPPORT.md and PASSIVE-BUZZER-WIRING.md.
//
// Audio hardware is optional: a NONE profile, an unconfigured pin or
// any init failure only makes tone()/startTone() return false — boot
// never blocks or crashes because audio is missing.
//
// Two tone paths:
//   tone()      — blocking (boot/CLI beeps); silent (duty 0) on return
//   startTone() — non-blocking (touch feedback, melodies); the caller
//                 must call tick(now) every loop until toneActive()
//                 clears, which writes duty 0 again. The output is
//                 ALWAYS silent (duty 0) when idle — no continuous PWM.
//
// 0.6.4 BUZZER FIX: on ESP builds a tone STARTS with
// ledcWriteTone(pin, hz) (the canonical Core 3.x API: timer reconfig +
// 50% symmetric square wave in one IDF-verified call) and the volume
// is applied as a duty-depth correction with ledcWrite(pin, duty).
// Volume 100 = full symmetric drive; volume 0 = silent; every tone
// ends with duty 0.
//
// GPIO / device protection: the on-duty is pwmDutyFor() — the profile's
// audioMaxDutyPercent ceiling (clamped to 50% = the symmetric wave)
// scaled by volume 0..100. Profiles choose NONE or PWM (and the duty
// ceiling) via config/profiles/*.json.
// ============================================================
#pragma once

#include <stdint.h>

#include "os_config/hardware_profile.h"

namespace hal {

class AudioOutput {
 public:
  explicit AudioOutput(const hw::HardwareProfile& profile);

  // Validate the profile audio configuration and, on ESP builds, attach
  // the LEDC output in silent state. Idempotent. Returns false when the
  // profile has no PWM audio output or the LEDC attach fails.
  bool begin();

  // True after a successful begin() on a PWM profile.
  bool present() const { return ready_; }

  // Blocking beep: square wave at hz for ms, then silent again.
  // Returns false when audio is absent or hz is outside 20..20000.
  bool tone(uint32_t hz, uint32_t ms);

  // Non-blocking beep: starts the square wave and returns immediately.
  // Call tick(now) from the main loop; the tone stops itself (duty 0)
  // once ms elapsed. Same validation as tone().
  // levelPercent (0.7.1 mood-sound update): optional PER-TONE duty-depth
  // scaling for expressive intensity (soft whisper -> full drive). It
  // scales THIS tone's on-duty only — the global volume setting is
  // never touched, so other sound surfaces are unaffected. Default 100
  // = exactly the historical behavior (every pre-existing caller).
  bool startTone(uint32_t hz, uint32_t ms, uint32_t now,
                 uint8_t levelPercent = 100);

  // Stop an in-flight startTone once its time has elapsed. Safe to call
  // every loop iteration; no-op when idle.
  void tick(uint32_t now);

  // True while a startTone() beep is still sounding.
  bool toneActive() const { return toneActive_; }

  // Force the silent state (duty 0). Safe to call at any time.
  void silence();

  // Set volume 0..100 (clamped). Firmware-side loudness control via PWM
  // duty depth; the amplifier's own gain/pot stays the coarse control.
  void setVolume(uint8_t percent);
  uint8_t volume() const { return volume_; }

 private:
  const hw::HardwareProfile& p_;
  bool ready_;
  uint8_t volume_;
  bool toneActive_;
  uint32_t toneEndAt_;
};

// LEDC on-duty for a tone: profile duty ceiling (audioMaxDutyPercent of
// full scale) scaled by volume 0..100. Pure function so host tests can
// verify the protective duty limits without LEDC hardware. Returns 0
// (silent) at volume 0 and never exceeds the ceiling at volume 100.
uint32_t pwmDutyFor(const hw::HardwareProfile& profile, uint8_t volumePercent);

// Same duty, further scaled by a per-tone intensity level 0..100 (0.7.1
// mood-sound update): the expressive duty-depth shaping used by the
// mood sound patterns (soft whisper -> full drive). Pure and host-
// testable. level 100 returns EXACTLY pwmDutyFor(profile, volume); a
// level above 100 is clamped to 100. The global volume state is never
// read or written here beyond the passed-in value.
uint32_t pwmDutyForLevel(const hw::HardwareProfile& profile,
                         uint8_t volumePercent, uint8_t levelPercent);

}  // namespace hal
