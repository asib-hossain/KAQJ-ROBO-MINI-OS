// ============================================================
// gesture_gate.h — one physical gesture, one navigation action
//
// Root cause of the 0.3.0-m2 Games-Hub misnavigation (owner report:
// "double-tap to enter Games instantly opens the first game", "wrong
// game opens", "Jump does not open correctly"):
//
//   Entering an app happens from the MENU with the CLASSIC gesture
//   HOLD, which fires at 600 ms WHILE THE FINGER IS STILL DOWN. The
//   shell then switches to the APP screen and enables PATTERN-mode
//   gesture classification. When the finger finally lifts, the SAME
//   physical press is re-classified in the pattern language — its
//   duration is already >= 600 ms, so the release becomes a
//   MEDIUM_HOLD (or LONG_HOLD for a slower release) — and that event
//   is delivered to the freshly opened app. The games hub treated it
//   as an immediate command: MEDIUM_HOLD opened the selected game
//   (then index 0 = the first game), LONG_HOLD exited again, and TAP
//   moved the selection so a follow-up deliberate select launched a
//   game the user never chose.
//
// Gate semantics (matched to the TouchDecoder lifecycle):
//   - The shell arms the gate ONLY for transitions that happen
//     mid-press (the entering press is still physically down).
//     Transitions caused by release-classified events (the press
//     already ended) never arm, so the next genuine gesture works
//     immediately.
//   - While armed, EVERY decoded gesture event is swallowed, and the
//     first swallowed event disarms the gate (the entering press can
//     produce exactly one release classification).
//   - While armed with no event, the gate stays closed while the
//     press is in flight — including the release-debounce window
//     (RELEASE_PENDING), where the release classification is still
//     about to fire. It reopens if the touch becomes fully idle
//     without ever producing an event (degenerate/glitch presses).
//
// Result: a menu gesture ENTERS an app and nothing else; one physical
// touch can never trigger two navigation actions.
//
// Pure and host-testable: no hardware types, only booleans.
// ============================================================
#pragma once

#include <stdint.h>

namespace os {

class GestureGate {
 public:
  // Arm after a MID-PRESS screen transition: the remainder of the
  // current press (including its release classification) is
  // swallowed. Arming while no press is in flight is harmless — the
  // gate reopens on the next blocked() call.
  void arm() { armed_ = true; }

  // Advance the gate once per input poll.
  //   pressInFlight — true while the touch decoder holds or debounces
  //                   a press (TouchDecoder::pressed(), i.e. phase is
  //                   DOWN or RELEASE_PENDING).
  //   eventPresent  — true when the decoder produced a gesture event
  //                   this poll (PRESS/TAP/HOLD/MEDIUM/LONG).
  // Returns true while the event must be swallowed by the shell.
  bool blocked(bool pressInFlight, bool eventPresent) {
    if (!armed_) return false;
    if (eventPresent) {
      // The entering press's release classification (or a degenerate
      // new event): swallow this one, then reopen.
      armed_ = false;
      return true;
    }
    if (!pressInFlight) {
      // Press ended without ever producing an event: nothing left to
      // swallow — reopen so the next gesture navigates normally.
      armed_ = false;
    }
    return false;  // nothing to swallow this poll
  }

  // Test/inspection.
  bool armed() const { return armed_; }
  void reset() { armed_ = false; }

 private:
  bool armed_ = false;
};

}  // namespace os
