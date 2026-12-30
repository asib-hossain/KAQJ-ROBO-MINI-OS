// ============================================================
// input_hal.h — Input HAL (navigation) — brand-free
//
// Unified input model for the single-button (touch) + optional gyro
// hardware of M1 boards:
//   TAP         — release after a short press (< TAP_MS), or gyro is
//                 not mapped to TAP
//   HOLD        — press held >= HOLD_MS (classic home/menu gesture;
//                 fired once while the contact is still down)
//   PRESS       — emitted the moment a contact is confirmed (after
//                 debounce). Gives the shell instant wake-on-touch and
//                 lets games detect false starts with zero latency.
//   MEDIUM_HOLD — release after [HOLD_MS, MEDIUM_MS) of contact
//                 (pattern screens: adjust / game symbol B)
//   LONG_HOLD   — release after >= MEDIUM_MS of contact
//                 (pattern screens: back / game symbol C)
//   UP/DOWN     — gyro tilt navigation (only when the profile has a
//                 gyro and the device ACKs on the bus)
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
  PRESS,
  MEDIUM_HOLD,
  LONG_HOLD,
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
