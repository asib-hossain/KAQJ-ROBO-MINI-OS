// ============================================================
// eye_follow.h — cosmetic gyroscope eye-follow mapper (Phase 1A,
// pure, host-testable)
//
// Phase 1A owner feature: when Era tilts left/right, the HOME face
// subtly follows the tilt — a tiny horizontal translation (1-2
// pixels maximum) of the displayed animation frame. PURELY
// COSMETIC: this module cannot emit navigation events (its update()
// returns void and its only output is a pixel offset in [-2, +2]),
// and nothing in the gyro NAVIGATION path is touched by it.
//
// SEPARATION FROM GYRO NAVIGATION (architecture requirement):
//   - the navigation channel (hal::GyroTiltEngine + os::shell_nav
//     decisions) is byte-identical to the pre-Phase-1A behavior;
//     this module shares ZERO state with it;
//   - the mapper consumes the RAW accel pair (ax, az) of frames the
//     driver ALREADY read for navigation (read-only lastSample()
//     copy on hal::GyroInput) — no new I2C traffic, no new sampling
//     path, no interrupt/register changes;
//   - the cosmetic angle uses the plane COMPLEMENTARY to the nav
//     plane: navigation tilts the Y-Z plane (top edge toward/away
//     from the user = UP/DOWN menu events, GyroTune::axisX=false
//     default profiles), so a LEFT/RIGHT lean of the robot is the
//     X-Z roll atan2(ax, az) — tilting the robot sideways swings ax
//     while the nav angle stays ~0, so the two channels are
//     physically distinct on the default mount and can never
//     conflict. HARDWARE-PENDING: the physical board orientation
//     inside the Era shell was never validated; if the owner
//     observes the eyes responding to the wrong tilt direction or
//     plane, the one-line hardware fix is EyeFollowTune::invert
//     (sign) — the plane choice lives in the shell wiring (which
//     sample axes are fed), not in navigation code.
//
// Signal path (all timestamps, no blocking, no allocation):
//   raw accel (ax, az) -> atan2 roll angle -> EMA smooth (same
//   filter family as the nav engine's tilt angle) -> deadband
//   around neutral -> proportional map to pixels -> clamp to
//   ±maxPixels (1-2) -> rate-limited PUBLISH (the offset value the
//   renderer sees changes at most minUpdateMs apart; default
//   50 ms = 20 Hz maximum update rate).
//
// The published offset is ZERO until a sample is fed after
// begin()/reset() — a frozen mapper (sleeping, menu/apps, dizzy,
// gyro unavailable) always renders centered, exactly per the Phase
// 1A freeze contract (the executor resets the mapper whenever
// eligibility ends; the facepack draw path additionally forces 0
// while dizzy or pack-error-latched).
//
// Purity: no Arduino/ESP headers, no heap, no delay(), bounded
// state (< 32 bytes), O(1) per update. Host tests drive it with
// synthetic accel pairs and scripted timestamps.
// ============================================================
#pragma once

#include <stdint.h>

namespace facepack {

// Tuning table (normalized by the constructor — every field clamped
// into its documented sane range, so a bad build-time constant can
// never produce excessive movement or a zero-clamped dead module).
struct EyeFollowTune {
  // Angle smoothing factor, 0 < alpha <= 1 (first sample seeds the
  // filter). Same family as the nav engine's GyroTune::emaAlpha.
  float emaAlpha = 0.5f;
  // Neutral zone in degrees: |roll| <= deadbandDeg publishes 0 px.
  // Small by spec ("small deadband around neutral").
  float deadbandDeg = 10.0f;
  // |roll| >= maxDeg publishes the full deflection (clamped). Must
  // stay strictly above the deadband (normalized).
  float maxDeg = 40.0f;
  // Hard pixel clamp — the Phase 1A spec allows 1-2 pixels maximum;
  // normalized into [1, 2].
  int8_t maxPixels = 2;
  // Hardware sign correction (HARDWARE-PENDING): flips the
  // left/right mapping without touching any other constant.
  bool invert = false;
  // Minimum spacing between published offset changes (ms). 50 ms =
  // 20 Hz maximum update rate per the Phase 1A spec. Normalized
  // into [1, 1000].
  uint32_t minUpdateMs = 50;
};

class EyeFollow {
 public:
  explicit EyeFollow(const EyeFollowTune& tune = EyeFollowTune());

  // Drop filter + publish state: the mapper is centered (0 px) and
  // re-seeds its filter from the next sample. Called by the executor
  // whenever eye-follow eligibility ends (sleep, menu/apps, dizzy,
  // gyro unavailable) and at boot.
  void reset();

  // Feed ONE accepted fresh sensor frame's raw accel pair (the same
  // frame the tilt engine and the dizzy classifier consumed). Pure
  // math + timestamp bookkeeping; never blocks, never allocates.
  // The published offset changes at most once per minUpdateMs (the
  // first sample after reset() publishes immediately, so a real
  // tilt is visible without a fixed startup lag).
  void update(int16_t ax, int16_t az, uint32_t now);

  // The pixel offset the renderer may apply: -maxPixels..+maxPixels
  // (0 = centered). Rate-limited: changes at most minUpdateMs apart.
  int8_t offsetPx() const { return offsetPx_; }

  // Filtered roll angle in degrees (diagnostics / host tests).
  float angleDeg() const { return angleEma_; }
  bool seeded() const { return seeded_; }

  // Pure geometry helper: the roll angle (degrees) of the raw accel
  // pair. atan2(0, 0) is avoided (returns 0). Mirrors the nav
  // engine's angle conversion family (atan2f * 180/pi).
  static float rollDegFromAccel(int16_t ax, int16_t az);

 private:
  // Normalize the tune table (clamps documented above).
  static EyeFollowTune normalizeTune(const EyeFollowTune& t);
  // Deadband + proportional map + clamp for one filtered angle.
  int8_t mapPx_(float deg) const;

  EyeFollowTune tune_;
  float angleEma_ = 0.0f;      // EMA-filtered roll angle (deg)
  bool seeded_ = false;        // filter seeded by the first sample
  int8_t offsetPx_ = 0;        // PUBLISHED offset (rate-limited)
  uint32_t lastPublishMs_ = 0; // timestamp of the last publish
  bool published_ = false;     // false until the first publish
};

}  // namespace facepack
