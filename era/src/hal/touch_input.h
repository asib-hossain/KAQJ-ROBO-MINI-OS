// ============================================================
// touch_input.h — TTP223-style digital touch input
// ============================================================
#pragma once

#include <Arduino.h>

#include "hal/input_hal.h"
#include "hal/touch_decoder.h"

namespace hal {

class TouchInput : public InputHAL {
 public:
  explicit TouchInput(const hw::HardwareProfile& profile);

  bool begin() override;
  InputEvent poll(uint32_t now) override;
  const char* name() const override { return "touch"; }
  bool ready() const override { return p_.touchPin >= 0; }

  // Gesture mode switch (delegated to the pure decoder). Pattern mode
  // is enabled by the shell on app screens so apps receive the
  // release-classified TAP / MEDIUM_HOLD / LONG_HOLD language.
  void setPatternMode(bool on) { decoder_.setPatternMode(on); }
  bool patternMode() const { return decoder_.patternMode(); }

  // Live contact state for the hold-progress overlay (non-blocking).
  bool contactActive() const { return decoder_.contactActive(); }
  uint32_t contactStartMs() const { return decoder_.contactStartMs(); }

  // True while a press is in flight — confirmed contact OR the
  // release-debounce window (phase DOWN or RELEASE_PENDING). The shell
  // GestureGate uses this to swallow the entering press's release
  // classification after a mid-press screen transition.
  bool pressed() const { return decoder_.pressed(); }

  // Duration of the last classified gesture (TAP/MEDIUM/LONG), used by
  // the touch-reaction policy for the "lingering tap" signal.
  uint32_t lastGestureMs() const { return decoder_.lastGestureMs(); }

 private:
  hw::HardwareProfile p_;
  TouchDecoder decoder_;
};

}  // namespace hal
