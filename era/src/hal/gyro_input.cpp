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
//
// 0.7.0 review fix — DATA-READY SAMPLING: the sensor delivers a new
// measurement every 10 ms (SMPLRT_DIV=9, DLPF on -> 100 Hz), but the
// shell loop polls at its own cadence (faster while idle, slower
// while rendering full frames). Reading the registers on every poll
// therefore handed the SAME stale frame to the tilt engine several
// times (letting the debounce counter advance multiple steps per
// physical sample) and wasted bus time on duplicate reads. The driver
// now enables the sensor's data-ready interrupt source and polls
// INT_STATUS (0x3A): bit 0 (DATA_RDY) is set exactly when a NEW
// measurement is ready and clears when the register is read. A frame
// is read ONLY after that flag was observed, so every accepted sample
// is a genuinely new measurement, calibration collects 50 DISTINCT
// fresh frames, and the debounce counter advances exactly once per
// physical sample. The INT_STATUS check itself is rate-limited to
// every ~4 ms (the sensor cannot produce anything new faster than
// 10 ms), capping bus/CPU usage without adding perceptible latency.
// ============================================================
#include "gyro_input.h"

#include <Wire.h>

namespace hal {

GyroInput::GyroInput(const hw::HardwareProfile& profile)
    : p_(profile), engine_() {}

bool GyroInput::begin() {
  ready_ = false;
  gate_.reset();
  dizzy_.reset();  // Fix 6: the rotation channel starts fresh per init
  dizzyEv_ = GyroDizzyEvent::NONE;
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
  // 4. Data-ready signaling (0.7.0): INT_PIN_CFG = reset defaults
  //    (pulse mode; INT_STATUS clears on an INT_STATUS read) and
  //    INT_ENABLE.DATA_RDY_EN = 1. The INT PIN is not wired on this
  //    board — only the INT_STATUS register flag is consumed. The
  //    flag is verified by construction below: calibration can only
  //    finish if the sensor raised it 50 times, so a device whose
  //    data-ready signaling is broken fails init here (never at
  //    runtime) and the shell continues touch-only.
  if (!writeReg(kRegIntPinCfg, 0x00) || !writeReg(kRegIntEnable, 0x01)) {
    return false;
  }
  // Clear any stale flag from before the interrupt source was enabled
  // so calibration starts on a fresh frame boundary.
  uint8_t st = 0;
  if (!readRegs(kRegIntStatus, &st, 1)) return false;
  delay(10);

  // 5. Gyro bias calibration: 50 DISTINCT data-ready frames (~500 ms
  //    at 100 Hz; the boot screen is up and the device must be still
  //    — a moved device fails the variance gate and the engine falls
  //    back to bias 0 with the motion gate active). The loop never
  //    reads the frame registers without the flag, so duplicates and
  //    stale samples are structurally impossible; a sensor that
  //    cannot deliver 50 fresh frames within the deadline fails init
  //    (timeout) instead of calibrating on stale data.
  engine_.reset();
  engine_.startCalibration();
  const uint32_t calStart = millis();
  GyroSample s;
  for (uint32_t accepted = 0; accepted < kCalSamples;) {
    if (gate_.calTimedOut(calStart, millis(), accepted, kCalSamples)) {
      return false;  // init timeout: sensor too slow / wedged -> disabled
    }
    if (!gate_.dueForFlagCheck(millis())) {
      delay(1);  // wait out the flag-check rate limit (yield, not spin)
      continue;
    }
    gate_.noteFlagCheck(millis());
    if (!readRegs(kRegIntStatus, &st, 1)) return false;  // bus died mid-cal
    if ((st & kIntDataReadyBit) == 0) {
      if (gate_.stalled(millis())) return false;  // silent sensor -> disabled
      delay(1);  // next data-ready window (10 ms apart) — yield, not spin
      continue;
    }
    if (!readSample(&s)) return false;  // bus died mid-calibration
    engine_.feedCalibration(s.gx, s.gy, s.gz);
    gate_.noteFreshFrame(millis());     // arms the runtime stall watchdog
    ++accepted;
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

  // Non-blocking data-ready protocol: rate-limited flag check (the
  // sensor cannot deliver anything new faster than 10 ms; polling the
  // flag more often only burns bus time and CPU), frame read only
  // after a fresh-measurement flag, auto-disable on repeated bus
  // failures (hot-unplug safe) or a stalled sensor.
  if (!gate_.dueForFlagCheck(now)) return InputEvent::NONE;
  gate_.noteFlagCheck(now);

  uint8_t st = 0;
  if (!readRegs(kRegIntStatus, &st, 1)) {
    // Tolerate transient bus glitches; after repeated failures the
    // sensor auto-disables (hot-unplug safe) until the next boot.
    if (gate_.noteBusError()) ready_ = false;
    return InputEvent::NONE;
  }
  gate_.noteBusOk();
  if ((st & kIntDataReadyBit) == 0) {
    // No new measurement since the last accepted frame — nothing to
    // read (this is the normal fast-loop case). A sensor that stopped
    // announcing frames altogether (hung / signaling lost) is
    // auto-disabled by the stall watchdog instead of going silent
    // forever.
    if (gate_.stalled(now)) ready_ = false;
    return InputEvent::NONE;
  }

  GyroSample s;
  if (!readSample(&s)) {
    if (gate_.noteBusError()) ready_ = false;
    return InputEvent::NONE;
  }
  gate_.noteBusOk();
  gate_.noteFreshFrame(now);
  // Phase 1A: remember the accepted frame for the read-only cosmetic
  // copy (lastSample()). A plain struct copy — no protocol, engine or
  // navigation state is touched.
  lastSample_ = s;
  lastSampleValid_ = true;
  // Fix 6: the same fresh frame feeds the separate rotation-gesture
  // channel (pure classifier, one step per accepted sample). At most
  // one START/END per frame; the shell takes it after poll().
  dizzyEv_ = dizzy_.update(s, now);
  return engine_.update(s, now);  // exactly one engine step per new frame
}

}  // namespace hal
