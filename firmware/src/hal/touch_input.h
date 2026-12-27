// ============================================================
// touch_input.h — TTP223-style digital touch input
// ============================================================
#pragma once

#include <Arduino.h>

#include "hal/input_hal.h"

namespace hal {

class TouchInput : public InputHAL {
 public:
  explicit TouchInput(const hw::HardwareProfile& profile);

  bool begin() override;
  InputEvent poll(uint32_t now) override;
  const char* name() const override { return "touch"; }
  bool ready() const override { return p_.touchPin >= 0; }

 private:
  hw::HardwareProfile p_;
  bool pressed_;
  bool holdFired_;
  uint32_t pressStart_;
};

}  // namespace hal
