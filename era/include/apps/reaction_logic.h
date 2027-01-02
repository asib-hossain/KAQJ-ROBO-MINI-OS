// ============================================================
// reaction_logic.h — Reaction Test game logic (pure, host-testable)
//
// The robot shows a waiting expression; after a RANDOM delay the GO signal
// appears; the player touches as fast as possible. Any contact during
// the wait phase is a false start (detected instantly via the PRESS
// event). Result = reaction time in milliseconds.
//
// Result screen (owner update — result display duration):
//   - the result stays visible for RESULT_DISPLAY_MS (named constant,
//     ~5 s); if no touch occurs the hub returns to the select list
//     automatically after that window (timestamp-driven, non-blocking);
//   - a TAP after RESULT_GUARD_MS restarts the round early ("tap:
//     again" convention); LONG_HOLD exits (handled by the hub);
//   - RESULT_GUARD_MS is the anti-double-touch guard: the contact that
//     ENDED the round is usually still releasing when the result
//     appears, and its release TAP must not skip the result the
//     instant it is shown (owner-reported accidental skips).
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
  // Owner update: the final reaction time / result stays on screen for
  // this window before the hub auto-returns to the select list. Named
  // constant so the duration is adjustable in one place.
  static constexpr uint32_t RESULT_DISPLAY_MS = 5000;
  // Anti-double-touch guard: TAP restarts are ignored this long after
  // the result appeared (the ending contact's own release TAP cannot
  // skip the result). Far below RESULT_DISPLAY_MS and well above any
  // quick release classification.
  static constexpr uint32_t RESULT_GUARD_MS = 700;

  const ReactionState& state() const { return s_; }

  void reset(uint32_t now);  // start a fresh round (WAIT phase)

  // PRESS = contact detected; TAP = short release (restart on result,
  // after the guard window).
  void update(uint32_t now, hal::InputEvent ev);

  // Timestamp of the transition onto the result screen (0 = not
  // finished). The hub derives the auto-return deadline and the caller
  // tests derive the guard window from it.
  uint32_t finishedAt() const { return finishedAt_; }

 private:
  uint32_t rnd(uint32_t lo, uint32_t hi);  // [lo, hi)
  ReactionState s_{};
  uint32_t goAt_ = 0;      // timestamp of the GO signal
  uint32_t waitUntil_ = 0;
  uint32_t finishedAt_ = 0;  // result-screen entry timestamp
  uint32_t lcg_ = SEED;
};

}  // namespace os
