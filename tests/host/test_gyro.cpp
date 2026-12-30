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

  // ============================================================
  // 0.7.0 review fixes — data-ready sampling protocol
  // (hal::GyroSamplingGate, the pure policy GyroInput executes)
  // ============================================================

  // ---- 9. flag-check rate limit: the INT_STATUS register is polled
  //         at most once per flagCheckIntervalMs ----
  {
    hal::GyroSamplingGate g;
    CHECK(g.dueForFlagCheck(1000));  // never checked -> due immediately
    g.noteFlagCheck(1000);
    CHECK(!g.dueForFlagCheck(1001));
    CHECK(!g.dueForFlagCheck(1003));
    CHECK(g.dueForFlagCheck(1004));  // interval (4 ms) elapsed
    g.noteFlagCheck(1004);
    CHECK(!g.dueForFlagCheck(1007));
    CHECK(g.dueForFlagCheck(1008));
  }

  // ---- 9b. stall watchdog: a sensor that stops announcing frames is
  //          detected (auto-disable signal) ----
  {
    hal::GyroSamplingGate g;
    CHECK(!g.stalled(5000));  // not armed before the first fresh frame
    g.noteFreshFrame(1000);
    CHECK(!g.stalled(1000 + g.stallMs));    // at the limit: still alive
    CHECK(g.stalled(1000 + g.stallMs + 1)); // 1 ms past -> sensor lost
    g.noteFreshFrame(2000);                 // frame flow resumed
    CHECK(!g.stalled(2000 + g.stallMs));
  }

  // ---- 9c. bus-error strikes: auto-disable exactly on the 5th
  //          CONSECUTIVE failure; any good transaction heals ----
  {
    hal::GyroSamplingGate g;
    CHECK(!g.noteBusError());
    CHECK(!g.noteBusError());
    CHECK(!g.noteBusError());
    CHECK(!g.noteBusError());
    CHECK(g.noteBusError());  // 5th in a row -> ready_=false signal
    g.noteBusOk();            // a successful transaction clears it
    CHECK(!g.noteBusError());
    CHECK(!g.noteBusError());
    CHECK(!g.noteBusError());
    CHECK(!g.noteBusError());
    CHECK(g.noteBusError());  // again only on the 5th consecutive
  }

  // ---- 9d. calibration deadline: 50 fresh frames or init timeout ----
  {
    hal::GyroSamplingGate g;
    CHECK(!g.calTimedOut(1000, 1000 + g.calTimeoutMs, 0, 50));
    CHECK(g.calTimedOut(1000, 1000 + g.calTimeoutMs + 1, 0, 50));
    CHECK(g.calTimedOut(1000, 1000 + g.calTimeoutMs + 1, 49, 50));
    CHECK(!g.calTimedOut(1000, 1000 + g.calTimeoutMs + 1, 50, 50));
  }

  // ---- 10. 100 Hz protocol simulation, FAST shell loop (1 ms):
  //          every frame the sensor produces is accepted EXACTLY
  //          once — no duplicate reads, no stale reads, none missed.
  //          Sensor side: DATA_RDY set once per 10 ms frame, cleared
  //          by the INT_STATUS read (the flag can never stand for two
  //          frames at once). Driver side mirrors GyroInput::poll. ----
  {
    hal::GyroSamplingGate g;
    uint32_t now = 0;
    bool flag = false;
    uint32_t framesProduced = 0;
    uint32_t framesDelivered = 0;  // flag -> frame handoffs
    uint32_t accepted = 0;
    while (now < 5000) {
      if (now % 10 == 0 && now > 0) {
        flag = true;
        ++framesProduced;  // new sensor measurement at 100 Hz
      }
      if (g.dueForFlagCheck(now)) {
        g.noteFlagCheck(now);
        if (flag) {  // INT_STATUS read clears the flag
          flag = false;
          ++framesDelivered;  // frame registers read once
          ++accepted;
          g.noteFreshFrame(now);
        }
      }
      now += 1;
    }
    CHECK(framesProduced == 499);  // frames at 10..4990 ms
    CHECK(framesDelivered == framesProduced);   // none missed
    CHECK(accepted == framesDelivered);         // none duplicated
  }

  // ---- 10b. same protocol, SLOW shell loop (30 ms, e.g. while full
  //           frames render at ~33 fps): the loop runs below the 100 Hz
  //           sample rate, so frames coalesce — the driver must accept
  //           AT MOST ONE frame per poll and never count the coalesced
  //           frames twice. Frame production is tracked independently
  //           of the polls (the loop only visits every 30th ms). ----
  {
    hal::GyroSamplingGate g;
    uint32_t now = 0;
    bool flag = false;
    uint32_t nextFrameMs = 10;
    uint32_t framesProduced = 0;
    uint32_t accepted = 0;
    while (now < 5000) {
      // sensor side: a new frame every 10 ms, regardless of polls;
      // frames between two polls coalesce into one flag
      if (now >= nextFrameMs) {
        while (now >= nextFrameMs) {
          ++framesProduced;
          nextFrameMs += 10;
        }
        flag = true;
      }
      if (g.dueForFlagCheck(now)) {
        g.noteFlagCheck(now);
        if (flag) {
          flag = false;
          ++accepted;  // one frame per poll maximum — structurally
          g.noteFreshFrame(now);
        }
      }
      now += 30;
    }
    CHECK(framesProduced > accepted);  // coalescing happened
    CHECK(accepted <= (5000 / 30) + 1);  // <= one accept per loop poll
    // (the flag-before-read structure above makes duplicates
    // impossible; the fast-loop case asserts full delivery)
  }

  // ---- 11. debounce advances only on DISTINCT fresh samples: a
  //          2 ms shell loop over a 100 Hz sensor must still need
  //          three physical frames (~30 ms) to fire — the OLD
  //          all-polls-read driver fired after ~3 polls (~6 ms) on
  //          the same stale frame. ----
  {
    GyroTiltEngine e;
    hal::GyroSamplingGate g;
    uint32_t now = 0;
    bool flag = false;
    uint32_t firedAtMs = 0;
    bool fired = false;
    while (now < 200 && !fired) {
      if (now % 10 == 0 && now > 0) flag = true;  // tilt starts at t=10
      if (g.dueForFlagCheck(now)) {
        g.noteFlagCheck(now);
        if (flag) {
          flag = false;
          if (e.update(tiltAt(-30.0f), now) != InputEvent::NONE) {
            fired = true;
            firedAtMs = now;
          }
        }
      }
      now += 2;
    }
    CHECK(fired);
    CHECK(firedAtMs >= 30);  // 3 distinct frames at t=10/20/30, not polls
  }

  // ---- 12. calibration over the protocol: exactly 50 UNIQUE fresh
  //          frames, then the bias gate finalizes ----
  {
    GyroTiltEngine e;
    hal::GyroSamplingGate g;
    e.startCalibration();
    uint32_t now = 0;
    bool flag = false;
    uint32_t accepted = 0;
    while (accepted < 50 && now < 5000) {
      if (now % 10 == 0 && now > 0) flag = true;
      if (g.dueForFlagCheck(now)) {
        g.noteFlagCheck(now);
        if (flag) {
          flag = false;
          e.feedCalibration(131, -262, 0);  // constant bias frames
          g.noteFreshFrame(now);
          ++accepted;
        }
      }
      now += 1;
    }
    CHECK(accepted == 50);
    CHECK(now <= 600);  // 50 frames at 100 Hz ~= 500 ms + gate latency
    CHECK(e.calibrated());
    CHECK_NEAR(e.biasDps(0), 1.0f, 0.05f);
    CHECK_NEAR(e.biasDps(1), -2.0f, 0.05f);
  }

  // ---- 12b. sensor unavailable mid-calibration: frames stop after 20
  //           -> no samples are manufactured, the deadline reports
  //           the timeout, and the engine never finalizes on stale
  //           data (firmware begin() then disables the gyro:
  //           touch-only boot, non-fatal). ----
  {
    GyroTiltEngine e;
    hal::GyroSamplingGate g;
    e.startCalibration();
    uint32_t now = 0;
    bool flag = false;
    uint32_t accepted = 0;
    bool timedOut = false;
    while (accepted < 50 && now < 6000) {
      if (now % 10 == 0 && now > 0 && now <= 200) flag = true;  // dies at 200
      if (g.dueForFlagCheck(now)) {
        g.noteFlagCheck(now);
        if (flag) {
          flag = false;
          e.feedCalibration(0, 0, 0);
          g.noteFreshFrame(now);
          ++accepted;
        }
      }
      if (g.calTimedOut(0, now, accepted, 50)) {
        timedOut = true;
        break;
      }
      ++now;
    }
    CHECK(accepted == 20);   // exactly the frames actually delivered
    CHECK(timedOut);         // init timeout condition reached
    CHECK(!e.calibrated());  // never finalized on stale/duplicate data
  }

  // ---- 13. wake narrative (engine level): one wake gesture = one
  //          event; holding the tilt keeps the engine latched for as
  //          long as it lasts; only a return to NEUTRAL re-arms it;
  //          a fresh gesture then fires normally (this is the
  //          "fresh neutral re-arm after wake" contract — the shell
  //          adds the wake cooldown on top, see test_shell_nav). ----
  {
    GyroTiltEngine e;  // default tune (rate limit 250 ms)
    const uint32_t t = 1000;
    // the wake gesture: tilt toward the user, fires once
    CHECK(e.update(tiltAt(-30.0f), t) == InputEvent::NONE);
    CHECK(e.update(tiltAt(-30.0f), t + 10) == InputEvent::NONE);
    CHECK(e.update(tiltAt(-30.0f), t + 20) == InputEvent::UP);
    // device HELD tilted for two full seconds of fresh frames: no
    // second event, no navigation burst right after the wake
    for (uint32_t i = 1; i <= 200; ++i) {
      CHECK(e.update(tiltAt(-30.0f), t + 20 + i * 10) == InputEvent::NONE);
    }
    CHECK(e.latched());  // engine cannot re-fire while held
    // returning to neutral re-arms silently (never an event)
    for (uint32_t i = 0; i < 4; ++i) {
      CHECK(e.update(tiltAt(-6.0f), t + 2030 + i * 10) == InputEvent::NONE);
    }
    CHECK(!e.latched());
    // a NEW gesture (well past any cooldown/rate limit) fires normally
    // (the EMA filter needs ~2 samples to re-converge from neutral —
    // assert the event identity DOWN within the debounce window)
    InputEvent fresh = InputEvent::NONE;
    for (int i = 0; i < 8 && fresh == InputEvent::NONE; ++i) {
      fresh = e.update(tiltAt(30.0f), t + 2500 + i * 10);
    }
    CHECK(fresh == InputEvent::DOWN);
    CHECK(e.latched());
  }
}
