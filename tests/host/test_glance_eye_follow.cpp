// ============================================================
// test_glance_eye_follow.cpp — Phase 1A suites
//
// A. facepack::EyeFollow — the cosmetic gyroscope eye-follow mapper
//    (pure, separate from the navigation channel):
//      §1 neutral angle produces zero offset;
//      §2 left/right tilt maps to the correct direction (and the
//         invert flag flips the sign for hardware confirmation);
//      §3 deadband and clamp behavior (+ tune normalization);
//      §4 update rate limiting (50 ms default = 20 Hz maximum);
//      §5 NO cosmetic navigation events: the cosmetic channel's only
//         output is a clamped pixel offset (compile-time proof), a
//         left/right roll stream can never fire the REAL tilt
//         engine, and the REAL engine still navigates a nav-plane
//         tilt exactly per its unchanged spec;
//      §6 facade plumbing: setEyeOffsetPx clamps to the Phase 1A
//         ±2 px maximum; draw() paints the frame shifted by exactly
//         the offset and freezes (offset 0) while the dizzy override
//         owns the face.
//
// B. MoodEngine idle glances (Phase 1A):
//      §7 glance config defaults + normalization;
//      §8 glances occur ONLY while eligible (fully idle, calm or
//         bored) and at the randomized glance window; they fire on
//         the exact schedule and return to the resting mood;
//      §9 no glance interrupts an active transient (touch reaction /
//         preview / peek), the angry mood or the dizzy override; a
//         window missed entirely re-arms instead of firing stale;
//     §10 never selects the currently displayed expression (incl.
//         the resting = look-* edge), never repeats the previous
//         glance, all glance picks stay inside the verified
//         look-left/right/down pool;
//     §11 asset integrity: the 25-expression pack is untouched —
//         count, the glance pool indexes are exactly the verified
//         wire names, and every clip still decodes clean.
//
// (Owner test item 9 — "existing gyro navigation and startup tests
// remain unchanged and pass" — is the untouched test_gyro_nav /
// test_startup_nav / test_gyro suites in the same run; owner item 10
// "expression data assets unchanged" is §11 plus the git diff of
// dasai_mochi_data.cpp being empty.)
// ============================================================
#include <math.h>
#include <string.h>
#include <type_traits>

#include "facepack/dasai_mochi.h"
#include "facepack/eye_follow.h"
#include "facepack/mood_engine.h"
#include "hal/gyro_math.h"

#include "test_main.h"

using facepack::DASAI_CLIPS;
using facepack::DASAI_EXPRESSION_COUNT;
using facepack::DASAI_EXPRESSION_NAMES;
using facepack::EyeFollow;
using facepack::EyeFollowTune;
using facepack::MoodConfig;
using facepack::MoodEngine;
using facepack::MoodPhase;
using facepack::MoodTransient;
using hal::GyroSample;
using hal::GyroTiltEngine;

namespace {

// Deterministic RNG: always the same value (0 = every window at its
// minimum, worst case for scheduling).
class FixedRng : public facepack::MoodRng {
 public:
  explicit FixedRng(uint32_t v) : v_(v) {}
  uint32_t next() override { return v_; }

 private:
  uint32_t v_;
};

// Deterministic pseudo-random source (fixed-seed LCG, full 32-bit
// range) for the long glance-sequence sweep.
class LcgRng : public facepack::MoodRng {
 public:
  explicit LcgRng(uint32_t seed) : state_(seed ? seed : 1u) {}
  uint32_t next() override {
    state_ = state_ * 1664525u + 1013904223u;
    return state_;
  }

 private:
  uint32_t state_;
};

// deg -> raw accel counts for the roll pair (az = 1 g upright). The
// mapper converts back with atan2f, so the filtered angle equals the
// requested angle exactly on the first (seeding) sample.
int16_t axForDeg(float deg) {
  return (int16_t)lroundf(2048.0f * tanf(deg * (float)M_PI / 180.0f));
}

bool inGlancePool(uint8_t e) { return e == 11 || e == 12 || e == 13; }

// Glance-oriented fast config: glance windows at the normalization
// floor (FixedRng(0) then schedules the first glance exactly
// glanceMinMs after begin) and autonomy pushed far away so the rare
// AUTO_PEEK never interferes with the glance timing assertions.
MoodConfig glanceCfg() {
  MoodConfig c;
  c.boredAfterMs = 5000;
  c.angryAfterMs = 10000;
  c.autoMinMs = 600000;
  c.autoMaxMs = 900000;
  c.showMinMs = 600;
  c.showMaxMs = 900;
  c.glanceMinMs = 2000;
  c.glanceMaxMs = 4000;
  c.glanceShowMinMs = 300;
  c.glanceShowMaxMs = 900;
  return c;
}

void runFor(MoodEngine& e, uint32_t from, uint32_t to, uint32_t step) {
  for (uint32_t t = from; t < to; t += step) e.tick(t);
}

// 1x1 pixel probe on the gfx-stub framebuffer.
int px(const Adafruit_GFX& g, int x, int y) {
  return (int)g.pixelCountIn((int16_t)x, (int16_t)y, 1, 1);
}

// ---- compile-time separation proof (§5) -----------------------------
// The cosmetic channel's update() returns void and its only output is
// a clamped int8 pixel offset: it structurally cannot emit an
// InputEvent (the navigation channel's currency).
static_assert(
    std::is_same<decltype(std::declval<facepack::EyeFollow&>().update(
                     (int16_t)0, (int16_t)0, (uint32_t)0)),
                 void>::value,
    "EyeFollow::update must return void — the cosmetic channel cannot "
    "emit events");
static_assert(std::is_same<decltype(std::declval<facepack::EyeFollow&>()
                                .offsetPx()),
                           int8_t>::value,
              "EyeFollow output is a pixel offset, not an event");

}  // namespace

void run_glance_eye_follow_tests() {
  // ==========================================================
  // A. EyeFollow mapper
  // ==========================================================

  // ---- §1 neutral angle -> zero offset ----
  {
    EyeFollow f;
    CHECK(f.offsetPx() == 0);          // before any sample: centered
    CHECK(!f.seeded());
    f.update(0, 2048, 0);              // perfectly upright
    CHECK(f.offsetPx() == 0);
    f.update(0, 2048, 100);
    CHECK(f.offsetPx() == 0);
    // Well inside the 10 degree deadband (5 deg).
    f.update(axForDeg(5.0f), 2048, 200);
    CHECK(f.offsetPx() == 0);
    // Small roll oscillating around neutral never leaves the deadband.
    for (uint32_t t = 300; t < 600; t += 10) {
      f.update(axForDeg((t % 20 == 0) ? 6.0f : -6.0f), 2048, t);
      CHECK(f.offsetPx() == 0);
    }
    CHECK(f.seeded());
    // Degenerate frame (both axes zero) is neutral, not a crash.
    EyeFollow g;
    g.update(0, 0, 0);
    CHECK(g.offsetPx() == 0);
    CHECK_NEAR(g.angleDeg(), 0.0f, 0.001f);
    // rollDegFromAccel is the exact geometry the mapping consumes.
    CHECK_NEAR(EyeFollow::rollDegFromAccel(0, 2048), 0.0f, 0.01f);
    CHECK_NEAR(EyeFollow::rollDegFromAccel(axForDeg(30.0f), 2048), 30.0f,
               0.01f);
    CHECK_NEAR(EyeFollow::rollDegFromAccel(axForDeg(-30.0f), 2048), -30.0f,
               0.01f);
  }

  // ---- §2 left/right tilt maps to the correct direction ----
  {
    // Positive roll (right lean on the default mount) -> positive
    // (right) offset; negative roll -> negative (left) offset.
    EyeFollow f;
    f.update(axForDeg(30.0f), 2048, 0);
    CHECK(f.offsetPx() == 1);  // (30-10)/30 * 2 -> round -> 1
    EyeFollow r;
    r.update(axForDeg(-30.0f), 2048, 0);
    CHECK(r.offsetPx() == -1);
    // Full deflection at/beyond maxDeg.
    EyeFollow full;
    full.update(axForDeg(45.0f), 2048, 0);
    CHECK(full.offsetPx() == 2);
    EyeFollow fullL;
    fullL.update(axForDeg(-45.0f), 2048, 0);
    CHECK(fullL.offsetPx() == -2);
    // Symmetry: the mapping is antisymmetric.
    for (float deg = -80.0f; deg <= 80.0f; deg += 5.0f) {
      EyeFollow a, b;
      a.update(axForDeg(deg), 2048, 0);
      b.update(axForDeg(-deg), 2048, 0);
      CHECK(a.offsetPx() == -b.offsetPx());
    }
    // The invert flag is the hardware sign correction: same angle,
    // mirrored output, nothing else changes.
    EyeFollowTune inv;
    inv.invert = true;
    EyeFollow fi(inv);
    fi.update(axForDeg(30.0f), 2048, 0);
    CHECK(fi.offsetPx() == -1);
    EyeFollowTune inv2;
    inv2.invert = true;
    EyeFollow fi2(inv2);
    fi2.update(axForDeg(-45.0f), 2048, 0);
    CHECK(fi2.offsetPx() == 2);
    // The EMA converges toward the held angle (smoothed follow).
    EyeFollow s;
    for (uint32_t t = 0; t < 400; t += 10) {
      s.update(axForDeg(40.0f), 2048, t);
    }
    CHECK_NEAR(s.angleDeg(), 40.0f, 0.5f);
    CHECK(s.offsetPx() == 2);
  }

  // ---- §3 deadband + clamp + tune normalization ----
  {
    // Deadband edge: exactly at deadbandDeg -> 0; just outside, the
    // proportional map still rounds to 0 until the first pixel step
    // (a quarter of the range for a 2-px tune).
    EyeFollowTune t1;
    t1.deadbandDeg = 10.0f;
    EyeFollow edge(t1);
    edge.update(axForDeg(10.0f), 2048, 0);
    CHECK(edge.offsetPx() == 0);
    edge.update(axForDeg(10.5f), 2048, 100);
    CHECK(edge.offsetPx() == 0);  // outside the band but below 1 px
    // First pixel step — a fresh instance (the first sample seeds the
    // filter fully; a continuing instance lags by EMA design).
    EyeFollow step;
    step.update(axForDeg(20.0f), 2048, 0);
    CHECK(step.offsetPx() == 1);  // (20-10)/30 * 2 -> round -> 1
    // Clamp: extreme angles never exceed ±2 (Phase 1A maximum).
    EyeFollow clampR;
    clampR.update(axForDeg(85.0f), 2048, 0);
    CHECK(clampR.offsetPx() == 2);
    EyeFollow clampL;
    clampL.update(axForDeg(-85.0f), 2048, 0);
    CHECK(clampL.offsetPx() == -2);
    // Upside-down-ish frame (az < 0): clamped, still within ±2.
    EyeFollow flip;
    flip.update(0, -2048, 0);
    CHECK(flip.offsetPx() >= -2 && flip.offsetPx() <= 2);
    // Tune normalization: maxPixels forced into [1, 2].
    EyeFollowTune big;
    big.maxPixels = 7;
    EyeFollow nb(big);
    nb.update(axForDeg(45.0f), 2048, 0);
    CHECK(nb.offsetPx() == 2);  // clamped to the Phase 1A maximum
    EyeFollowTune zero;
    zero.maxPixels = 0;
    EyeFollow nz(zero);
    nz.update(axForDeg(45.0f), 2048, 0);
    CHECK(nz.offsetPx() == 1);  // lifted to the minimum useful range
    // Tune normalization: a collapsed angle range still maps safely.
    EyeFollowTune narrow;
    narrow.deadbandDeg = 30.0f;
    narrow.maxDeg = 10.0f;  // below the deadband -> repaired (35)
    EyeFollow nn(narrow);
    nn.update(axForDeg(31.0f), 2048, 0);
    CHECK(nn.offsetPx() == 0);  // inside the deadband
    nn.update(axForDeg(33.0f), 2048, 100);
    CHECK(nn.offsetPx() == 1);  // (33-30)/5 * 2 -> round -> 1
    nn.update(axForDeg(90.0f), 2048, 200);
    CHECK(nn.offsetPx() == 2);  // clamped
    // Clamp mirror — fresh instance (no EMA lag).
    EyeFollow nn2(narrow);
    nn2.update(axForDeg(-90.0f), 2048, 0);
    CHECK(nn2.offsetPx() == -2);  // clamped, mirrored
    // A custom 1-pixel tune stays inside its own maximum.
    EyeFollowTune one;
    one.maxPixels = 1;
    EyeFollow n1(one);
    n1.update(axForDeg(45.0f), 2048, 0);
    CHECK(n1.offsetPx() == 1);
    n1.update(0, 2048, 100);  // back to neutral (after the window)
    CHECK(n1.offsetPx() == 1 || n1.offsetPx() == 0);
  }

  // ---- §4 update rate limiting (20 Hz maximum) ----
  {
    EyeFollowTune t1;  // default minUpdateMs = 50 ms = 20 Hz
    EyeFollow f(t1);
    // t=0: first publish is immediate (no fixed startup lag).
    f.update(axForDeg(45.0f), 2048, 0);
    CHECK(f.offsetPx() == 2);
    // t=10..40: the target flipped to neutral but the window has not
    // elapsed — the published offset HOLDS.
    f.update(0, 2048, 10);
    CHECK(f.offsetPx() == 2);
    f.update(0, 2048, 40);
    CHECK(f.offsetPx() == 2);
    // t=50: exactly one publish window elapsed -> the new target lands.
    f.update(0, 2048, 50);
    CHECK(f.offsetPx() == 0);
    // Continuous sweep: however fast the input changes, the published
    // value changes at most 1 + window/50 times per second.
    EyeFollow sweep;
    int changes = 0;
    int8_t prev = sweep.offsetPx();
    for (uint32_t t = 0; t <= 1000; t += 5) {
      sweep.update((t % 10 == 0) ? axForDeg(45.0f) : 0, 2048, t);
      if (sweep.offsetPx() != prev) {
        changes++;
        prev = sweep.offsetPx();
      }
    }
    CHECK(changes <= 21);  // 1 initial + 1000/50 publishes
    CHECK(changes >= 2);   // ...and it actually updates (not frozen)
    // Custom rate: minUpdateMs is honored exactly (100 ms -> 10 Hz).
    EyeFollowTune slow;
    slow.minUpdateMs = 100;
    EyeFollow fs(slow);
    fs.update(axForDeg(45.0f), 2048, 0);
    CHECK(fs.offsetPx() == 2);
    fs.update(0, 2048, 99);
    CHECK(fs.offsetPx() == 2);
    fs.update(0, 2048, 100);
    CHECK(fs.offsetPx() == 0);
    // reset() centers the mapper and re-arms immediate publishing.
    EyeFollow rs;
    rs.update(axForDeg(45.0f), 2048, 0);
    CHECK(rs.offsetPx() == 2);
    rs.reset();
    CHECK(rs.offsetPx() == 0);
    CHECK(!rs.seeded());
    rs.update(axForDeg(30.0f), 2048, 10);  // first publish after reset
    CHECK(rs.offsetPx() == 1);
  }

  // ---- §5 no cosmetic navigation events; channels stay separate ----
  {
    // (a) Plane separation on the REAL engine: a left/right roll
    // stream (ax swings, the eye-follow input) never moves the nav
    // plane angle — the REAL GyroTiltEngine never fires UP/DOWN for
    // it, no matter how long it continues. The eye mapper DOES react
    // (bounded inside ±2).
    GyroTiltEngine engine;
    EyeFollow eyes;
    bool navFired = false;
    bool eyesMoved = false;
    for (uint32_t t = 0; t < 3000; t += 10) {
      GyroSample s;
      s.ax = (t % 20 == 0) ? axForDeg(80.0f) : axForDeg(-80.0f);
      s.ay = 0;
      s.az = 2048;
      s.gx = 0;
      s.gy = 0;
      s.gz = 0;
      navFired |= engine.update(s, t) != hal::InputEvent::NONE;
      eyes.update(s.ax, s.az, t);
      CHECK(eyes.offsetPx() >= -2 && eyes.offsetPx() <= 2);
      if (eyes.offsetPx() != 0) eyesMoved = true;
    }
    CHECK(!navFired);        // roll can never navigate
    CHECK(!engine.latched());
    CHECK(eyesMoved);        // the cosmetic channel did follow the roll
    CHECK_NEAR(engine.lastAngleDeg(), 0.0f, 0.1f);  // nav angle untouched
    // (b) The nav channel is untouched: a nav-plane tilt (ay swings)
    // still fires exactly one engine event per the unchanged spec —
    // while the eye mapper (fed the same roll pair the executor
    // passes) stays centered because ax never moved.
    GyroTiltEngine nav;
    EyeFollow eyes2;
    int events = 0;
    for (uint32_t t = 0; t < 200; t += 10) {
      GyroSample s;
      s.ax = 0;
      s.ay = (t < 50) ? axForDeg(30.0f) : 0;  // tilt then release
      s.az = 2048;
      s.gx = 0;
      s.gy = 0;
      s.gz = 0;
      if (nav.update(s, t) != hal::InputEvent::NONE) events++;
      eyes2.update(s.ax, s.az, t);
    }
    CHECK(events == 1);      // one sustained tilt = exactly one event
    CHECK(eyes2.offsetPx() == 0);  // no roll -> no cosmetic movement
    CHECK_NEAR(nav.lastAngleDeg(), 0.0f, 0.1f);  // EMA fully settled
  }

  // ---- §6 facade plumbing: clamp + shifted draw + dizzy freeze ----
  {
    facepack::configure(false, 0, 0);
    facepack::setEyeOffsetPx(0);
    facepack::configure(true, 0, 0);  // resting "default"
    facepack::tick(0);
    CHECK(facepack::active());

    // Clamp: the facade never stores more than the Phase 1A ±2 px.
    facepack::setEyeOffsetPx(127);
    CHECK(facepack::eyeOffsetPx() == 2);
    facepack::setEyeOffsetPx(-127);
    CHECK(facepack::eyeOffsetPx() == -2);
    facepack::setEyeOffsetPx(1);
    CHECK(facepack::eyeOffsetPx() == 1);

    // draw() paints the frame shifted by EXACTLY the offset: every
    // pixel of the offset-1 render equals the offset-0 render one
    // column to the left (sampled on a grid; edges clip cleanly).
    Adafruit_GFX base(128, 64);
    facepack::setEyeOffsetPx(0);
    facepack::draw(base);
    Adafruit_GFX shifted(128, 64);
    facepack::setEyeOffsetPx(1);
    facepack::draw(shifted);
    for (int y = 0; y < 64; y += 7) {
      for (int x = 1; x < 128; x += 11) {
        CHECK(px(base, x - 1, y) == px(shifted, x, y));
      }
    }
    CHECK(base.pixelCount() > 0);  // a real frame was painted

    // Dizzy freeze: while the override owns the face, draw() paints
    // the dizzy face centered even if a stale offset is stored.
    facepack::setEyeOffsetPx(2);
    facepack::enterDizzy(0);
    facepack::tick(0);
    CHECK(facepack::dizzyActive());
    Adafruit_GFX dizzyFrozen(128, 64);
    facepack::draw(dizzyFrozen);
    facepack::setEyeOffsetPx(0);
    Adafruit_GFX dizzyCentered(128, 64);
    facepack::draw(dizzyCentered);
    CHECK(dizzyFrozen.pixelCount() == dizzyCentered.pixelCount());
    for (int y = 0; y < 64; y += 7) {
      for (int x = 0; x < 128; x += 11) {
        CHECK(px(dizzyFrozen, x, y) == px(dizzyCentered, x, y));
      }
    }
    facepack::exitDizzy(0);
    facepack::tick(0);
    facepack::configure(false, 0, 0);
    facepack::setEyeOffsetPx(0);
  }

  // ==========================================================
  // B. MoodEngine idle glances
  // ==========================================================

  // ---- §7 glance config defaults + normalization ----
  {
    MoodConfig d;
    CHECK(d.glanceMinMs == 6000 && d.glanceMaxMs == 14000);
    CHECK(d.glanceShowMinMs == 600 && d.glanceShowMaxMs == 900);
    CHECK(facepack::MOOD_GLANCE_POOL_COUNT == 3);
    CHECK(facepack::MOOD_GLANCE_POOL[0] == 11 &&
          facepack::MOOD_GLANCE_POOL[1] == 12 &&
          facepack::MOOD_GLANCE_POOL[2] == 13);

    MoodConfig weird;
    weird.glanceMinMs = 9000;
    weird.glanceMaxMs = 100;      // swapped ...
    weird.glanceShowMinMs = 2000;
    weird.glanceShowMaxMs = 100;  // swapped ...
    const MoodConfig n = MoodConfig::normalized(weird);
    CHECK(n.glanceMinMs == 2000);     // ...then the floor applies
    CHECK(n.glanceMaxMs == 9000);
    CHECK(n.glanceShowMinMs == 300);  // floor
    CHECK(n.glanceShowMaxMs == 2000);
    MoodConfig huge;
    huge.glanceMaxMs = 99999999;
    huge.glanceShowMaxMs = 99999999;
    const MoodConfig h = MoodConfig::normalized(huge);
    CHECK(h.glanceMaxMs == 600000);    // ceiling
    CHECK(h.glanceShowMaxMs == 3000);  // ceiling
  }

  // ---- §8 glances occur only while eligible/idle, on schedule ----
  {
    FixedRng rng(0);  // every window at its minimum (deterministic)
    MoodEngine e;
    e.setRng(&rng);
    e.setConfig(glanceCfg());
    e.begin(0, 0);  // resting "default" (0)
    CHECK(e.nextGlanceAt() == 2000);  // begin + glanceMinMs
    CHECK(e.transient() == MoodTransient::NONE);
    CHECK(e.currentExpression() == 0);

    // Not eligible before the window.
    runFor(e, 1, 2000, 1);
    CHECK(e.transient() == MoodTransient::NONE);
    // Exactly at the window: the glance fires (idle + calm).
    e.tick(2000);
    CHECK(e.transient() == MoodTransient::GLANCE);
    CHECK(inGlancePool(e.currentExpression()));
    CHECK(e.currentExpression() != 0);  // never the resting face

    // The glance is a bounded transient: it ends at its own window
    // (300 ms floor) and the previous resting mood returns
    // automatically — no chaining, no latch.
    runFor(e, 2001, 2299, 1);
    CHECK(e.transient() == MoodTransient::GLANCE);
    e.tick(2300);
    CHECK(e.transient() == MoodTransient::NONE);
    CHECK(e.currentExpression() == 0);  // resting mood restored
    // The next glance is a fresh randomized window away (>= 2000 ms).
    CHECK(e.nextGlanceAt() >= 4300);

    // BORED phase (idle >= boredAfterMs): glances still occur (the
    // bored peek schedule is untouched and stays the bigger moment).
    // A bored peek is scheduled for 7000 (boredFirstMin at 5000); the
    // peek branch has priority that tick, so the loop waits for the
    // GLANCE specifically.
    runFor(e, 2301, 5000, 1);  // crosses boredAfterMs at 5000
    e.tick(5000);
    CHECK(e.phase() == MoodPhase::BORED);
    uint32_t t = 5001;
    while (e.transient() != MoodTransient::GLANCE && t < 30000) {
      e.tick(t++);
    }
    CHECK(e.transient() == MoodTransient::GLANCE);
    CHECK(inGlancePool(e.currentExpression()));
    // Glance ends; the resting face comes back in the bored phase.
    t += 300;
    e.tick(t);
    CHECK(e.transient() == MoodTransient::NONE);
    e.tick(t + 1);
    CHECK(e.currentExpression() == 0);
  }

  // ---- §9 no glance interrupts a transient / angry / dizzy ----
  {
    FixedRng rng(0);
    MoodEngine e;
    e.setRng(&rng);
    e.setConfig(glanceCfg());
    e.begin(0, 0);

    // (a) A live touch reaction is never interrupted: the reaction
    // (2000 ms) spans the first glance window entirely, and at its
    // expiry tick the glance re-arms AFTER the reaction — never
    // back-to-back.
    e.onTouch(0);
    CHECK(e.transient() == MoodTransient::TOUCH_REACT);
    runFor(e, 1, 1999, 1);
    CHECK(e.transient() == MoodTransient::TOUCH_REACT);  // no glance
    e.tick(2000);  // reaction expires; the glance would have been due
    CHECK(e.transient() == MoodTransient::NONE);
    CHECK(e.nextGlanceAt() == 4000);  // re-armed from the expiry tick
    e.tick(2001);
    CHECK(e.transient() == MoodTransient::NONE);

    // (b) A serial preview is never interrupted either.
    e.preview(6, 3000);  // angry face preview
    CHECK(e.transient() == MoodTransient::SERIAL_PREVIEW);
    runFor(e, 3001, 6999, 1);
    CHECK(e.transient() == MoodTransient::SERIAL_PREVIEW);
    e.tick(7000);
    CHECK(e.transient() == MoodTransient::NONE);

    // (c) The angry mood suppresses glances entirely (its face IS the
    // persistent display; no transient may play under it). Timeline:
    // lastTouch = 3000 (preview) -> bored at 8000 (peek fires at
    // 10000), angry at 13000. Everything before 13000 is legal idle
    // autonomy; from 13000 nothing but the angry face may show.
    runFor(e, 7001, 12999, 1);
    e.tick(13000);
    CHECK(e.phase() == MoodPhase::ANGRY);
    CHECK(e.currentExpression() == 6);
    runFor(e, 13001, 40000, 1);
    CHECK(e.transient() == MoodTransient::NONE);
    CHECK(e.currentExpression() == 6);
    // Touch restores calm; glances resume only after a fresh window.
    e.onTouch(40000);
    CHECK(e.phase() == MoodPhase::CALM);
    e.tick(40001);
    CHECK(e.nextGlanceAt() >= 40000);

    // (d) The dizzy override suppresses glances; they resume (fresh
    // window) after the override ends — never instantly on exit.
    // Timeline: lastTouch = 40000 (the touch above) keeps the phase
    // calm/bored through 50000; the dizzy window sits inside it.
    runFor(e, 40001, 41999, 1);  // reaction from the touch (c)
    e.tick(42000);
    CHECK(e.transient() == MoodTransient::NONE);
    e.enterDizzy(42001);
    CHECK(e.dizzyActive());
    runFor(e, 42001, 46999, 1);
    CHECK(e.transient() == MoodTransient::NONE);  // none under dizzy
    e.exitDizzy(47000);
    CHECK(!e.dizzyActive());
    e.tick(47001);
    // The first idle tick may legitimately fire the (stale, existing
    // Fix 6 behavior) bored peek scheduled at 47000 — but never an
    // instant glance.
    CHECK(e.transient() != MoodTransient::GLANCE);
    CHECK(e.nextGlanceAt() >= 47000);  // fresh window, not a stale one
    // ...and the first post-dizzy glance still lands in the pool.
    uint32_t t = 47002;
    while (e.transient() != MoodTransient::GLANCE && t < 60000) {
      e.tick(t++);
    }
    CHECK(e.transient() == MoodTransient::GLANCE);
    CHECK(inGlancePool(e.currentExpression()));

    // (e) Staleness guard: a glance window that elapsed ENTIRELY while
    // the engine was ineligible (e.g. the device was asleep) re-arms a
    // fresh window on the first idle tick instead of firing stale.
    // Config keeps every phase transition away so the only event is
    // the missed window.
    FixedRng rng2(0);
    MoodEngine e2;
    e2.setRng(&rng2);
    MoodConfig far;
    far.boredAfterMs = 600000;
    far.angryAfterMs = 700000;
    far.autoMinMs = 900000;
    far.autoMaxMs = 900000;
    far.glanceMinMs = 2000;
    far.glanceMaxMs = 4000;
    far.glanceShowMinMs = 300;
    far.glanceShowMaxMs = 300;
    e2.setConfig(far);
    e2.begin(0, 0);  // glance armed for 2000
    // Sleep-like gap: the next tick is at 20000 — the whole window
    // (and 4 more) passed unseen.
    e2.tick(20000);
    CHECK(e2.transient() == MoodTransient::NONE);  // no stale glance
    CHECK(e2.nextGlanceAt() == 22000);             // re-armed at now
    e2.tick(22000);
    CHECK(e2.transient() == MoodTransient::GLANCE);  // fresh window ok
  }

  // ---- §10 never selects the currently displayed expression ----
  {
    // (a) Long sweep with a spread RNG: every glance pick differs
    // from the expression that was displayed when it started (the
    // resting face while idle) and stays inside the verified pool.
    // A periodic touch keeps the engine out of the angry phase for
    // the whole sweep. (Back-to-back non-repetition has its own
    // deterministic proof in (c).)
    LcgRng rng(12345);
    MoodEngine e;
    e.setRng(&rng);
    e.setConfig(glanceCfg());
    e.begin(0, 0);
    int glanceCount = 0;
    bool wasGlance = false;
    for (uint32_t t = 0; t < 600000; t += 10) {
      if (t % 8000 == 0 && t > 0) e.onTouch(t);  // keep calm/bored only
      e.tick(t);
      if (e.transient() == MoodTransient::GLANCE) {
        if (!wasGlance) {  // count each glance exactly once (at start)
          const uint8_t shown = e.currentExpression();
          CHECK(inGlancePool(shown));
          CHECK(shown != e.restingIndex());  // not the displayed face
          glanceCount++;
        }
        wasGlance = true;
      } else {
        wasGlance = false;
      }
    }
    CHECK(glanceCount >= 50);  // the sweep really exercised glances

    // (b) Edge: the resting selection IS a glance expression (owner
    // selected look-left on the website). A glance must never pick
    // the currently displayed face (11) — only 12/13 remain.
    FixedRng rng2(0);
    MoodEngine e2;
    e2.setRng(&rng2);
    e2.setConfig(glanceCfg());
    e2.begin(0, 11);  // resting = "look-left"
    CHECK(e2.currentExpression() == 11);
    bool sawGlance = false;
    for (uint32_t t = 0; t < 60000; t += 1) {
      e2.tick(t);
      if (e2.transient() == MoodTransient::GLANCE) {
        CHECK(e2.currentExpression() != 11);
        sawGlance = true;
      }
    }
    CHECK(sawGlance);

    // (c) Consecutive-glance non-repetition is guaranteed even when
    // the RNG would pick the same pool member twice (FixedRng(0)
    // always draws pool[0] first — the exclusion scan must reroll).
    // The config pushes every phase transition far away so the sweep
    // is a PURE glance cycle (no touch can reset lastShownExpr_ in
    // between — the no-repeat chain stays strict).
    FixedRng rng3(0);
    MoodEngine e3;
    e3.setRng(&rng3);
    MoodConfig pure;
    pure.boredAfterMs = 600000;
    pure.angryAfterMs = 700000;
    pure.autoMinMs = 900000;
    pure.autoMaxMs = 900000;
    pure.glanceMinMs = 2000;
    pure.glanceMaxMs = 4000;
    pure.glanceShowMinMs = 300;
    pure.glanceShowMaxMs = 900;
    e3.setConfig(pure);
    e3.begin(0, 0);
    uint8_t last = 0;
    uint32_t now3 = 0;
    for (int i = 0; i < 6; i++) {
      // advance to the next glance
      while (e3.transient() == MoodTransient::NONE && now3 < 100000) {
        e3.tick(now3++);
      }
      CHECK(e3.transient() == MoodTransient::GLANCE);
      const uint8_t shown = e3.currentExpression();
      CHECK(inGlancePool(shown));
      CHECK(shown != last);
      last = shown;
      // advance past the glance window
      while (e3.transient() != MoodTransient::NONE && now3 < 200000) {
        e3.tick(now3++);
      }
      CHECK(e3.transient() == MoodTransient::NONE);
    }
  }

  // ---- §11 the 25-expression pack is untouched ----
  {
    CHECK(DASAI_EXPRESSION_COUNT == 25);
    // The glance pool indexes are the VERIFIED wire names (never
    // guessed): look-left / look-right / look-down.
    CHECK(strcmp(DASAI_EXPRESSION_NAMES[11], "look-left") == 0);
    CHECK(strcmp(DASAI_EXPRESSION_NAMES[12], "look-right") == 0);
    CHECK(strcmp(DASAI_EXPRESSION_NAMES[13], "look-down") == 0);
    // All 25 clips still decode their first frame clean (the pack
    // data is byte-identical — this commit touches no asset).
    for (uint8_t i = 0; i < DASAI_EXPRESSION_COUNT; i++) {
      uint8_t buf[facepack::DASAI_FRAME_BUFFER_BYTES];
      memset(buf, 0, sizeof(buf));
      CHECK(facepack::DasaiPlayer::applyFrame(DASAI_CLIPS[i], 0, buf));
      CHECK(DASAI_CLIPS[i].frames >= 1);
    }
    // Every glance pick is a valid pack index (facade guard).
    for (uint8_t i = 0; i < facepack::MOOD_GLANCE_POOL_COUNT; i++) {
      CHECK(facepack::MOOD_GLANCE_POOL[i] < DASAI_EXPRESSION_COUNT);
    }
  }
}
