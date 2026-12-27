// ============================================================
// input_hal.h — Input HAL (navigation) — brand-free
//
// Unified input model for the single-button (touch) + optional gyro
// hardware of M1 boards:
//   TAP   — short press (< TAP_MS), or gyro is not mapped to TAP
//   HOLD  — press held >= HOLD_MS
//   UP/DOWN — gyro tilt navigation (only when the profile has a gyro
//             and the device ACKs on the bus)
// The router merges touch + gyro into one event stream for the OS shell.
// ============================================================
#pragma once

#include <stdint.h>

#include "os_config/hardware_profile.h"

namespace hal {

enum class InputEvent : uint8_t {
  NONE,
  TAP,
  HOLD,
  UP,
  DOWN
};

class InputHAL {
 public:
  virtual ~InputHAL() {}
  virtual bool begin() = 0;
  virtual InputEvent poll(uint32_t now) = 0;
  virtual const char* name() const = 0;
  virtual bool ready() const = 0;
};

}  // namespace hal
