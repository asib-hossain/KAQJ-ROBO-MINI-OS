// ============================================================
// sound_test_app.cpp — PWM audio test application
//
// Screen layout (128x64, 6x8 font):
//   Sound Test          (title)
//   audio: pwm|buzzer|none (hardware presence; load from the profile)
//   volume [####  ] 50% (current firmware-side volume)
//   tap = tone          (interaction hint)
//   [note 2/5]          (during tone sequence)
//   hold = back         (navigation hint, footer)
// ============================================================
#include "apps/sound_test_app.h"

#include <stdio.h>
#include <string.h>

#include "os_core/os_constants.h"
#include "os_config/hardware_profile.h"

namespace os {

namespace {

// Short ascending test sequence (C5 - G5 - C6 - E6 - G6). Values in Hz / ms;
// well inside the 20..20000 Hz PWM range and under TONE_MAX_MS each. The
// notes climb in >= 1.19x pitch steps with 40 ms silent gaps so each tone is
// clearly distinguishable on both amplifier and passive-buzzer profiles.
struct Note {
  uint32_t hz;
  uint32_t ms;
};
constexpr Note MELODY[] = {
    {523, 120},   // C5
    {784, 120},   // G5
    {1047, 120},  // C6
    {1319, 120},  // E6
    {1568, 160},  // G6
};
constexpr uint8_t MELODY_LEN = (uint8_t)(sizeof(MELODY) / sizeof(MELODY[0]));
constexpr uint32_t NOTE_GAP_MS = 40;   // silence gap between notes

}  // namespace

void SoundTestApp::begin() {
  melodyActive_ = false;
  melodyStep_ = 0;
  nextNoteAt_ = 0;
  if (audio_ != nullptr) audio_->silence();
}

void SoundTestApp::update(uint32_t now, hal::InputEvent ev) {
  if (ev == hal::InputEvent::TAP) {
    if (audio_ != nullptr && audio_->present() && !melodyActive_) {
      melodyActive_ = true;
      melodyStep_ = 0;
      if (audio_->startTone(MELODY[0].hz, MELODY[0].ms, now)) {
        nextNoteAt_ = now + MELODY[0].ms + NOTE_GAP_MS;
      } else {
        melodyActive_ = false;  // tone rejected: stay silent, stay alive
      }
    }
  }
  tickMelody(now);
}

void SoundTestApp::tickMelody(uint32_t now) {
  if (!melodyActive_) return;
  if (audio_ == nullptr || !audio_->present()) {
    melodyActive_ = false;
    return;
  }
  audio_->tick(now);
  if (now < nextNoteAt_) return;

  melodyStep_++;
  if (melodyStep_ >= MELODY_LEN) {
    melodyActive_ = false;
    audio_->silence();  // guaranteed idle silence after the melody
    return;
  }
  if (!audio_->startTone(MELODY[melodyStep_].hz, MELODY[melodyStep_].ms,
                         now)) {
    melodyActive_ = false;
    audio_->silence();
    return;
  }
  nextNoteAt_ = now + MELODY[melodyStep_].ms + NOTE_GAP_MS;
}

void SoundTestApp::draw(Adafruit_GFX& gfx) {
  gfx.fillScreen(0);
  gfx.setTextWrap(false);
  gfx.setTextSize(1);
  gfx.setTextColor(1);

  gfx.setCursor(2, 2);
  gfx.print(title());

  gfx.setCursor(2, 14);
  if (audio_ == nullptr || !audio_->present()) {
    gfx.print("audio: none");
  } else if (strcmp(hw::profile().audioDevice, "passive-buzzer") == 0) {
    gfx.print("audio: buzzer");
  } else {
    gfx.print("audio: pwm");
  }

  // Volume bar (firmware-side PWM duty depth).
  const uint8_t vol = audio_ != nullptr ? audio_->volume() : 0;
  gfx.setCursor(2, 26);
  gfx.print("volume");
  const int barX = 44;
  const int barW = 52;
  const int barH = 7;
  gfx.drawRect(barX, 25, barW, barH, 1);
  const int fill = (int)((barW - 2) * vol / 100u);
  if (fill > 0) gfx.fillRect(barX + 1, 26, fill, barH - 2, 1);

  gfx.setCursor(2, 38);
  gfx.print("tap = tone");

  if (melodyActive_) {
    gfx.setCursor(2, 48);
    char line[16];
    snprintf(line, sizeof(line), "note %u/%u", (unsigned)(melodyStep_ + 1),
             (unsigned)MELODY_LEN);
    gfx.print(line);
  }

  gfx.setCursor(2, gfx.height() - 8);
  gfx.print("hold = back");
}

}  // namespace os
