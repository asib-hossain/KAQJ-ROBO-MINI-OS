// ============================================================
// gyro_input.h — optional gyro (MPU6050 GY-521) tilt navigation
//
// STATUS: OPTIONAL HARDWARE — only active when the hardware profile
// declares gyro.present=true AND the device ACKs on the bus AND its
// WHO_AM_I register reads 0x68. Default profiles ship with gyro
// disabled; the owner-facing Super Mini SH1106 profiles enable it.
// A missing or failed sensor is never boot-fatal: begin() returns
// false and the shell continues with touch navigation only.
//
// Reliability stack (0.7.0, replaces the provisional raw-threshold
// driver): proper register init (wake, clock source, DLPF, sample
// rate, full-scale ranges), WHO_AM_I identity check, gyro bias
// calibration with a movement gate, EMA-filtered absolute tilt
// angle, motion suppression, hysteresis thresholds, N-sample
// debounce, event rate limiting, and I2C auto-disable after repeated
// bus failures. The pure decision logic lives in gyro_math.cpp and
// is covered by the host test suite (test_gyro.cpp).
// ============================================================
#pragma once

#include <Arduino.h>

#include "hal/gyro_math.h"
#include "hal/input_hal.h"

namespace hal {

class GyroInput : public InputHAL {
 public:
  explicit GyroInput(const hw::HardwareProfile& profile);

  bool begin() override;               // probe + init + calibrate; false -> disabled
  InputEvent poll(uint32_t now) override;
  const char* name() const override { return p_.gyroDriver; }
  bool ready() const override { return ready_; }

  // Diagnostics: true when the gyro bias calibration passed the
  // still-device variance gate at boot (false = bias zeroed, the
  // engine still works via the absolute accel angle + motion gate).
  bool calibrated() const { return engine_.calibrated(); }

 private:
  // MPU-6050 register map (the subset this driver uses).
  static constexpr uint8_t kRegSmplrtDiv = 0x19;
  static constexpr uint8_t kRegConfig = 0x1A;      // DLPF_CFG
  static constexpr uint8_t kRegGyroConfig = 0x1B;
  static constexpr uint8_t kRegAccelConfig = 0x1C;
  static constexpr uint8_t kRegAccelXoutH = 0x3B;  // 14-byte burst window
  static constexpr uint8_t kRegPwrMgmt1 = 0x6B;
  static constexpr uint8_t kRegPwrMgmt2 = 0x6C;
  static constexpr uint8_t kRegWhoAmI = 0x75;
  static constexpr uint8_t kMpu6050WhoAmI = 0x68;
  static constexpr uint8_t kSensorFrameBytes = 14;  // accel 6 + temp 2 + gyro 6
  static constexpr uint8_t kMaxConsecutiveErrors = 5;

  bool writeReg(uint8_t reg, uint8_t val);
  bool readRegs(uint8_t reg, uint8_t* buf, uint8_t len);
  bool readSample(GyroSample* out);

  hw::HardwareProfile p_;
  GyroTiltEngine engine_;
  bool ready_ = false;
  uint8_t consecutiveErrors_ = 0;
};

}  // namespace hal
