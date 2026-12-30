// ============================================================
// gyro_input.cpp — optional gyro (MPU6050 GY-521) tilt navigation
//
// I2C transport + register-level init for the MPU-6050 on the shared
// display bus (Wire is brought up by boot_report.cpp before HAL
// begin()). Decision logic (angles, calibration gate, hysteresis,
// debounce, rate limiting) lives in gyro_math.cpp — pure and host-
// tested. This file contains only what touches the hardware.
//
// Register correctness note: the provisional driver read 0x45/0x47
// labelling them "accel Y/Z"; those are actually GYRO_YOUT_H/ZOUT_H.
// This driver burst-reads ACCEL_XOUT_H (0x3B) for accel and skips the
// two temperature bytes, exactly per the MPU-6050 register map.
// ============================================================
#include "gyro_input.h"

#include <Wire.h>

namespace hal {

namespace {
// Calibration window: 50 samples ~4 ms apart (~200 ms). Must match
// GyroTiltEngine's internal kCalSamples (50) or feedCalibration()
// would never finalize.
constexpr uint32_t kCalSamples = 50;
constexpr uint32_t kCalStepMs = 4;
}  // namespace

GyroInput::GyroInput(const hw::HardwareProfile& profile)
    : p_(profile), engine_() {}

bool GyroInput::begin() {
  ready_ = false;
  consecutiveErrors_ = 0;
  if (!p_.gyroPresent || p_.gyroDriver == nullptr ||
      strcmp(p_.gyroDriver, "mpu6050") != 0)
    return false;  // profile ships without a gyro — nothing to probe

  // 1. ACK probe on the shared bus (device absent -> optional, skip).
  Wire.beginTransmission(p_.gyroI2cAddr);
  if (Wire.endTransmission() != 0) return false;

  // 2. Identity check: a real MPU-6050 answers WHO_AM_I = 0x68.
  //    (AD0 tied high moves the device to 0x69 and it will NACK here,
  //    so wiring mistakes fail safely instead of misbehaving.)
  uint8_t id = 0;
  if (!readRegs(kRegWhoAmI, &id, 1) || id != kMpu6050WhoAmI) return false;

  // 3. Init sequence (MPU-6050 register map / datasheet):
  //    - PWR_MGMT_1: clear SLEEP, clock = PLL with X-gyro reference
  //    - PWR_MGMT_2: all axes enabled
  //    - CONFIG: DLPF_CFG=3 -> 44 Hz accel/42 Hz gyro low-pass
  //    - SMPLRT_DIV: 1 kHz / (1+9) = 100 Hz output rate
  //    - GYRO_CONFIG ±250 dps, ACCEL_CONFIG ±2 g — the fixed scales
  //      gyro_math.h relies on (kGyroLsbPerDps).
  if (!writeReg(kRegPwrMgmt1, 0x01)) return false;
  delay(10);
  if (!writeReg(kRegPwrMgmt2, 0x00)) return false;
  if (!writeReg(kRegConfig, 0x03) || !writeReg(kRegSmplrtDiv, 0x09) ||
      !writeReg(kRegGyroConfig, 0x00) || !writeReg(kRegAccelConfig, 0x00)) {
    return false;
  }
  delay(10);

  // 4. Gyro bias calibration (~200 ms, boot screen is up; the device
  //    must be still — a moved device fails the variance gate and the
  //    engine falls back to bias 0 with the motion gate active).
  engine_.reset();
  engine_.startCalibration();
  GyroSample s;
  for (uint32_t i = 0; i < kCalSamples; ++i) {
    if (!readSample(&s)) return false;  // bus died mid-calibration
    engine_.feedCalibration(s.gx, s.gy, s.gz);
    delay(kCalStepMs);
  }

  ready_ = true;
  return true;
}

bool GyroInput::writeReg(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(p_.gyroI2cAddr);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

bool GyroInput::readRegs(uint8_t reg, uint8_t* buf, uint8_t len) {
  Wire.beginTransmission(p_.gyroI2cAddr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;  // repeated start
  if (Wire.requestFrom((int)p_.gyroI2cAddr, (int)len) != len) return false;
  for (uint8_t i = 0; i < len; ++i) buf[i] = Wire.read();
  return true;
}

bool GyroInput::readSample(GyroSample* out) {
  uint8_t b[kSensorFrameBytes];
  if (!readRegs(kRegAccelXoutH, b, kSensorFrameBytes)) return false;
  out->ax = (int16_t)((b[0] << 8) | b[1]);
  out->ay = (int16_t)((b[2] << 8) | b[3]);
  out->az = (int16_t)((b[4] << 8) | b[5]);
  // b[6..7] = temperature, skipped (read as part of the burst window)
  out->gx = (int16_t)((b[8] << 8) | b[9]);
  out->gy = (int16_t)((b[10] << 8) | b[11]);
  out->gz = (int16_t)((b[12] << 8) | b[13]);
  return true;
}

InputEvent GyroInput::poll(uint32_t now) {
  if (!ready_) return InputEvent::NONE;
  GyroSample s;
  if (!readSample(&s)) {
    // Tolerate transient bus glitches; after repeated failures the
    // sensor auto-disables (hot-unplug safe) until the next boot.
    if (++consecutiveErrors_ >= kMaxConsecutiveErrors) ready_ = false;
    return InputEvent::NONE;
  }
  consecutiveErrors_ = 0;
  return engine_.update(s, now);
}

}  // namespace hal
