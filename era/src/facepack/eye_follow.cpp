// ============================================================
// eye_follow.cpp — cosmetic gyroscope eye-follow mapper (Phase 1A)
//
// Implementation notes:
//   - the roll angle uses the SAME conversion family as the tilt
//     navigation engine (atan2f of the accel pair, degrees), so the
//     host and firmware see identical geometry; the plane is chosen
//     by the executor's wiring (ax/az = the roll pair on the default
//     mount), never by this module reading navigation state;
//   - the publish gate is the ONLY rate limiter: update() recomputes
//     the target from the filtered angle every call, but the value
//     exposed through offsetPx() changes at most once per
//     minUpdateMs — the render path may consult it every loop
//     iteration without driving more than 20 offset changes/second;
//   - wrap-safe timestamps: the same (int32_t)(now - then) >= 0
//     comparison convention the rest of the firmware uses.
// ============================================================
#include "facepack/eye_follow.h"

#include <math.h>

namespace facepack {

namespace {
constexpr float kDegPerRad = 180.0f / 3.14159265358979323846f;
}

EyeFollowTune EyeFollow::normalizeTune(const EyeFollowTune& t) {
  EyeFollowTune out = t;
  if (!(out.emaAlpha > 0.0f) || out.emaAlpha > 1.0f) out.emaAlpha = 0.5f;
  if (out.deadbandDeg < 0.0f) out.deadbandDeg = 0.0f;
  if (out.deadbandDeg > 60.0f) out.deadbandDeg = 60.0f;
  // Full deflection must stay strictly beyond the deadband (a range
  // collapse would make mapPx_ divide by zero).
  if (out.maxDeg <= out.deadbandDeg) out.maxDeg = out.deadbandDeg + 5.0f;
  if (out.maxPixels < 1) out.maxPixels = 1;   // Phase 1A spec: 1-2 px
  if (out.maxPixels > 2) out.maxPixels = 2;
  if (out.minUpdateMs < 1) out.minUpdateMs = 1;
  if (out.minUpdateMs > 1000) out.minUpdateMs = 1000;
  return out;
}

EyeFollow::EyeFollow(const EyeFollowTune& tune) : tune_(normalizeTune(tune)) {}

float EyeFollow::rollDegFromAccel(int16_t ax, int16_t az) {
  if (ax == 0 && az == 0) return 0.0f;  // degenerate frame (never atan2(0,0))
  return atan2f((float)ax, (float)az) * kDegPerRad;
}

void EyeFollow::reset() {
  angleEma_ = 0.0f;
  seeded_ = false;
  offsetPx_ = 0;
  lastPublishMs_ = 0;
  published_ = false;
}

void EyeFollow::update(int16_t ax, int16_t az, uint32_t now) {
  const float roll = rollDegFromAccel(ax, az);
  if (!seeded_) {
    angleEma_ = roll;  // first sample seeds the filter (no ramp-in lag)
    seeded_ = true;
  } else {
    angleEma_ += tune_.emaAlpha * (roll - angleEma_);
  }
  const int8_t target = mapPx_(angleEma_);
  // Rate-limited publish: the first sample after reset() publishes
  // immediately; afterwards the published value changes at most once
  // per minUpdateMs (20 Hz at the default 50 ms).
  if (!published_ ||
      (int32_t)(now - lastPublishMs_) >= (int32_t)tune_.minUpdateMs) {
    offsetPx_ = target;
    lastPublishMs_ = now;
    published_ = true;
  }
}

int8_t EyeFollow::mapPx_(float deg) const {
  float d = tune_.invert ? -deg : deg;
  const float a = fabsf(d);
  if (a <= tune_.deadbandDeg) return 0;  // neutral: no movement
  // Proportional deflection inside [deadband, maxDeg] -> [0, maxPixels],
  // rounded, then hard-clamped (excessive angles never exceed the cap).
  float frac = (a - tune_.deadbandDeg) / (tune_.maxDeg - tune_.deadbandDeg);
  if (frac > 1.0f) frac = 1.0f;
  int8_t px = (int8_t)lroundf(frac * (float)tune_.maxPixels);
  if (px > tune_.maxPixels) px = tune_.maxPixels;
  return (d >= 0.0f) ? px : (int8_t)-px;
}

}  // namespace facepack
