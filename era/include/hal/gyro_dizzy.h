// ============================================================
// gyro_dizzy.h — pure MPU6050 rotation-gesture classifier (Fix 6)
//
// A SEPARATE, deliberate-motion detector that runs beside the tilt
// navigation engine (gyro_math.h — untouched). The two channels
// classify DIFFERENT gestures from the SAME fresh 100 Hz sample
// stream, so they can never confuse each other:
//
//   menu navigation (GyroTiltEngine): a SLOW deliberate tilt to the
//     trigger angle and hold. The tilt engine's own motion gate
//     (GyroTune::motionDps = 45 dps) suppresses events while the
//     device moves, so nav tilts are inherently slow — the angular
//     rate stays around/below ~45 dps when the event fires.
//   Dizzy gesture (this classifier): a SUSTAINED VIGOROUS rotation /
//     head-turning shake — angular rate sustained well ABOVE the nav
//     motion-gate scale for a dwell window. A slow menu tilt never
//     accumulates vigor; a vigorous shake never holds a calm tilted
//     pose, so the tilt engine (motion gate + 3-sample debounce +
//     latched hysteresis) cannot fire from it either.
//
// Detection model (thresholds + debounce + dwell + hysteresis):
//   - rate = max(|gx|,|gy|,|gz|) in dps (raw counts / kGyroLsbPerDps;
//     sensor bias after calibration is a few dps at most — three
//     orders of magnitude below the trigger, deliberately not
//     bias-corrected here to keep this module independent of the
//     tilt engine's calibration state).
//   - vigor accumulation: every vigorous sample (rate >= triggerDps)
//     adds the elapsed dt; moderate motion (releaseDps..triggerDps)
//     HOLDS the accumulation (a real shake's rate dips between
//     direction changes without restarting the gesture); a calm
//     sample (rate < releaseDps) resets it to zero.
//   - START fires when the accumulation reaches dwellMs (debounce:
//     the gesture must be sustained, a single fast flick spike that
//     never reaches the dwell does not confirm).
//   - while ACTIVE, any non-calm sample re-arms the settle timer;
//     END fires only after settleMs of CONTINUOUS calm (hysteresis:
//     the dizzy condition stays on while the robot is still being
//     moved, and releases only once it is stable).
//
// Purity: no Arduino/ESP headers, bounded state, O(1) per update —
// the same code runs on the ESP32 and in the host test suite
// (tests/host/test_dizzy_gyro.cpp), exactly like gyro_math.
// ============================================================
#pragma once

#include <stdint.h>

#include "hal/gyro_math.h"

namespace hal {

struct GyroDizzyTune {
  // Angular rate counted as vigorous rotation (deg/s). Nearly 2.5x the
  // nav motion gate (45 dps): a deliberate menu tilt never reaches it,
  // a deliberate shake/rotation always does.
  float triggerDps = 110.0f;
  // Below this the device counts as calm/stable (deg/s).
  float releaseDps = 35.0f;
  // Debounce/dwell: accumulated vigorous time needed to confirm the
  // gesture (a deliberate head-turn lasts far longer than this; the
  // accumulation survives the rate dips between shake strokes).
  uint32_t dwellMs = 350;
  // Release hysteresis: calm time required before the dizzy condition
  // ends ("movement stops and the robot becomes stable").
  uint32_t settleMs = 1200;
  // Per-update dt clamp: after a sampling gap (bus retry, loop stall)
  // one update can never inject more than this much vigor.
  uint32_t maxStepMs = 50;
};

enum class GyroDizzyEvent : uint8_t {
  NONE = 0,  // no state change on this update
  START,     // rotation gesture confirmed -> dizzy mood begins
  END        // stable past settleMs -> controlled return to the mood
};

class GyroDizzyClassifier {
 public:
  explicit GyroDizzyClassifier(const GyroDizzyTune& tune = GyroDizzyTune());

  // Feed one fresh data-ready frame at time `now` (ms). Returns the
  // state transition (at most one START or END per update). Safe to
  // call at the sensor's 100 Hz cadence; the first update after
  // reset() only seeds the timestamp (no dt is invented).
  GyroDizzyEvent update(const GyroSample& s, uint32_t now);

  // Clear all state (init / re-arm after the sensor was disabled).
  void reset();

  // True while the dizzy condition is active (between START and END).
  bool active() const { return active_; }

  // Diagnostics (host tests / serial report): accumulated vigor in the
  // armed phase (0 once active), and whether the last sample counted
  // as calm.
  uint32_t vigorMs() const { return vigorMs_; }
  bool lastSampleCalm() const { return calm_; }

 private:
  GyroDizzyTune tune_;
  bool active_ = false;
  bool calm_ = true;
  bool seeded_ = false;
  uint32_t lastMs_ = 0;    // timestamp of the previous update
  uint32_t vigorMs_ = 0;   // accumulated vigorous-motion time (armed)
  uint32_t motionAtMs_ = 0;  // last non-calm instant (settle timer)
};

}  // namespace hal
