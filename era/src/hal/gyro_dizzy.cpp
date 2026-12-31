// ============================================================
// gyro_dizzy.cpp — pure MPU6050 rotation-gesture classifier
//
// Companion detector to the tilt navigation engine (gyro_math.cpp,
// untouched): classifies a SUSTAINED VIGOROUS rotation — the "dizzy"
// gesture — from the same fresh 100 Hz sample stream, with thresholds,
// vigor-accumulation debounce, a dwell window and a settle-hysteresis
// release. See gyro_dizzy.h for the full rationale and the
// menu-navigation separation argument.
// ============================================================
#include "hal/gyro_dizzy.h"

#include <stdlib.h>

namespace hal {

GyroDizzyClassifier::GyroDizzyClassifier(const GyroDizzyTune& tune)
    : tune_(tune) {}

void GyroDizzyClassifier::reset() {
  active_ = false;
  calm_ = true;
  seeded_ = false;
  lastMs_ = 0;
  vigorMs_ = 0;
  motionAtMs_ = 0;
}

GyroDizzyEvent GyroDizzyClassifier::update(const GyroSample& s,
                                           uint32_t now) {
  if (!seeded_) {
    // First frame after reset: anchor the timeline, decide nothing.
    seeded_ = true;
    lastMs_ = now;
    motionAtMs_ = now;
    calm_ = true;
    return GyroDizzyEvent::NONE;
  }

  uint32_t dt = now - lastMs_;
  lastMs_ = now;
  if (dt > tune_.maxStepMs) dt = tune_.maxStepMs;  // gap/stall catch-up cap

  // Raw angular rate magnitude (deg/s). Bias after calibration is a
  // few dps at most — three orders of magnitude below triggerDps — so
  // the raw scale is deliberately used (no dependency on the tilt
  // engine's calibration state).
  const int32_t ax = abs((int32_t)s.gx);
  const int32_t ay = abs((int32_t)s.gy);
  const int32_t az = abs((int32_t)s.gz);
  const int32_t rawMax = (ax > ay) ? ((ax > az) ? ax : az) : ((ay > az) ? ay : az);
  const float rateDps = (float)rawMax / kGyroLsbPerDps;

  const bool vigorous = rateDps >= tune_.triggerDps;
  const bool calm = rateDps < tune_.releaseDps;
  calm_ = calm;

  if (!active_) {
    // Armed: accumulate vigor with the documented hold/reset rules.
    if (vigorous) {
      vigorMs_ += dt;
    } else if (!calm) {
      // Moderate motion (the dips between shake strokes): hold the
      // accumulation — the gesture is still one continuous motion.
    } else {
      vigorMs_ = 0;  // the device went still: the gesture must restart
    }
    if (vigorMs_ >= tune_.dwellMs) {
      active_ = true;
      vigorMs_ = 0;
      motionAtMs_ = now;  // the motion that confirmed the gesture
      return GyroDizzyEvent::START;
    }
    return GyroDizzyEvent::NONE;
  }

  // Active: any movement (moderate or vigorous) re-arms the settle
  // timer; only continuous calm past settleMs releases the condition.
  if (!calm) {
    motionAtMs_ = now;
    return GyroDizzyEvent::NONE;
  }
  if (now - motionAtMs_ >= tune_.settleMs) {
    active_ = false;
    vigorMs_ = 0;
    return GyroDizzyEvent::END;
  }
  return GyroDizzyEvent::NONE;
}

}  // namespace hal
