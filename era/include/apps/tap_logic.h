// ============================================================
// tap_logic.h — Tap Challenge game logic (pure, host-testable)
//
// Fixed 10 s window: count how many VALID taps the player makes.
// A valid tap is a short release-classified contact (< 600 ms); holds
// are not counted. Live count + remaining-time bar, final score,
// TAP replays, LONG_HOLD exits (handled by the hub).
// ============================================================
#pragma once

#include <stdint.h>

#include "hal/input_hal.h"

namespace os {

struct TapState {
  bool ready;        // waiting for the first tap to start
  bool running;
  bool finished;
  uint16_t taps;
  uint32_t remainingMs;
};

class TapLogic {
 public:
  static constexpr uint32_t DURATION_MS = 10000;

  const TapState& state() const { return s_; }

  void reset(uint32_t now);  // READY screen

  // TAP = count (READY: start the round) / replay (finished).
  void update(uint32_t now, hal::InputEvent ev);

 private:
  TapState s_{};
  uint32_t endAt_ = 0;
};

}  // namespace os
