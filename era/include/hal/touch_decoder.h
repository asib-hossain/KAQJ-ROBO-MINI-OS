// ============================================================
// touch_decoder.h — pure touch-gesture state machine (brand-free)
//
// Host-testable core of the TTP223 touch HAL. Input is the debounced
// raw contact level; output is the shell InputEvent stream.
//
// CLASSIC mode (home + menu screens; exact legacy behavior):
//   PRESS — contact confirmed (debounce)
//   TAP   — release after a contact of [DEBOUNCE_MS, TAP_MS)
//   HOLD  — fired EXACTLY ONCE after HOLD_MS of continuous contact
//
// PATTERN mode (app screens; three release-classified gestures):
//   PRESS       — contact confirmed
//   TAP         — release with duration [DEBOUNCE_MS, TAP_MS)
//   MEDIUM_HOLD — release with duration [TAP_MS, MEDIUM_MS)
//   LONG_HOLD   — release with duration >= MEDIUM_MS
//   (nothing is fired while the contact is still down, so a game can
//   distinguish a medium from a long hold reliably)
//
// Both edges are debounced: a level dip shorter than DEBOUNCE_MS never
// splits one physical press into two, and a re-press within DEBOUNCE_MS
// of a confirmed release is chatter and is ignored.
// ============================================================
#pragma once

#include <stdint.h>

#include "hal/input_hal.h"

namespace hal {

class TouchDecoder {
 public:
  // Constants shared with TouchInput (600 ms tap/hold boundary matches
  // os::TOUCH_TAP_MS / os::TOUCH_HOLD_MS; 1200 ms medium/long boundary
  // matches os::TOUCH_MEDIUM_MS).
  static constexpr uint32_t DEBOUNCE_MS = 30;
  static constexpr uint32_t TAP_MS = 600;
  static constexpr uint32_t HOLD_MS = 600;
  static constexpr uint32_t MEDIUM_MS = 1200;

  TouchDecoder();

  void reset();

  // Gesture mode switch. Classic is the default (boot-safe); the shell
  // enables pattern mode on app screens. Switching mode mid-press is
  // safe: the in-flight press keeps its pressStart_ and is classified
  // by the mode active at its release.
  void setPatternMode(bool on) { patternMode_ = on; }
  bool patternMode() const { return patternMode_; }

  // Advance the state machine with the current contact level at `now`.
  // Returns at most one event per call; HOLD is one-shot per press.
  InputEvent feed(bool level, uint32_t now);

  bool pressed() const { return phase_ != Phase::IDLE; }

  // True while a contact is confirmed down (phase DOWN). Used by the
  // shell renderer for the non-blocking hold-progress overlay.
  bool contactActive() const { return phase_ == Phase::DOWN; }
  uint32_t contactStartMs() const { return pressStart_; }

  // Duration of the gesture that produced the most recent TAP /
  // MEDIUM_HOLD / LONG_HOLD (contact time to level drop). Gives the
  // face-reaction policy the "lingering tap" signal without re-timing
  // in the shell. 0 until the first classified gesture.
  uint32_t lastGestureMs() const { return lastGestureMs_; }

 private:
  enum class Phase : uint8_t { IDLE, DOWN, RELEASE_PENDING };

  Phase phase_;
  bool patternMode_;
  bool holdFired_;       // classic: HOLD already emitted for this press
  bool everReleased_;    // chatter guard needs a first release anchor
  uint32_t pressStart_;
  uint32_t releaseStart_;
  uint32_t lastRelease_;
  uint32_t lastGestureMs_ = 0;
};

}  // namespace hal
