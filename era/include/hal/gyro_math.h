// ============================================================
// gyro_math.h — pure MPU6050 tilt math (host-testable)
//
// The reliable tilt engine behind hal::GyroInput. Deliberately
// hardware-free (no Arduino.h, no Wire.h): the same code runs on the
// ESP32 and in the host test suite, like hal::TouchDecoder.
//
// Design (0.7.0 gyroscope integration):
//   1. CALIBRATION  — at init the driver feeds N raw gyro samples to
//      startCalibration()/feedCalibration(); the per-axis mean becomes
//      the bias (deg/s) and a per-axis variance gate rejects a moving
//      device (bias falls back to 0, calibrated()==false).
//   2. FILTERING    — the tilt angle is atan2(accel axis, accel Z) in
//     the selected mount plane (scale-invariant, absolute, drift-free),
//     smoothed by an EMA. Raw gyro rate is used as a MOTION GATE:
//     while the device is actively moving, tilt triggers are suppressed
//     and the debounce counter resets (no accidental menu events while
//     the owner picks the device up).
//   3. THRESHOLDS   — trigger/release hysteresis (±22° fire, back to
//     ±12° re-arm) so one tilt gesture yields one event.
//   4. DEBOUNCE     — N consecutive qualifying samples must agree
//     before an event fires (a single spike never navigates).
//   5. RATE LIMIT   — after an event fires, the next one is blocked
//     for rateLimitMs (one gesture = one navigation step).
//
// Sign convention (default mount, Y-Z plane): the device is held
// upright (Z ≈ +1 g, screen facing the user). Tilt angle = atan2f(ay, az):
// negative angle = top edge tilts toward the user -> InputEvent::UP
// (menu.prev()), positive = tilts away -> InputEvent::DOWN
// (menu.next()). This matches the sign mapping of the provisional
// driver it replaces. `invert` flips the mapping; `axisX` selects the
// X-Z plane for boards mounted rotated 90°.
// ============================================================
#pragma once

#include <stdint.h>

#include "hal/input_hal.h"

namespace hal {

// MPU-6050 fixed full-scale sensitivities (datasheet, ranges set by
// the driver: ±2 g / ±250 dps). The tilt angle itself is scale-
// invariant; the gyro scale converts raw counts to deg/s.
static constexpr float kGyroLsbPerDps = 131.0f;

// Raw sensor frame as burst-read from the MPU-6050 (14 bytes @ 0x3B).
struct GyroSample {
  int16_t ax;
  int16_t ay;
  int16_t az;
  int16_t gx;
  int16_t gy;
  int16_t gz;
};

struct GyroTune {
  float triggerDeg = 22.0f;       // |angle| must reach this to arm an event
  float releaseDeg = 12.0f;       // |angle| must fall back below this to re-arm
  float maxTiltDeg = 135.0f;      // beyond this (device flipped/face-down) = ignored
  uint8_t debounceSamples = 3;    // consecutive qualifying samples to fire
  uint32_t rateLimitMs = 250;     // min spacing between fired events
  float emaAlpha = 0.5f;          // angle smoothing factor (0 < alpha <= 1)
  float motionDps = 45.0f;        // gyro gate: above this |rate| = "in motion"
  bool axisX = false;             // false: Y-Z plane (default), true: X-Z plane
  bool invert = false;            // flip UP/DOWN mapping
};

class GyroTiltEngine {
 public:
  explicit GyroTiltEngine(const GyroTune& tune = GyroTune());

  // ---- calibration (init phase) ----
  void startCalibration();
  void feedCalibration(int16_t gx, int16_t gy, int16_t gz);
  bool calibrated() const { return calibrated_; }
  float biasDps(int axis) const;  // 0=X 1=Y 2=Z, deg/s (for diagnostics/tests)

  // ---- runtime ----
  void reset();  // clear filter/FSM state (first sample re-seeds the filter)

  // Feed one sensor frame at time `now` (ms). Returns UP/DOWN when a
  // validated tilt gesture fires, else NONE. Safe to call when the
  // sensor read failed (feed zeros only via reset(), never here).
  InputEvent update(const GyroSample& s, uint32_t now);

  // Diagnostics (host tests / serial report).
  float lastAngleDeg() const { return angleEma_; }
  bool latched() const { return latched_; }

 private:
  float accelAngleDeg(float tangent, float az) const;
  float rateDps(int16_t raw, int axis) const;  // bias-corrected, deg/s

  GyroTune tune_;
  // calibration state
  bool calibrating_ = false;
  bool calibrated_ = false;
  uint8_t calCount_ = 0;
  double calSum_[3] = {0, 0, 0};
  double calSumSq_[3] = {0, 0, 0};
  float bias_[3] = {0, 0, 0};  // deg/s
  // runtime state
  bool seeded_ = false;
  float angleEma_ = 0.0f;
  bool latched_ = false;          // fired and waiting for release zone
  uint8_t pending_ = 0;           // consecutive qualifying samples
  uint32_t lastEventMs_ = 0;
  bool haveLastEventMs_ = false;
};

}  // namespace hal
