// ============================================================
// gyro_input.cpp — optional gyro tilt navigation
//
// Tilt (Y/Z accel) is translated into UP/DOWN navigation events with a
// rate limiter so one tilt gesture yields one event. Values are raw
// register reads; thresholds are provisional until hardware evidence.
// ============================================================
#include "gyro_input.h"

#include <Wire.h>

namespace hal {

namespace {
constexpr uint8_t MPU_REG_PWR_MGMT_1 = 0x6B;
constexpr uint8_t MPU_REG_ACCEL_YOUT_H = 0x45;  // Y out H (Z follows at 0x47)
constexpr int16_t TILT_THRESHOLD = 4096;        // ~0.25 g at default scale
constexpr uint32_t EVENT_INTERVAL_MS = 180;     // one event per gesture
}  // namespace

GyroInput::GyroInput(const hw::HardwareProfile& profile)
    : p_(profile), ready_(false), lastEventTime_(0) {}

bool GyroInput::begin() {
  ready_ = false;
  if (!p_.gyroPresent || p_.gyroDriver == nullptr ||
      strcmp(p_.gyroDriver, "none") == 0)
    return false;

  Wire.beginTransmission(p_.gyroI2cAddr);
  if (Wire.endTransmission() != 0) return false;  // not on the bus

  // Wake the device (clear sleep bit).
  Wire.beginTransmission(p_.gyroI2cAddr);
  Wire.write(MPU_REG_PWR_MGMT_1);
  Wire.write(0x00);
  if (Wire.endTransmission() != 0) return false;

  ready_ = true;
  return true;
}

bool GyroInput::readTilt(int16_t* ay, int16_t* az) {
  Wire.beginTransmission(p_.gyroI2cAddr);
  Wire.write(MPU_REG_ACCEL_YOUT_H);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)p_.gyroI2cAddr, 4) != 4) return false;
  const uint8_t yh = Wire.read(), yl = Wire.read();
  const uint8_t zh = Wire.read(), zl = Wire.read();
  *ay = (int16_t)((yh << 8) | yl);
  *az = (int16_t)((zh << 8) | zl);
  return true;
}

InputEvent GyroInput::poll(uint32_t now) {
  if (!ready_) return InputEvent::NONE;

  int16_t ay = 0, az = 0;
  if (!readTilt(&ay, &az)) return InputEvent::NONE;

  InputEvent ev = InputEvent::NONE;
  if (ay < -TILT_THRESHOLD) ev = InputEvent::UP;
  else if (ay > TILT_THRESHOLD) ev = InputEvent::DOWN;

  // Rate limit: one navigation event per gesture interval.
  if (ev != InputEvent::NONE) {
    if (now - lastEventTime_ < EVENT_INTERVAL_MS) return InputEvent::NONE;
    lastEventTime_ = now;
    return ev;
  }
  return InputEvent::NONE;
}

}  // namespace hal
