// ============================================================
// touch_decoder.cpp — pure touch-gesture state machine
//
// Semantics (see touch_decoder.h):
//   IDLE            — waiting for contact; PRESS on confirmation
//   DOWN            — contact; classic HOLD latches once after HOLD_MS;
//                     pattern mode waits for the release instead
//   RELEASE_PENDING — level dropped; confirmed after DEBOUNCE_MS low,
//                     cancelled (bounce) if the level returns first
// Press duration is measured to the moment the level dropped, so a
// bounce at the end of a press never inflates or splits the gesture.
// ============================================================
#include "hal/touch_decoder.h"

namespace hal {

TouchDecoder::TouchDecoder() { reset(); }

void TouchDecoder::reset() {
  phase_ = Phase::IDLE;
  patternMode_ = false;
  holdFired_ = false;
  everReleased_ = false;
  pressStart_ = 0;
  releaseStart_ = 0;
  lastRelease_ = 0;
}

InputEvent TouchDecoder::feed(bool level, uint32_t now) {
  switch (phase_) {
    case Phase::IDLE:
      if (!level) return InputEvent::NONE;
      // Re-press chatter right after a confirmed release: ignore.
      if (everReleased_ && now - lastRelease_ < DEBOUNCE_MS) {
        return InputEvent::NONE;
      }
      phase_ = Phase::DOWN;
      holdFired_ = false;
      pressStart_ = now;
      return InputEvent::PRESS;  // instant contact event (wake, games)

    case Phase::DOWN:
      if (level) {
        if (!patternMode_ && !holdFired_ && now - pressStart_ >= HOLD_MS) {
          holdFired_ = true;
          return InputEvent::HOLD;  // one-shot per press (classic only)
        }
        return InputEvent::NONE;
      }
      // Level dropped: debounce the release edge.
      releaseStart_ = now;
      phase_ = Phase::RELEASE_PENDING;
      return InputEvent::NONE;

    case Phase::RELEASE_PENDING:
      if (level) {
        // Bounce: contact resumed within the debounce window — the
        // same press continues (holdFired_ state is preserved).
        phase_ = Phase::DOWN;
        return InputEvent::NONE;
      }
      if (now - releaseStart_ >= DEBOUNCE_MS) {
        const uint32_t duration = releaseStart_ - pressStart_;
        phase_ = Phase::IDLE;
        lastRelease_ = now;
        everReleased_ = true;
        if (duration < DEBOUNCE_MS) return InputEvent::NONE;  // glitch
        lastGestureMs_ = duration;
        if (patternMode_) {
          // Release-classified three-gesture language.
          if (duration >= MEDIUM_MS) return InputEvent::LONG_HOLD;
          if (duration >= TAP_MS) return InputEvent::MEDIUM_HOLD;
          return InputEvent::TAP;
        }
        if (!holdFired_ && duration < TAP_MS) return InputEvent::TAP;
      }
      return InputEvent::NONE;
  }
  return InputEvent::NONE;
}

}  // namespace hal
