// ============================================================
// gyro_input.h — optional gyro (accelerometer) tilt navigation
//
// STATUS: OPTIONAL HARDWARE — only active when the hardware profile
// declares gyro.present=true AND the device ACKs on the bus. Default
// profiles ship with gyro disabled; enabling it is a profile JSON edit
// + rebuild, never an OS change. Implementation targets the common
// MPU-6050 register set; considered PROVISIONAL until hardware evidence.
// ============================================================
#pragma once

#include <Arduino.h>

#include "hal/input_hal.h"

namespace hal {

class GyroInput : public InputHAL {
 public:
  explicit GyroInput(const hw::HardwareProfile& profile);

  bool begin() override;               // probe + wake; false -> disabled
  InputEvent poll(uint32_t now) override;
  const char* name() const override { return p_.gyroDriver; }
  bool ready() const override { return ready_; }

 private:
  bool readTilt(int16_t* ay, int16_t* az);

  hw::HardwareProfile p_;
  bool ready_;
  uint32_t lastEventTime_;
};

}  // namespace hal
