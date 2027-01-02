// ============================================================
// test_dizzy_gyro.cpp — Fix 6: gyroscope Dizzy Mood
//
// Covers the three new layers end to end (all pure/host-testable):
//
//   1. GyroDizzyClassifier (hal/gyro_dizzy) — the SEPARATE rotation-
//      gesture channel: detection (sustained vigorous rotation,
//      threshold + vigor-accumulation debounce + dwell), release
//      (settle hysteresis), and — the owner's hard requirement — a
//      NORMAL MENU TILT NEVER TRIGGERS DIZZY.
//   2. Channel separation against the REAL tilt navigation engine
//      (hal::GyroTiltEngine): the same sample stream fed to both —
//      slow tilt-and-hold navigates (UP/DOWN) and never dizzy; a
//      vigorous shake dizzies and never navigates.
//   3. os::decideDizzyMoodAction — the priority table (startup /
//      sleep > navigation > Dizzy > normal mood), including the boot
//      window and the fail-safe sensor-loss release.
//   4. MoodEngine dizzy integration — the dizzy face (the pack's
//      "glitch" expression, verified against DASAI_EXPRESSION_NAMES —
//      never an invented ID), the rotating-style DIZZY Grrr cycle
//      (start / repeat / cancel), suppression of reactions, peeks and
//      previews under the override, the controlled return of the
//      previous/default mood (including the ANGRY phase), and the
//      master mute.
// ============================================================
#include <string.h>

#include "facepack/dasai_mochi.h"
#include "facepack/mood_engine.h"
#include "hal/gyro_dizzy.h"
#include "hal/gyro_math.h"
#include "os_core/os_constants.h"
#include "os_core/shell_nav.h"

#include "test_main.h"

using facepack::MoodConfig;
using facepack::MoodEngine;
using facepack::MoodPhase;
using facepack::MoodSound;
using facepack::MoodTransient;
using hal::GyroDizzyClassifier;
using hal::GyroDizzyEvent;
using hal::GyroDizzyTune;
using hal::GyroSample;
using hal::InputEvent;

namespace {

// MPU6050 raw counts for a rate in deg/s (fixed ±250 dps scale).
int16_t dps(float v) { return (int16_t)(v * hal::kGyroLsbPerDps); }

// Upright-still accel frame (Z = +1 g), rotation applied via gz.
GyroSample spin(float rateDps) {
  GyroSample s;
  s.ax = 0;
  s.ay = 0;
  s.az = 16384;
  s.gx = 0;
  s.gy = 0;
  s.gz = dps(rateDps);
  return s;
}

// Feed `frames` samples at 10 ms cadence (the sensor's 100 Hz rate)
// starting at t0; returns the `now` at which `ev` fired (0 = never).
uint32_t feedProfile(GyroDizzyClassifier& c, uint32_t t0, int frames,
                     float rateDps, GyroDizzyEvent ev) {
  for (int i = 0; i < frames; i++) {
    const uint32_t t = t0 + (uint32_t)i * 10;
    if (c.update(spin(rateDps), t) == ev) return t;
  }
  return 0;
}

class FixedRng : public facepack::MoodRng {
 public:
  explicit FixedRng(uint32_t v) : v_(v) {}
  uint32_t next() override { return v_; }

 private:
  uint32_t v_;
};

class LogHook : public facepack::MoodSoundHook {
 public:
  void play(MoodSound s, uint32_t now) override {
    if (n_ < 128) {
      kinds_[n_] = s;
      at_[n_] = now;
    }
    n_++;
  }
  void cancel(uint32_t now) override {
    (void)now;
    cancels_++;
  }
  uint32_t n_ = 0;
  MoodSound kinds_[128];
  uint32_t at_[128];
  uint32_t cancels_ = 0;
};

// Accelerated, 100-ms-grid behavior config (same shape as the emotion
// suites use; the dizzy repeat interval is a design constant and is
// aligned so repetition instants on the grid are exact).
MoodConfig dizzyCfg() {
  MoodConfig c;
  c.boredAfterMs = 5000;
  c.angryAfterMs = 10000;
  c.boredFirstMinMs = 400;
  c.boredFirstMaxMs = 800;
  c.boredMinMs = 3000;
  c.boredMaxMs = 4000;
  c.reactionMs = 800;
  c.autoMinMs = 3000;
  c.autoMaxMs = 5000;
  c.showMinMs = 600;
  c.showMaxMs = 900;
  c.angrySoundRepeatMs = 1000;
  return c;
}

void run(MoodEngine& e, uint32_t from, uint32_t to, uint32_t step) {
  for (uint32_t t = from; t < to; t += step) e.tick(t);
}

}  // namespace

// ============================================================

void run_dizzy_gyro_tests() {
  // ---- 1. Classifier: detection, dwell, release ----
  {
    // (a) A still device never dizzies.
    GyroDizzyClassifier c;
    CHECK(feedProfile(c, 1000, 300, 0.0f, GyroDizzyEvent::START) == 0);
    CHECK(!c.active());
    CHECK(c.vigorMs() == 0);

    // (b) THE owner requirement: a slow menu tilt NEVER triggers
    //     dizzy. A deliberate tilt is slow (~20-28 dps, well below
    //     the 110 dps trigger); 6 s of it (tilt + hold + return)
    //     produces no START.
    GyroDizzyClassifier c2;
    CHECK(feedProfile(c2, 1000, 600, 28.0f, GyroDizzyEvent::START) == 0);
    CHECK(!c2.active());

    // (c) Sustained moderate motion (90 dps — between release and
    //     trigger, the "tilt too fast to navigate but not a shake"
    //     band) never accumulates to a START.
    GyroDizzyClassifier c3;
    CHECK(feedProfile(c3, 1000, 600, 90.0f, GyroDizzyEvent::START) == 0);
    CHECK(!c3.active());

    // (d) Sustained vigorous rotation confirms after the dwell
    //     (350 ms of accumulated vigor at 10 ms steps = 35 samples).
    GyroDizzyClassifier c4;
    const uint32_t startAt = feedProfile(c4, 1000, 60, 150.0f,
                                         GyroDizzyEvent::START);
    CHECK(startAt == 1000 + 350);
    CHECK(c4.active());

    // (e) A vigorous burst shorter than the dwell, then still: no
    //     START (the calm reset clears the accumulation).
    GyroDizzyClassifier c5;
    CHECK(feedProfile(c5, 1000, 20, 160.0f, GyroDizzyEvent::START) == 0);
    CHECK(feedProfile(c5, 1200, 200, 0.0f, GyroDizzyEvent::START) == 0);
    CHECK(!c5.active());
    CHECK(c5.vigorMs() == 0);

    // (f) An oscillating shake (vigor holds through the moderate dips
    //     between strokes) still confirms — the gesture is one
    //     continuous motion.
    GyroDizzyClassifier c6;
    bool fired = false;
    uint32_t vigorAtCalm = 0;
    for (int i = 0; i < 120 && !fired; i++) {
      const uint32_t t = 1000 + (uint32_t)i * 10;
      const float rate = (i % 20 < 12) ? 165.0f : 60.0f;  // stroke / dip
      if (c6.update(spin(rate), t) == GyroDizzyEvent::START) fired = true;
      if (i % 20 == 15) vigorAtCalm = c6.vigorMs();
    }
    CHECK(fired);
    (void)vigorAtCalm;

    // (g) Release hysteresis: while active, calm BELOW settleMs does
    //     not release; continuous calm past settleMs (1200 ms) does.
    //     (feedProfile stops ON the START event, so c4's last motion
    //     sample is the START instant 1350 — the END can only land at
    //     1350 + 1200 = 2550.)
    CHECK(feedProfile(c4, 1600, 80, 0.0f, GyroDizzyEvent::END) == 0);
    CHECK(c4.active());  // 790 ms calm < 1200 ms settle
    CHECK(feedProfile(c4, 2400, 50, 0.0f, GyroDizzyEvent::END) == 2550);
    CHECK(!c4.active());

    // (h) Any movement while active re-arms the settle timer.
    //     (c7 STARTs at 1350 — its last motion sample; the END would
    //     be due at 2550 — the jerk at 2200 moves it to 3400.)
    GyroDizzyClassifier c7;
    CHECK(feedProfile(c7, 1000, 60, 150.0f, GyroDizzyEvent::START) != 0);
    CHECK(feedProfile(c7, 1600, 60, 0.0f, GyroDizzyEvent::END) == 0);
    CHECK(c7.active());
    CHECK(c7.update(spin(80.0f), 2200) == GyroDizzyEvent::NONE);
    CHECK(feedProfile(c7, 2210, 60, 0.0f, GyroDizzyEvent::END) == 0);
    CHECK(c7.active());  // only 590 ms calm since the jerk
    CHECK(feedProfile(c7, 2810, 65, 0.0f, GyroDizzyEvent::END) == 3400);
    CHECK(!c7.active());

    // (i) Rapid re-fire: after END the classifier re-arms from zero.
    CHECK(feedProfile(c7, 4000, 60, 150.0f, GyroDizzyEvent::START) != 0);

    // (j) reset() clears everything.
    c7.reset();
    CHECK(!c7.active());
    CHECK(feedProfile(c7, 5000, 10, 150.0f, GyroDizzyEvent::START) == 0);

    // (k) Gap catch-up cap: after a 500 ms sampling gap one vigorous
    //     step injects at most maxStepMs (50 ms) of vigor — a stall
    //     can never instantly fabricate a gesture.
    GyroDizzyClassifier c8;
    c8.update(spin(0.0f), 1000);
    CHECK(c8.update(spin(150.0f), 1500) == GyroDizzyEvent::NONE);
    CHECK(c8.vigorMs() == 50);
  }

  // ---- 2. Channel separation against the REAL tilt engine ----
  {
    // (a) Slow tilt-and-hold: the tilt engine NAVIGATES (one UP/DOWN
    //     event), the dizzy classifier stays silent.
    hal::GyroTiltEngine engine;
    GyroDizzyClassifier dizzy;
    uint32_t navEvents = 0;
    // 0 -> 30 deg over 1.5 s (20 deg/s), hold 1 s, back to 0.
    for (int i = 0; i < 350; i++) {
      const uint32_t t = 1000 + (uint32_t)i * 10;
      const float rate = (i < 150) ? 20.0f : (i < 250 ? 0.0f : -20.0f);
      const float angleDeg = (i < 150)   ? 30.0f * (float)i / 150.0f
                             : (i < 250) ? 30.0f
                                         : 30.0f * (float)(350 - i) / 100.0f;
      GyroSample s;
      s.ax = 0;
      s.ay = (int16_t)(sinf(angleDeg * 0.0174533f) * 16384.0f);
      s.az = (int16_t)(cosf(angleDeg * 0.0174533f) * 16384.0f);
      s.gx = 0;
      s.gy = 0;
      s.gz = dps(rate);
      if (engine.update(s, t) != InputEvent::NONE) navEvents++;
      CHECK(dizzy.update(s, t) != GyroDizzyEvent::START);
    }
    CHECK(navEvents == 1);  // exactly one event per completed tilt
    CHECK(!dizzy.active());

    // (b) Vigorous rotation: the dizzy classifier fires, the tilt
    //     engine NEVER navigates (motion gate + debounce).
    hal::GyroTiltEngine engine2;
    GyroDizzyClassifier dizzy2;
    uint32_t navEvents2 = 0;
    bool dizzyFired = false;
    for (int i = 0; i < 400; i++) {
      const uint32_t t = 1000 + (uint32_t)i * 10;
      // 5 Hz shake: 100 ms strokes at ±180 dps, accel swinging ±0.3 g.
      const float rate = ((i / 10) % 2 == 0) ? 180.0f : -180.0f;
      const float ay = 0.3f * sinf((float)i * 0.314f);
      GyroSample s;
      s.ax = 0;
      s.ay = (int16_t)(ay * 16384.0f);
      s.az = (int16_t)(cosf(ay) * 16384.0f);
      s.gx = 0;
      s.gy = 0;
      s.gz = dps(rate);
      if (engine2.update(s, t) != InputEvent::NONE) navEvents2++;
      if (dizzy2.update(s, t) == GyroDizzyEvent::START) dizzyFired = true;
    }
    CHECK(dizzyFired);       // the shake really dizzied
    CHECK(navEvents2 == 0);  // ...and never navigated
  }

  // ---- 3. os::decideDizzyMoodAction priority table ----
  {
    using os::decideDizzyMoodAction;
    using os::DizzyMoodAction;
    const uint32_t kNoBoot = UINT32_MAX;

    // Not active + START + awake + home + pack + ready -> ENTER.
    CHECK(decideDizzyMoodAction(GyroDizzyEvent::START, false, false, false,
                                true, true, true, kNoBoot) ==
          os::DizzyMoodAction::ENTER_DIZZY);
    // Priority 1: never during sleep, on the wake cycle, or inside the
    // startup boot window (the gyro channel belongs to startup there).
    CHECK(decideDizzyMoodAction(GyroDizzyEvent::START, false, false, true,
                                true, true, true, kNoBoot) ==
          os::DizzyMoodAction::NONE);
    CHECK(decideDizzyMoodAction(GyroDizzyEvent::START, false, true, false,
                                true, true, true, kNoBoot) ==
          os::DizzyMoodAction::NONE);
    CHECK(decideDizzyMoodAction(GyroDizzyEvent::START, false, false, false,
                                true, true, true, 0) ==
          os::DizzyMoodAction::NONE);
    CHECK(decideDizzyMoodAction(
              GyroDizzyEvent::START, false, false, false, true, true, true,
              os::GYRO_BOOT_COOLDOWN_MS - 1) == os::DizzyMoodAction::NONE);
    // The window expires exactly at the cooldown boundary.
    CHECK(decideDizzyMoodAction(
              GyroDizzyEvent::START, false, false, false, true, true, true,
              os::GYRO_BOOT_COOLDOWN_MS) ==
          os::DizzyMoodAction::ENTER_DIZZY);
    // Priority 2: not on other screens, not without the pack, not
    // without a live sensor.
    CHECK(decideDizzyMoodAction(GyroDizzyEvent::START, false, false, false,
                                false, true, true, kNoBoot) ==
          os::DizzyMoodAction::NONE);
    CHECK(decideDizzyMoodAction(GyroDizzyEvent::START, false, false, false,
                                true, false, true, kNoBoot) ==
          os::DizzyMoodAction::NONE);
    CHECK(decideDizzyMoodAction(GyroDizzyEvent::START, false, false, false,
                                true, true, false, kNoBoot) ==
          os::DizzyMoodAction::NONE);
    // Non-events never enter.
    CHECK(decideDizzyMoodAction(GyroDizzyEvent::NONE, false, false, false,
                                true, true, true, kNoBoot) ==
          os::DizzyMoodAction::NONE);
    CHECK(decideDizzyMoodAction(GyroDizzyEvent::END, false, false, false,
                                true, true, true, kNoBoot) ==
          os::DizzyMoodAction::NONE);

    // Active: sleep / navigation away / sensor loss END it immediately
    // (a navigation event can never leave Dizzy stuck).
    CHECK(decideDizzyMoodAction(GyroDizzyEvent::NONE, true, false, true,
                                true, true, true, kNoBoot) ==
          os::DizzyMoodAction::EXIT_DIZZY);
    CHECK(decideDizzyMoodAction(GyroDizzyEvent::NONE, true, false, false,
                                false, true, true, kNoBoot) ==
          os::DizzyMoodAction::EXIT_DIZZY);
    CHECK(decideDizzyMoodAction(GyroDizzyEvent::NONE, true, false, false,
                                true, true, false, kNoBoot) ==
          os::DizzyMoodAction::EXIT_DIZZY);
    // The controlled release: the classifier's END on the home face.
    CHECK(decideDizzyMoodAction(GyroDizzyEvent::END, true, false, false,
                                true, true, true, kNoBoot) ==
          os::DizzyMoodAction::EXIT_DIZZY);
    // While active and nothing changed: continue.
    CHECK(decideDizzyMoodAction(GyroDizzyEvent::NONE, true, false, false,
                                true, true, true, kNoBoot) ==
          os::DizzyMoodAction::NONE);
    CHECK(decideDizzyMoodAction(GyroDizzyEvent::START, true, false, false,
                                true, true, true, kNoBoot) ==
          os::DizzyMoodAction::NONE);
  }

  // ---- 4. MoodEngine dizzy integration ----
  {
    // (a) The dizzy face is the existing "glitch" expression (17) —
    //     the pack has no dedicated dizzy asset (verified, not
    //     invented), the entry drops any live reaction, the sound
    //     cycle switches to DIZZY on the same tick, and the reaction's
    //     cycle is cancelled.
    MoodEngine e;
    FixedRng rng(0);
    LogHook hook;
    e.setConfig(dizzyCfg());
    e.setRng(&rng);
    e.setSoundHook(&hook);
    e.begin(1000, 0);
    e.onTouch(2000);  // smile reaction (HAPPY cycle)
    e.tick(2000);
    CHECK(hook.n_ == 1);
    CHECK(hook.kinds_[0] == MoodSound::HAPPY);
    e.enterDizzy(2100);
    CHECK(e.dizzyActive());
    CHECK(e.currentExpression() == facepack::MOOD_EXPR_DIZZY_FACE);
    CHECK(e.transient() == MoodTransient::NONE);  // reaction dropped
    CHECK(strcmp(facepack::DASAI_EXPRESSION_NAMES
                     [facepack::MOOD_EXPR_DIZZY_FACE],
                 "glitch") == 0);
    e.tick(2100);
    CHECK(hook.cancels_ == 1);  // HAPPY cycle cancelled the same tick
    CHECK(hook.n_ == 2);
    CHECK(hook.kinds_[1] == MoodSound::DIZZY);
    CHECK(hook.at_[1] == 2100);

    // (b) The DIZZY Grrr CONTINUES while the condition lasts: repeats
    //     every 520 ms (the 100 ms grid lands on +600), never per
    //     frame; no peeks start under the override in a long run.
    run(e, 2200, 5200, 100);  // 3 s of dizzy
    CHECK(hook.n_ == 7);      // 2100 + repeats at 2700/3300/3900/4500/5100
    CHECK(hook.at_[2] == 2700);
    CHECK(hook.at_[6] == 5100);
    for (uint32_t i = 1; i < hook.n_; i++) {
      CHECK(hook.kinds_[i] == MoodSound::DIZZY);
    }
    CHECK(e.transient() == MoodTransient::NONE);  // no peek ever started

    // (c) A touch under the override counts as activity but starts no
    //     reaction and does not end the dizzy mood.
    const uint32_t idleBefore = e.inactivityMs(5300);
    e.onTouch(5300);
    CHECK(e.transient() == MoodTransient::NONE);
    CHECK(e.inactivityMs(5300) == 0);  // clock reset
    CHECK(e.dizzyActive());
    CHECK(idleBefore == 5300 - 2000);
    e.tick(5300);
    CHECK(hook.n_ == 7);  // still only the DIZZY cycle

    // (d) A serial preview under the override is suppressed too.
    e.preview(facepack::MOOD_EXPR_ANGRY, 5400);
    CHECK(e.transient() == MoodTransient::NONE);

    // (e) Controlled release: exit returns the previous/default mood
    //     (resting Default here), cancels the DIZZY cycle, and the
    //     resting face stays silent (the run stops before the 8300
    //     autonomy peek so only the override teardown is observed).
    e.exitDizzy(5500);
    CHECK(!e.dizzyActive());
    e.tick(5500);
    CHECK(hook.cancels_ == 2);
    CHECK(hook.n_ == 7);  // nothing plays for the silent Default face
    CHECK(e.currentExpression() == 0);
    run(e, 5600, 8300, 100);
    CHECK(hook.n_ == 7);
    CHECK(e.currentExpression() == 0);
  }

  {
    // (f) Dizzy OVER the angry phase: the display and sound switch to
    //     dizzy, and on release the ANGRY mood's own growl cycle
    //     resumes (previous mood restored, correct Grrr behavior).
    MoodEngine e;
    FixedRng rng(0);
    LogHook hook;
    e.setConfig(dizzyCfg());
    e.setRng(&rng);
    e.setSoundHook(&hook);
    e.begin(1000, 0);
    e.tick(11000);  // idle 10000 -> ANGRY displayed, entry growl
    CHECK(e.phase() == MoodPhase::ANGRY);
    CHECK(e.currentExpression() == facepack::MOOD_EXPR_ANGRY);
    CHECK(hook.n_ == 1);
    CHECK(hook.kinds_[0] == MoodSound::ANGRY);
    e.enterDizzy(11100);
    e.tick(11100);
    CHECK(hook.cancels_ == 1);
    CHECK(hook.n_ == 2);
    CHECK(hook.kinds_[1] == MoodSound::DIZZY);
    CHECK(e.currentExpression() == facepack::MOOD_EXPR_DIZZY_FACE);
    e.exitDizzy(12000);
    e.tick(12000);
    CHECK(hook.cancels_ == 2);
    CHECK(hook.n_ == 3);
    CHECK(hook.kinds_[2] == MoodSound::ANGRY);  // fresh ANGRY cycle
    CHECK(hook.at_[2] == 12000);
    CHECK(e.currentExpression() == facepack::MOOD_EXPR_ANGRY);
    // The dizzy detour did not reset the angry phase's idle clock
    // (no touch happened): the next growl repeats one interval later.
    e.tick(13000);
    CHECK(hook.n_ == 4);
    CHECK(hook.at_[3] == 13000);

    // (g) Master mute (soundOnAngryEntry=false) silences the dizzy
    //     mood too — one gate for all emotion sounds.
    MoodEngine e2;
    FixedRng rng2(0);
    LogHook hook2;
    MoodConfig mute = dizzyCfg();
    mute.soundOnAngryEntry = false;
    e2.setConfig(mute);
    e2.setRng(&rng2);
    e2.setSoundHook(&hook2);
    e2.begin(1000, 0);
    e2.enterDizzy(2000);
    e2.tick(2000);
    e2.tick(3000);
    CHECK(hook2.n_ == 0);
    CHECK(hook2.cancels_ == 0);
    CHECK(e2.currentExpression() == facepack::MOOD_EXPR_DIZZY_FACE);

    // (h) The override never survives begin() (a fresh enable/pack
    //     restart starts calm on the resting face).
    e2.begin(4000, 0);
    CHECK(!e2.dizzyActive());
    CHECK(e2.currentExpression() == 0);
  }
}
