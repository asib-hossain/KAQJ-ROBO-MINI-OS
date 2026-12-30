// ============================================================
// test_gyro.cpp — pure MPU6050 tilt engine (host build)
//
// Covers the hal::GyroTiltEngine contract used by GyroInput:
//   1. gyro bias calibration (still device -> mean bias; moved device
//      -> variance gate rejects, bias zeroed)
//   2. tilt angle math (upright = 0°, known tilts, X-Z mount plane)
//   3. tilt detection: thresholds, EMA filtering, N-sample debounce,
//      hysteresis re-arm, rate limiting, motion-gate suppression
//   4. orientation mapping (UP = toward, DOWN = away, invert option)
//   5. "sensor unavailable" semantics at the engine level: a disabled
//      engine never emits events (the I2C-absent path itself is
//      device-bound; the shell treats ready()==false as touch-only,
//      covered by the gyro integration block in test_shell_nav.cpp).
//
// Timing model note: the EMA angle filter (alpha 0.5) needs a few
// samples to converge after a movement, exactly like on hardware at
// 100 Hz. The helpers below feed up to N samples and report whether
// an event ever fired, so tests assert behavior, not filter lag.
// ============================================================
#include "hal/gyro_math.h"

#include "test_main.h"

using hal::GyroSample;
using hal::GyroTiltEngine;
using hal::GyroTune;
using hal::InputEvent;

namespace {

constexpr int16_t kOneG = 16384;  // ±2 g scale: 1 g
constexpr uint32_t kStep = 10;    // poll period ms (100 Hz sample rate)

// Sample helper: device tilted by `angleDeg` around the X axis (Y-Z
// plane), optionally with a gyro rate per axis (LSB).
GyroSample tiltAt(float angleDeg, float gx = 0.0f, float gy = 0.0f,
                  float gz = 0.0f) {
  const float rad = angleDeg * 3.14159265f / 180.0f;
  GyroSample s;
  s.ax = 0;
  s.ay = (int16_t)(sinf(rad) * kOneG);
  s.az = (int16_t)(cosf(rad) * kOneG);
  s.gx = (int16_t)gx;
  s.gy = (int16_t)gy;
  s.gz = (int16_t)gz;
  return s;
}

// Feed up to maxSamples identical frames; true if any event fired.
bool fires(GyroTiltEngine& e, float angleDeg, uint32_t start,
           int maxSamples = 8, float gz = 0.0f) {
  for (int i = 0; i < maxSamples; ++i) {
    if (e.update(tiltAt(angleDeg, 0.0f, 0.0f, gz), start + i * kStep) !=
        InputEvent::NONE)
      return true;
  }
  return false;
}

}  // namespace

void run_gyro_tests() {
  // ---- 1. calibration: still device -> per-axis mean bias ----
  {
    GyroTiltEngine e;
    e.startCalibration();
    // Raw bias of +131 LSB = +1 deg/s on X, -262 LSB = -2 deg/s on Y.
    for (int i = 0; i < 50; ++i) e.feedCalibration(131, -262, 0);
    CHECK(e.calibrated());
    CHECK_NEAR(e.biasDps(0), 1.0f, 0.05f);
    CHECK_NEAR(e.biasDps(1), -2.0f, 0.05f);
    CHECK_NEAR(e.biasDps(2), 0.0f, 0.05f);
  }

  // ---- 1b. calibration: moved device -> variance gate rejects ----
  {
    GyroTiltEngine e;
    e.startCalibration();
    for (int i = 0; i < 25; ++i) e.feedCalibration(0, 0, 0);
    for (int i = 0; i < 25; ++i) e.feedCalibration(4000, -4000, 2000);
    CHECK(!e.calibrated());  // handled during boot -> bias fallback
    CHECK(e.biasDps(0) == 0.0f && e.biasDps(1) == 0.0f && e.biasDps(2) == 0.0f);
  }

  // ---- 2. tilt angle math (fresh engine seeds exactly on sample 1) ----
  {
    GyroTiltEngine e;
    e.update(tiltAt(0.0f), 1000);
    CHECK_NEAR(e.lastAngleDeg(), 0.0f, 0.5f);  // upright
  }
  {
    GyroTiltEngine e;
    e.update(tiltAt(45.0f), 1000);
    CHECK_NEAR(e.lastAngleDeg(), 45.0f, 1.0f);  // tilted away
  }
  {
    GyroTiltEngine e;
    e.update(tiltAt(-30.0f), 1000);
    CHECK_NEAR(e.lastAngleDeg(), -30.0f, 1.0f);  // tilted toward
  }
  {
    GyroTiltEngine e;
    e.update(tiltAt(90.0f), 1000);
    CHECK_NEAR(e.lastAngleDeg(), 90.0f, 1.0f);  // on its side
  }

  // ---- 2b. X-Z mount plane option ----
  {
    GyroTune t;
    t.axisX = true;
    GyroTiltEngine e(t);
    GyroSample s = tiltAt(0.0f);
    s.ax = (int16_t)(0.5f * kOneG);
    s.az = (int16_t)(0.866f * kOneG);
    e.update(s, 1000);
    CHECK_NEAR(e.lastAngleDeg(), 30.0f, 1.0f);  // atan2(0.5, 0.866)
  }

  // ---- 3. debounce: fewer than N consecutive samples never fires ----
  {
    GyroTiltEngine e;  // defaults: trigger 22°, release 12°, debounce 3
    CHECK(!fires(e, -30.0f, 1000, 2));  // 2 samples: not yet
    CHECK(e.update(tiltAt(-30.0f), 1000 + 2 * kStep) ==
          InputEvent::UP);  // 3rd consecutive sample fires
  }

  // ---- 3b. a single spike never navigates ----
  {
    GyroTiltEngine e;
    CHECK(e.update(tiltAt(0.0f), 1000) == InputEvent::NONE);
    CHECK(e.update(tiltAt(-40.0f), 1010) == InputEvent::NONE);  // spike
    CHECK(e.update(tiltAt(0.0f), 1020) == InputEvent::NONE);    // streak broken
    CHECK(!fires(e, 0.0f, 1030, 4));
  }

  // ---- 3c. strict consecutiveness: interrupting sample resets streak ----
  {
    GyroTiltEngine e;
    CHECK(e.update(tiltAt(-30.0f), 1000) == InputEvent::NONE);
    CHECK(e.update(tiltAt(-30.0f), 1010) == InputEvent::NONE);
    CHECK(e.update(tiltAt(0.0f), 1020) == InputEvent::NONE);  // breaks it
    CHECK(fires(e, -30.0f, 1030, 8));  // needs a fresh 3-sample streak
  }

  // ---- 4. hysteresis: one gesture = one event until re-armed ----
  // (rate limit disabled here to isolate the hysteresis behavior)
  {
    GyroTune t;
    t.rateLimitMs = 0;
    GyroTiltEngine e(t);
    CHECK(fires(e, -30.0f, 1000));       // gesture 1
    CHECK(!fires(e, -30.0f, 1060, 4));   // still tilted: latched, no repeat
    CHECK(e.latched());
    // partial return (18°: above release 12°) does NOT re-arm
    CHECK(!fires(e, -18.0f, 1100, 5));
    CHECK(e.latched());
    // full return below release re-arms (silently)
    CHECK(!fires(e, -6.0f, 1150, 5));
    CHECK(!e.latched());
    // fresh gesture fires again — debounce restarts, one spike is not
    // enough even though the engine was just re-armed
    CHECK(!fires(e, -30.0f, 1200, 2));
    CHECK(fires(e, -30.0f, 1200, 8));  // gesture 2
  }

  // ---- 4b. rate limit: second gesture too soon is suppressed ----
  {
    GyroTune t;
    t.rateLimitMs = 250;
    GyroTiltEngine e(t);
    CHECK(fires(e, 30.0f, 1000));      // gesture 1 fires (timestamp ~1020)
    CHECK(!fires(e, 0.0f, 1040, 4));   // return to upright, re-arm silently
    // immediate re-tilt: rate limit still active -> suppressed even
    // though the angle settles in the trigger zone
    CHECK(!fires(e, 30.0f, 1060, 6));
    CHECK(!e.latched());  // never fired
    // wait past the rate limit window, then gesture 2 fires
    CHECK(fires(e, 30.0f, 1280, 8));
    CHECK(e.latched());
  }

  // ---- 5. motion gate: fast movement suppresses tilt events ----
  {
    GyroTune t;
    t.rateLimitMs = 0;
    GyroTiltEngine e(t);  // motionDps 45 deg/s
    // 3000 LSB ≈ 22.9 deg/s (calm): gesture 1 fires
    CHECK(fires(e, -30.0f, 1000, 8, 3000.0f));
    CHECK(e.latched());
    // 8000 LSB ≈ 61 deg/s: over the gate -> suppressed, streak reset
    CHECK(!fires(e, -30.0f, 1060, 4, 8000.0f));
    // return upright (calm) re-arms, then a fresh gesture fires
    CHECK(!fires(e, -5.0f, 1100, 5, 3000.0f));
    CHECK(fires(e, -30.0f, 1150, 8, 3000.0f));
  }

  // ---- 5b. calibrated bias is subtracted in the motion gate ----
  {
    GyroTiltEngine e;
    e.startCalibration();
    for (int i = 0; i < 50; ++i) e.feedCalibration(0, 0, 6000);  // 45.8 deg/s
    CHECK(e.calibrated());
    // bias-free frame reads as calm even though raw Z rate is large
    CHECK(fires(e, 30.0f, 1000, 8, 6000.0f));
  }

  // ---- 6. orientation mapping: UP toward / DOWN away, invert flips ----
  {
    GyroTiltEngine e;
    CHECK(fires(e, -30.0f, 1000, 8, 0.0f) == true);
    // (event identity checked with fresh engines below)
    GyroTiltEngine e1;
    CHECK(e1.update(tiltAt(-30.0f), 1000) == InputEvent::NONE);
    CHECK(e1.update(tiltAt(-30.0f), 1010) == InputEvent::NONE);
    CHECK(e1.update(tiltAt(-30.0f), 1020) == InputEvent::UP);  // toward user
  }
  {
    GyroTiltEngine e;
    CHECK(e.update(tiltAt(30.0f), 1000) == InputEvent::NONE);
    CHECK(e.update(tiltAt(30.0f), 1010) == InputEvent::NONE);
    CHECK(e.update(tiltAt(30.0f), 1020) == InputEvent::DOWN);  // away
  }
  {
    GyroTune ti;
    ti.invert = true;
    GyroTiltEngine e(ti);
    CHECK(e.update(tiltAt(-30.0f), 1000) == InputEvent::NONE);
    CHECK(e.update(tiltAt(-30.0f), 1010) == InputEvent::NONE);
    CHECK(e.update(tiltAt(-30.0f), 1020) == InputEvent::DOWN);  // flipped
  }

  // ---- 7. flipped device (face-down) is ignored, not a DOWN burst ----
  {
    GyroTiltEngine e;
    // az < 0 puts the angle beyond maxTiltDeg (135°) -> never fires
    CHECK(!fires(e, 180.0f, 1000, 6));
    CHECK(!e.latched());
  }

  // ---- 8. EMA filter: noise rides through, slow drift still triggers ----
  {
    GyroTiltEngine e;
    // upright seed, then a noisy oscillation around 0°: must stay silent
    CHECK(e.update(tiltAt(0.0f), 1000) == InputEvent::NONE);
    for (int i = 0; i < 20; ++i) {
      const float a = (i % 2 == 0) ? 8.0f : -8.0f;  // ±8° noise band
      CHECK(e.update(tiltAt(a), 1010 + i * kStep) == InputEvent::NONE);
    }
    // steady drift into the trigger zone: fires after debounce
    CHECK(fires(e, -26.0f, 1210, 8));
  }
}
