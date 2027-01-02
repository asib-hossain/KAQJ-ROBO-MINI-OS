// ============================================================
// timer_model.cpp — offline countdown timer model
// ============================================================
#include "apps/timer_model.h"

#include <stdio.h>

namespace os {

void TimerModel::reset(uint32_t now) {
  (void)now;
  phase_ = TimerPhase::SET;
  preset_ = 0;
  remaining_ = durationMs();
  endAt_ = 0;
  finishedEdge_ = false;
}

void TimerModel::nextPreset(uint32_t now) {
  (void)now;
  if (phase_ != TimerPhase::SET) return;
  preset_ = (uint8_t)((preset_ + 1) % PRESET_COUNT);
  remaining_ = durationMs();
}

void TimerModel::prevPreset(uint32_t now) {
  (void)now;
  if (phase_ != TimerPhase::SET) return;
  preset_ =
      (uint8_t)((preset_ + PRESET_COUNT - 1) % PRESET_COUNT);
  remaining_ = durationMs();
}

void TimerModel::start(uint32_t now) {
  if (phase_ != TimerPhase::SET) return;
  remaining_ = durationMs();
  endAt_ = now + remaining_;
  finishedEdge_ = false;
  phase_ = TimerPhase::RUNNING;
}

void TimerModel::pause(uint32_t now) {
  if (phase_ != TimerPhase::RUNNING) return;
  remaining_ = endAt_ > now ? endAt_ - now : 0;
  phase_ = TimerPhase::PAUSED;
}

void TimerModel::resume(uint32_t now) {
  if (phase_ != TimerPhase::PAUSED) return;
  endAt_ = now + remaining_;
  phase_ = TimerPhase::RUNNING;
}

void TimerModel::resetToSet() {
  phase_ = TimerPhase::SET;
  remaining_ = durationMs();
  endAt_ = 0;
  finishedEdge_ = false;
}

void TimerModel::tick(uint32_t now) {
  if (phase_ != TimerPhase::RUNNING) return;
  if (now < endAt_) {
    remaining_ = endAt_ - now;
    return;
  }
  remaining_ = 0;
  phase_ = TimerPhase::DONE;
  finishedEdge_ = true;  // the app plays the alert melody on this edge
}

bool TimerModel::justFinished() {
  const bool v = finishedEdge_;
  finishedEdge_ = false;
  return v;
}

void TimerModel::formatRemaining(char* buf, uint8_t n) const {
  const uint32_t totalS = remaining_ / 1000u;
  const uint32_t mm = totalS / 60u;
  const uint32_t ss = totalS % 60u;
  snprintf(buf, n, "%u:%02u", (unsigned)mm, (unsigned)ss);
}

}  // namespace os
