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
// rate, full-scale ranges), WHO_AM_I identity check, DATA-READY
// sampling protocol (a frame is read only after the sensor's
// INT_STATUS.DATA_RDY flag announces a NEW measurement, so the 100 Hz
// sample stream can never duplicate or go stale — see
// hal::GyroSamplingGate), gyro bias calibration with a movement gate
// and an init deadline, EMA-filtered absolute tilt angle, motion
// suppression, hysteresis thresholds, N-sample debounce, event rate
// limiting, a no-fresh-frame stall watchdog, and I2C auto-disable
// after repeated bus failures. The pure decision logic lives in
// gyro_math.cpp and is covered by the host test suite (test_gyro.cpp).
// ============================================================
#pragma once

#include <Arduino.h>

#include "hal/gyro_dizzy.h"
#include "hal/gyro_math.h"
#include "hal/input_hal.h"

namespace hal {

class GyroInput : public InputHAL {
 public:
  explicit GyroInput(const hw::HardwareProfile& profile);

  // Probe + init + calibrate; false -> disabled (absent sensor, wrong
  // identity, bus failure, or the calibration deadline expired before
  // 50 fresh data-ready frames arrived). Blocking only here at boot
  // (~0.5 s on a healthy sensor); poll() below never blocks.
  bool begin() override;               // probe + init + calibrate; false -> disabled
  InputEvent poll(uint32_t now) override;
  const char* name() const override { return p_.gyroDriver; }
  bool ready() const override { return ready_; }

  // Diagnostics: true when the gyro bias calibration passed the
  // still-device variance gate at boot (false = bias zeroed, the
  // engine still works via the absolute accel angle + motion gate).
  bool calibrated() const { return engine_.calibrated(); }

  // Fix 6 dizzy channel: the pure rotation-gesture classifier runs
  // BESIDE the tilt engine on the same fresh frames (one update per
  // accepted sample). poll() records at most one START/END transition;
  // takeDizzyEvent() returns and clears it — call exactly once per
  // loop iteration, right after poll(). A slow menu tilt can never
  // produce an event here (see gyro_dizzy.h), and a vigorous rotation
  // is motion-gated out of the tilt engine, so the two channels never
  // confuse each other.
  GyroDizzyEvent takeDizzyEvent() {
    const GyroDizzyEvent e = dizzyEv_;
    dizzyEv_ = GyroDizzyEvent::NONE;
    return e;
  }
  // Diagnostics (not consumed by takeDizzyEvent).
  const GyroDizzyClassifier& dizzy() const { return dizzy_; }

  // ---- Phase 1A cosmetic eye-follow: read-only sample copy ----
  // The most recent ACCEPTED fresh sensor frame (the exact frame the
  // tilt engine and the dizzy classifier consumed this poll). Read-
  // only plumbing for the cosmetic facepack::EyeFollow mapper: no new
  // I2C traffic, no sampling-protocol change, no engine state shared.
  // false before the first accepted frame and after out == nullptr.
  // Stale after auto-disable is harmless — callers gate on ready().
  bool lastSample(GyroSample* out) const {
    if (out == nullptr || !lastSampleValid_) return false;
    *out = lastSample_;
    return true;
  }

 private:
  // MPU-6050 register map (the subset this driver uses).
  static constexpr uint8_t kRegSmplrtDiv = 0x19;
  static constexpr uint8_t kRegConfig = 0x1A;      // DLPF_CFG
  static constexpr uint8_t kRegGyroConfig = 0x1B;
  static constexpr uint8_t kRegAccelConfig = 0x1C;
  static constexpr uint8_t kRegIntPinCfg = 0x37;   // INT pin/routing config
  static constexpr uint8_t kRegIntEnable = 0x38;   // interrupt enables
  static constexpr uint8_t kRegAccelXoutH = 0x3B;  // 14-byte burst window
  static constexpr uint8_t kRegIntStatus = 0x3A;   // interrupt status flags
  static constexpr uint8_t kRegPwrMgmt1 = 0x6B;
  static constexpr uint8_t kRegPwrMgmt2 = 0x6C;
  static constexpr uint8_t kRegWhoAmI = 0x75;
  static constexpr uint8_t kMpu6050WhoAmI = 0x68;
  static constexpr uint8_t kSensorFrameBytes = 14;  // accel 6 + temp 2 + gyro 6

  // Data-ready interrupt source (INT_STATUS bit 0). The INT pin is
  // NOT wired on this board — only the register flag is polled; it is
  // set by the sensor exactly once per new 100 Hz measurement and
  // cleared by reading INT_STATUS, which makes it a reliable
  // "new frame available" signal.
  static constexpr uint8_t kIntDataReadyBit = 0x01;

  // Calibration sample target (must match GyroTiltEngine's internal
  // kCalSamples = 50 or feedCalibration() would never finalize).
  static constexpr uint8_t kCalSamples = 50;

  bool writeReg(uint8_t reg, uint8_t val);
  bool readRegs(uint8_t reg, uint8_t* buf, uint8_t len);
  bool readSample(GyroSample* out);

  hw::HardwareProfile p_;
  GyroTiltEngine engine_;
  GyroDizzyClassifier dizzy_;  // Fix 6: rotation-gesture channel (pure)
  GyroSamplingGate gate_;  // pure sampling/health protocol (gyro_math)
  GyroDizzyEvent dizzyEv_ = GyroDizzyEvent::NONE;  // pending take
  GyroSample lastSample_{};       // Phase 1A: read-only copy (see above)
  bool lastSampleValid_ = false;  // true after the first accepted frame
  bool ready_ = false;
};

}  // namespace hal
