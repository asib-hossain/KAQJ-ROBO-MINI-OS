// ============================================================
// timer_app.cpp — offline countdown timer application
//
// Touch navigation: SET (tap = cycle preset, medium hold = start),
// RUNNING (tap = pause, medium hold = reset), PAUSED (tap = resume,
// medium hold = reset), DONE (tap = acknowledge). LONG_HOLD returns
// to the menu via the shell. 0.7.0 gyro list navigation on the SET
// screen only: gyro DOWN = next preset (same step as TAP), gyro UP =
// previous preset; selection only — a tilt never starts/stops the
// countdown and is not delivered while RUNNING/PAUSED/DONE. The
// end-of-time alert is a short non-blocking melody through the
// passive buzzer; idle = silent. The shell always binds an
// AudioOutput instance (possibly absent / not-present) so tick()
// always has a valid object to talk to.
// ============================================================
#include "apps/timer_app.h"

#include <stdio.h>
#include <string.h>

#include "os_core/os_constants.h"

namespace os {

namespace {

// End-of-time alert: two rising chimes (~2 s total, < TIMER_ALERT_MS).
const hal::TuneNote kAlertNotes[] = {
    {880, 180},  {0, 80},   {1175, 180}, {0, 80},
    {1568, 220}, {0, 140},  {880, 180},  {0, 80},
    {1175, 180}, {0, 80},   {1568, 320},
};
constexpr uint8_t kAlertCount =
    sizeof(kAlertNotes) / sizeof(kAlertNotes[0]);

}  // namespace

void TimerApp::begin() {
  model_.reset(0);
  tune_.stop();
}

void TimerApp::update(uint32_t now, hal::InputEvent ev) {
  model_.tick(now);

  switch (model_.phase()) {
    case TimerPhase::SET:
      if (ev == hal::InputEvent::TAP) model_.nextPreset(now);
      else if (ev == hal::InputEvent::DOWN) model_.nextPreset(now);
      else if (ev == hal::InputEvent::UP) model_.prevPreset(now);
      else if (ev == hal::InputEvent::MEDIUM_HOLD) model_.start(now);
      break;
    case TimerPhase::RUNNING:
      if (ev == hal::InputEvent::TAP) model_.pause(now);
      else if (ev == hal::InputEvent::MEDIUM_HOLD) model_.resetToSet();
      break;
    case TimerPhase::PAUSED:
      if (ev == hal::InputEvent::TAP) model_.resume(now);
      else if (ev == hal::InputEvent::MEDIUM_HOLD) model_.resetToSet();
      break;
    case TimerPhase::DONE:
      if (ev == hal::InputEvent::TAP ||
          ev == hal::InputEvent::MEDIUM_HOLD) {
        tune_.stop();  // acknowledge: silence the alert immediately
        if (audio_ != nullptr) audio_->silence();  // cut a sounding note
        model_.resetToSet();
      }
      break;
  }

  // Buzzer alert on the completion edge (non-blocking melody).
  if (model_.justFinished() && audio_ != nullptr && audio_->present()) {
    tune_.play(kAlertNotes, kAlertCount);
  }
  if (audio_ != nullptr) tune_.tick(now, *audio_);
}

void TimerApp::draw(Adafruit_GFX& gfx) {
  gfx.fillScreen(0);
  gfx.setTextWrap(false);
  gfx.setTextColor(1);
  gfx.setTextSize(1);

  char buf[12];
  const int w = gfx.width();
  const int h = gfx.height();

  if (model_.phase() == TimerPhase::SET) {
    // Duration preset, big, centered + preset slot pips.
    snprintf(buf, sizeof(buf), "%us",
             (unsigned)(model_.durationMs() / 1000u));
    gfx.setTextSize(2);
    int16_t x1, y1;
    uint16_t tw, th;
    gfx.getTextBounds(buf, 0, 0, &x1, &y1, &tw, &th);
    gfx.setCursor((w - tw) / 2, 14);
    gfx.print(buf);
    gfx.setTextSize(1);
    gfx.setCursor((w - tw) / 2, 34);
    gfx.print("duration");
    // Preset pips (filled = selected).
    const uint8_t n = TimerModel::PRESET_COUNT;
    const int pw = 6;
    const int px0 = (w - n * pw) / 2;
    for (uint8_t i = 0; i < n; i++) {
      if (i == model_.presetIndex()) {
        gfx.fillRect(px0 + i * pw, 46, pw - 2, 3, 1);
      } else {
        gfx.drawRect(px0 + i * pw, 46, pw - 2, 3, 1);
      }
    }
    gfx.setCursor(2, h - 8);
    gfx.print("tap next - hold start");
    return;
  }

  // RUNNING / PAUSED / DONE: big remaining countdown + progress bar.
  model_.formatRemaining(buf, sizeof(buf));
  gfx.setTextSize(2);
  int16_t x1, y1;
  uint16_t tw, th;
  gfx.getTextBounds(buf, 0, 0, &x1, &y1, &tw, &th);
  gfx.setCursor((w - tw) / 2, 14);
  gfx.print(buf);
  gfx.setTextSize(1);

  // Progress bar (elapsed fraction filled).
  const uint32_t dur = model_.durationMs();
  const uint32_t rem = model_.remainingMs();
  const uint32_t elapsed = dur > rem ? dur - rem : 0;
  const int bw = w - 16;
  gfx.drawRect(8, 38, bw, 5, 1);
  const int fill = (int)((uint64_t)bw * elapsed / dur);
  if (fill > 0) gfx.fillRect(8, 38, fill, 5, 1);

  const char* label =
      model_.phase() == TimerPhase::RUNNING ? "running"
      : model_.phase() == TimerPhase::PAUSED ? "paused"
                                             : "TIME'S UP!";
  gfx.setCursor((w - (int)strlen(label) * 6) / 2, 48);
  gfx.print(label);

  const char* hint =
      model_.phase() == TimerPhase::RUNNING ? "tap pause - hold reset"
      : model_.phase() == TimerPhase::PAUSED ? "tap resume - hold reset"
                                             : "tap ok";
  gfx.setCursor(2, h - 8);
  gfx.print(hint);
}

}  // namespace os
