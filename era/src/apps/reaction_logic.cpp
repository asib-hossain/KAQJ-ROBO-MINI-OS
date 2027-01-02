// ============================================================
// reaction_logic.cpp — Reaction Test game logic
// ============================================================
#include "apps/reaction_logic.h"

namespace os {

uint32_t ReactionLogic::rnd(uint32_t lo, uint32_t hi) {
  // Deterministic LCG (host-testable); hi > lo.
  lcg_ = lcg_ * 1664525u + 1013904223u;
  return lo + (lcg_ >> 8) % (hi - lo);
}

void ReactionLogic::reset(uint32_t now) {
  s_ = ReactionState{};
  s_.roundActive = true;
  s_.waiting = true;
  waitUntil_ = now + rnd(WAIT_MIN_MS, WAIT_MAX_MS);
  goAt_ = 0;
  finishedAt_ = 0;
}

void ReactionLogic::update(uint32_t now, hal::InputEvent ev) {
  if (!s_.roundActive) {
    // Result / false-start screen. TAP restarts the round early — but
    // only after the guard window: the contact that ended the round is
    // usually still releasing when the result appears, and its release
    // TAP must not skip the result the instant it is shown.
    if (ev == hal::InputEvent::TAP &&
        (int32_t)(now - finishedAt_) >= (int32_t)RESULT_GUARD_MS) {
      reset(now);
    }
    return;
  }

  if (s_.waiting) {
    // False start: any contact during the wait phase (instant, via
    // the PRESS event — zero detection latency).
    if (ev == hal::InputEvent::PRESS) {
      s_.roundActive = false;
      s_.waiting = false;
      s_.falseStart = true;
      s_.finished = true;
      finishedAt_ = now;
      return;
    }
    if (now >= waitUntil_) {
      s_.waiting = false;
      s_.goShown = true;
      goAt_ = now;
    }
    return;
  }

  // GO phase: the first contact stops the clock.
  if (ev == hal::InputEvent::PRESS) {
    s_.reactionMs = (uint16_t)(now - goAt_);
    s_.roundActive = false;
    s_.finished = true;
    finishedAt_ = now;
  }
}

}  // namespace os
