// ============================================================
// reaction_logic.h — Reaction Test game logic (pure, host-testable)
//
// The robot shows a waiting expression; after a RANDOM delay the GO signal
// appears; the player touches as fast as possible. Any contact during
// the wait phase is a false start (detected instantly via the PRESS
// event). Result = reaction time in milliseconds. TAP on the result
// screen restarts; LONG_HOLD exits (handled by the hub).
// Deterministic LCG so host tests are repeatable.
// ============================================================
#pragma once

#include <stdint.h>

#include "hal/input_hal.h"

namespace os {

struct ReactionState {
  bool roundActive;   // WAIT or GO phase of a round
  bool waiting;       // pre-GO phase (waiting expression)
  bool goShown;       // GO signal is displayed
  bool falseStart;    // touched during the wait phase
  bool finished;      // result screen (or false start screen)
  uint16_t reactionMs;
};

class ReactionLogic {
 public:
  static constexpr uint32_t WAIT_MIN_MS = 2000;
  static constexpr uint32_t WAIT_MAX_MS = 6000;  // exclusive upper bound
  static constexpr uint32_t SEED = 12345;

  const ReactionState& state() const { return s_; }

  void reset(uint32_t now);  // start a fresh round (WAIT phase)

  // PRESS = contact detected; TAP = short release (restart on result).
  void update(uint32_t now, hal::InputEvent ev);

 private:
  uint32_t rnd(uint32_t lo, uint32_t hi);  // [lo, hi)
  ReactionState s_{};
  uint32_t goAt_ = 0;      // timestamp of the GO signal
  uint32_t waitUntil_ = 0;
  uint32_t lcg_ = SEED;
};

}  // namespace os
