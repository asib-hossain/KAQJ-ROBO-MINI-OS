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

// ------------------------------------------------------------
// GyroSamplingGate — pure MPU-6050 data-ready sampling protocol
// (host-tested; the firmware driver GyroInput consults it before
// every register transaction).
//
// WHY: the sensor updates its output registers at the configured
// 100 Hz sample rate (one new frame every 10 ms), while the shell
// loop polls far faster (and slows below 100 Hz while rendering).
// Naively reading the registers on every loop poll therefore (a)
// feeds the SAME stale frame to the tilt engine several times —
// letting the debounce counter advance multiple steps per physical
// sample — and (b) burns I2C bus time on duplicate reads.
//
// FIX (0.7.0 review): the driver enables the sensor's data-ready
// interrupt source and polls the INT_STATUS register (0x3A). Bit 0
// (DATA_RDY) is set by the sensor exactly when a NEW measurement is
// available and clears when INT_STATUS is read. A 14-byte frame is
// read ONLY after the flag was observed, so every accepted sample is
// a genuinely new 100 Hz measurement — duplicates and stale frames
// can never reach the engine, and the debounce counter advances
// exactly once per physical sample. The flag check itself is rate-
// limited by flagCheckIntervalMs (the sensor cannot produce anything
// new faster than 10 ms; checking more often only wastes bus time
// and CPU), which also bounds wake-from-sleep polling latency.
//
// The gate additionally owns the sensor-health policy:
//   - stall watchdog: no fresh frame for stallMs while the sensor
//     was previously delivering = sensor hung -> auto-disable;
//   - consecutive bus-error strikes: noteBusError()/noteBusOk()
//     implement the auto-disable-after-repeated-I2C-failures rule;
//   - calibration deadline: 50 fresh frames must arrive within
//     calTimeoutMs (100 Hz -> 500 ms nominal; the deadline rejects a
//     wedged/slow sensor at init instead of shipping a bad bias).
// ------------------------------------------------------------
struct GyroSamplingGate {
  uint32_t flagCheckIntervalMs = 4;  // min spacing of INT_STATUS checks
  uint32_t stallMs = 250;            // 25 missed frames = sensor lost
  uint32_t calTimeoutMs = 1500;      // init deadline for 50 fresh frames

  // True when the driver may transact on the bus now (flag-check rate
  // limit; before the first check it is always due).
  bool dueForFlagCheck(uint32_t now) const;
  void noteFlagCheck(uint32_t now);

  // Call once per accepted (flagged, freshly read) frame. Arms the
  // stall watchdog.
  void noteFreshFrame(uint32_t now);

  // True when the sensor was delivering frames and has now been
  // silent for more than stallMs (hung sensor / INT_ENABLE lost).
  // False until the first fresh frame arms the watchdog.
  bool stalled(uint32_t now) const;

  // Consecutive bus-error strikes: returns true when the sensor must
  // auto-disable (kMaxConsecutiveBusErrors in a row). noteBusOk()
  // clears the strike count on any successful transaction.
  bool noteBusError();
  void noteBusOk();

  // Init-phase deadline: true when `accepted` fresh calibration
  // frames have not arrived within calTimeoutMs of `startedMs`
  // (`required` = the calibration sample target, 50).
  bool calTimedOut(uint32_t startedMs, uint32_t now, uint32_t accepted,
                   uint32_t required) const;

  void reset();

 private:
  static constexpr uint8_t kMaxConsecutiveBusErrors = 5;

  uint32_t lastFlagCheckMs_ = 0;
  bool haveFlagCheck_ = false;
  uint32_t lastFreshMs_ = 0;
  bool haveFresh_ = false;
  uint8_t busErrors_ = 0;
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
