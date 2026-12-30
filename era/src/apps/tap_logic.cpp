// ============================================================
// tap_logic.cpp — Tap Challenge game logic
// ============================================================
#include "apps/tap_logic.h"

namespace os {

void TapLogic::reset(uint32_t now) {
  (void)now;
  s_ = TapState{};
  s_.ready = true;
  endAt_ = 0;
}

void TapLogic::update(uint32_t now, hal::InputEvent ev) {
  if (s_.ready) {
    if (ev == hal::InputEvent::TAP) {
      s_.ready = false;
      s_.running = true;
      s_.taps = 0;
      endAt_ = now + DURATION_MS;
    }
    return;
  }

  if (s_.running) {
    if (ev == hal::InputEvent::TAP && now <= endAt_) {
      s_.taps++;  // valid tap (short press released inside the window)
    }
    s_.remainingMs = endAt_ > now ? endAt_ - now : 0;
    if (now >= endAt_) {
      s_.running = false;
      s_.finished = true;
      s_.remainingMs = 0;
    }
    return;
  }

  // Finished: TAP replays (LONG_HOLD exits via the hub).
  if (s_.finished && ev == hal::InputEvent::TAP) {
    reset(now);
  }
}

}  // namespace os
