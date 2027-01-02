// ============================================================
// audio_pwm.cpp — LEDC PWM tone output (amplifier input or passive buzzer)
//
// ESP32-C3 has no DAC: the PWM square wave IS the audio signal source.
// The same LEDC path serves both supported loads:
//   - analog-input amplifiers (PAM8403): square wave into the amp input
//   - passive buzzers: the buzzer is driven directly from the GPIO
// The output is silent (duty 0) between tones, so an unwired load
// cannot block boot and idle draws no audio current. Host builds
// compile the same validation/clamping/state logic with the LEDC calls
// compiled out (#ifdef ARDUINO).
//
// 0.6.4 BUZZER FIX — why tones were inaudible on the passive-buzzer
// profile and how the tone path works now:
//   ROOT CAUSE (drive depth): the tone used to start with
//   ledcChangeFrequency() + ledcWrite(pin, duty). The profile's
//   "protective" 40% duty ceiling COMPOUNDED with the default 50%
//   volume left the pin at only ~20% duty depth — a quarter of the
//   acoustic energy of the symmetric square wave, further reduced by
//   the series resistor and played at 1-1.6 kHz, well below the
//   buzzer's resonant band. Net effect on hardware: effectively
//   silent ("the passive buzzer is not producing sound").
//   FIX (canonical Core 3.x tone path): tones now START with
//   ledcWriteTone(pin, hz) — the Espressif tone API, which
//   reconfigures the timer to hz AND drives the 50% symmetric square
//   wave in one IDF-verified call — and the volume is then applied as
//   a duty-depth correction with ledcWrite(pin, duty). Volume 100 =
//   full symmetric drive (duty 512/1024 = 50%); volume 0 = silent.
//   The passive-buzzer profile ceiling is 50% (the physical maximum
//   for a single-ended GPIO drive) and its default volume is 100.
//   start, stop and frequency changes therefore all go through
//   IDF-verified APIs; every tone ends with duty 0 (true silence).
//
// Duty / volume limits: on-duty = pwmDutyFor() — the profile's
// audioMaxDutyPercent ceiling (percent of full scale at volume 100,
// clamped to 50 = the symmetric wave) scaled by volume 0..100.
// ============================================================
#include "hal/audio_hal.h"

#ifdef ARDUINO
#include <Arduino.h>
#endif

namespace hal {

namespace {
constexpr uint32_t TONE_MIN_HZ = 20;
constexpr uint32_t TONE_MAX_HZ = 20000;
constexpr uint32_t TONE_MAX_MS = 5000;   // hard cap for a single beep
constexpr uint8_t PWM_RESOLUTION = 10;   // bits; 80 MHz / 1024 -> 78 kHz cap
constexpr uint32_t DUTY_FULL = 1u << PWM_RESOLUTION;  // 1024
constexpr uint32_t IDLE_FREQ_HZ = 1000;  // attach frequency (silent at duty 0)
}  // namespace

uint32_t pwmDutyFor(const hw::HardwareProfile& profile,
                    uint8_t volumePercent) {
  // Ceiling: profile-defined percent of full scale at volume 100
  // (clamped to 50% — the symmetric square wave, the maximum acoustic
  // output of a single-ended 0..3.3 V GPIO drive and the same depth
  // Espressif's ledcWriteTone() uses).
  uint32_t ceilingPct = profile.audioMaxDutyPercent;
  if (ceilingPct > 50u) ceilingPct = 50u;
  const uint32_t ceiling = DUTY_FULL * ceilingPct / 100u;
  return ceiling * volumePercent / 100u;
}

uint32_t pwmDutyForLevel(const hw::HardwareProfile& profile,
                         uint8_t volumePercent, uint8_t levelPercent) {
  // Per-tone intensity: scale the volume-shaped duty further down.
  // level 100 is the identity (duty * 100 / 100 is exact for the whole
  // duty range), 0 is silent; anything above 100 clamps to 100.
  uint32_t level = levelPercent;
  if (level > 100u) level = 100u;
  return pwmDutyFor(profile, volumePercent) * level / 100u;
}

AudioOutput::AudioOutput(const hw::HardwareProfile& profile)
    : p_(profile),
      ready_(false),
      volume_(profile.audioVolume),
      toneActive_(false),
      toneEndAt_(0) {
  if (volume_ > 100) volume_ = 100;
}

bool AudioOutput::begin() {
  if (ready_) return true;
  if (p_.audio != hw::AudioOutputType::PWM || p_.audioPin < 0) return false;
#ifdef ARDUINO
  if (!ledcAttach(static_cast<uint8_t>(p_.audioPin), IDLE_FREQ_HZ,
                  PWM_RESOLUTION)) {
    return false;  // caller logs and continues without audio
  }
  ledcWrite(static_cast<uint8_t>(p_.audioPin), 0);  // silent until a tone runs
#endif
  ready_ = true;
  return true;
}

bool AudioOutput::startTone(uint32_t hz, uint32_t ms, uint32_t now,
                            uint8_t levelPercent) {
  (void)levelPercent;  // duty shaping happens on the ARDUINO path only
  if (!ready_) return false;
  if (hz < TONE_MIN_HZ || hz > TONE_MAX_HZ) return false;
  if (ms > TONE_MAX_MS) ms = TONE_MAX_MS;
#ifdef ARDUINO
  // Canonical Core 3.x tone START: ledcWriteTone() reconfigures the
  // timer to hz and writes the 50% symmetric duty in one call. It
  // returns the frequency the hardware actually achieved (0 = failed).
  const uint32_t actualHz =
      ledcWriteTone(static_cast<uint8_t>(p_.audioPin), hz);
  if (actualHz == 0) return false;
  // Volume + per-tone level = duty-depth shaping from the symmetric
  // wave down to silent (duty 0 at volume 0 or level 0). Always written
  // so the depth exactly matches the current state, whatever the
  // previous tone was. Level 100 is byte-identical to the historical
  // behavior (every pre-existing caller uses the default).
  ledcWrite(static_cast<uint8_t>(p_.audioPin),
            pwmDutyForLevel(p_, volume_, levelPercent));
#endif
  toneActive_ = true;
  toneEndAt_ = now + ms;
  return true;
}

void AudioOutput::tick(uint32_t now) {
  if (!toneActive_) return;
  if (now >= toneEndAt_) {
    toneActive_ = false;
#ifdef ARDUINO
    // Canonical STOP: duty 0 = the output idles silent (constant LOW).
    if (ready_) ledcWrite(static_cast<uint8_t>(p_.audioPin), 0);
#endif
  }
}

bool AudioOutput::tone(uint32_t hz, uint32_t ms) {
  if (!startTone(hz, ms, 0)) return false;
#ifdef ARDUINO
  delay(ms);
  ledcWrite(static_cast<uint8_t>(p_.audioPin), 0);  // back to silent
#endif
  toneActive_ = false;
  toneEndAt_ = 0;
  return true;
}

void AudioOutput::silence() {
  toneActive_ = false;
  toneEndAt_ = 0;
#ifdef ARDUINO
  if (ready_) ledcWrite(static_cast<uint8_t>(p_.audioPin), 0);
#endif
}

void AudioOutput::setVolume(uint8_t percent) {
  volume_ = percent > 100 ? 100 : percent;
}

}  // namespace hal
