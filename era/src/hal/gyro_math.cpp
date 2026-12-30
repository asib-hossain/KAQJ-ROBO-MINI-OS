// ============================================================
// gyro_math.cpp — pure MPU6050 tilt math implementation
//
// Hardware-free (host tests link this file directly). See
// gyro_math.h for the design contract: calibration -> EMA-filtered
// absolute tilt angle -> motion gate -> hysteresis + debounce +
// rate-limited event FSM.
// ============================================================
#include "hal/gyro_math.h"

#include <math.h>

namespace hal {

namespace {
constexpr float kPi = 3.14159265358979f;
constexpr float kDegPerRad = 180.0f / kPi;
// Calibration plan: 50 samples over ~200 ms at the configured 100 Hz
// sample rate; a device held still shows gyro noise well under the
// 15 deg/s gate, a device being handled does not.
constexpr uint8_t kCalSamples = 50;
constexpr float kCalStdevLimitDps = 15.0f;
}  // namespace

GyroTiltEngine::GyroTiltEngine(const GyroTune& tune) : tune_(tune) {}

// ---- calibration (init phase) ----

void GyroTiltEngine::startCalibration() {
  calibrating_ = true;
  calibrated_ = false;
  calCount_ = 0;
  calSum_[0] = calSum_[1] = calSum_[2] = 0.0;
  calSumSq_[0] = calSumSq_[1] = calSumSq_[2] = 0.0;
}

void GyroTiltEngine::feedCalibration(int16_t gx, int16_t gy, int16_t gz) {
  if (!calibrating_) return;
  const double raw[3] = {(double)gx, (double)gy, (double)gz};
  for (int i = 0; i < 3; ++i) {
    calSum_[i] += raw[i];
    calSumSq_[i] += raw[i] * raw[i];
  }
  ++calCount_;
  if (calCount_ < kCalSamples) return;

  // Mean and population standard deviation per axis, converted from
  // raw LSB to deg/s. A moving device inflates the stdev -> reject.
  const double n = (double)calCount_;
  float meanDps[3] = {0, 0, 0};
  bool stable = true;
  for (int i = 0; i < 3; ++i) {
    const double mean = calSum_[i] / n;
    const double var = calSumSq_[i] / n - mean * mean;
    const double stdevLsb = sqrt(var > 0.0 ? var : 0.0);
    if ((float)(stdevLsb / kGyroLsbPerDps) > kCalStdevLimitDps) stable = false;
    meanDps[i] = (float)(mean / kGyroLsbPerDps);
  }
  // Assign the triplet atomically: all axes take the measured bias
  // when the device held still, or all take zero when it moved.
  for (int i = 0; i < 3; ++i) bias_[i] = stable ? meanDps[i] : 0.0f;
  calibrated_ = stable;
  calibrating_ = false;
}

float GyroTiltEngine::biasDps(int axis) const {
  if (axis < 0 || axis > 2) return 0.0f;
  return bias_[axis];
}

// ---- GyroSamplingGate: data-ready sampling protocol ----

bool GyroSamplingGate::dueForFlagCheck(uint32_t now) const {
  if (!haveFlagCheck_) return true;  // never checked yet
  return (uint32_t)(now - lastFlagCheckMs_) >= flagCheckIntervalMs;
}

void GyroSamplingGate::noteFlagCheck(uint32_t now) {
  lastFlagCheckMs_ = now;
  haveFlagCheck_ = true;
}

void GyroSamplingGate::noteFreshFrame(uint32_t now) {
  lastFreshMs_ = now;
  haveFresh_ = true;
}

bool GyroSamplingGate::stalled(uint32_t now) const {
  if (!haveFresh_) return false;  // watchdog armed by the first frame
  return (uint32_t)(now - lastFreshMs_) > stallMs;
}

bool GyroSamplingGate::noteBusError() {
  if (busErrors_ < kMaxConsecutiveBusErrors) ++busErrors_;
  return busErrors_ >= kMaxConsecutiveBusErrors;  // auto-disable signal
}

void GyroSamplingGate::noteBusOk() { busErrors_ = 0; }

bool GyroSamplingGate::calTimedOut(uint32_t startedMs, uint32_t now,
                                   uint32_t accepted,
                                   uint32_t required) const {
  if (accepted >= required) return false;
  return (uint32_t)(now - startedMs) > calTimeoutMs;
}

void GyroSamplingGate::reset() {
  lastFlagCheckMs_ = 0;
  haveFlagCheck_ = false;
  lastFreshMs_ = 0;
  haveFresh_ = false;
  busErrors_ = 0;
}

// ---- runtime ----

void GyroTiltEngine::reset() {
  seeded_ = false;
  angleEma_ = 0.0f;
  latched_ = false;
  pending_ = 0;
  haveLastEventMs_ = false;
  lastEventMs_ = 0;
}

float GyroTiltEngine::accelAngleDeg(float tangent, float az) const {
  return atan2f(tangent, az) * kDegPerRad;
}

float GyroTiltEngine::rateDps(int16_t raw, int axis) const {
  return (float)raw / kGyroLsbPerDps - bias_[axis];
}

InputEvent GyroTiltEngine::update(const GyroSample& s, uint32_t now) {
  // 1. absolute tilt angle in the configured mount plane
  const float tangent = tune_.axisX ? (float)s.ax : (float)s.ay;
  const float angle = accelAngleDeg(tangent, (float)s.az);
  // 2. EMA smoothing (first sample seeds the filter exactly)
  if (!seeded_) {
    angleEma_ = angle;
    seeded_ = true;
  } else {
    angleEma_ += tune_.emaAlpha * (angle - angleEma_);
  }
  // 3. motion gate: while the device is actively moving, a tilt event
  //    would be accidental — suppress and break any pending streak.
  const float rx = fabsf(rateDps(s.gx, 0));
  const float ry = fabsf(rateDps(s.gy, 1));
  const float rz = fabsf(rateDps(s.gz, 2));
  if (rx > tune_.motionDps || ry > tune_.motionDps || rz > tune_.motionDps) {
    pending_ = 0;
    return InputEvent::NONE;
  }
  // 4. hysteresis FSM with debounce + rate limit
  const float a = fabsf(angleEma_);
  if (!latched_) {
    const bool inZone = (a >= tune_.triggerDeg) && (a <= tune_.maxTiltDeg);
    const bool rateOk =
        !haveLastEventMs_ || (uint32_t)(now - lastEventMs_) >= tune_.rateLimitMs;
    if (inZone && rateOk) {
      if ((uint8_t)(pending_ + 1) >= tune_.debounceSamples) {
        latched_ = true;
        pending_ = 0;
        lastEventMs_ = now;
        haveLastEventMs_ = true;
        bool up = angleEma_ < 0.0f;
        if (tune_.invert) up = !up;
        return up ? InputEvent::UP : InputEvent::DOWN;
      }
      ++pending_;
      return InputEvent::NONE;
    }
    pending_ = 0;  // streak broken (or waiting out the rate limit)
    return InputEvent::NONE;
  }
  // latched: stay silent until the device returns toward upright
  if (a <= tune_.releaseDeg || a > tune_.maxTiltDeg) latched_ = false;
  return InputEvent::NONE;
}

}  // namespace hal
