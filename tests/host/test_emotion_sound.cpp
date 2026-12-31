// ============================================================
// test_emotion_sound.cpp — 0.7.0 emotion-based sound system
//
// The required owner scenarios, all pure/host-testable:
//   1. Touch without an emotion sound does not produce sound
//   2. The angry emotion starts the growling sound
//   3. The angry emotion repeats the growl at controlled intervals
//   4. Leaving the angry emotion stops further growling
//   5. Switching to a silent emotion stops the angry sound
//   6. Re-entering the angry emotion starts a fresh sound cycle
//   7. No overlapping sound sequences occur
//   8. Touch, gyro, display and application navigation are unaffected
//
// The sound authority under test is MoodEngine::serviceEmotionSound_()
// (the display-state cycle): a sound exists ONLY for emotions with an
// assigned effect (today exactly the angry face), it starts when that
// emotion becomes the displayed face, repeats at
// MoodConfig::angrySoundRepeatMs while it stays displayed and is
// cancelled the tick the displayed emotion changes. Touch reactions,
// peeks and previews of silent emotions never sound. The gyro/touch
// routing and startup-gate suites (test_gyro_nav / test_shell_nav /
// test_startup_nav / test_touch) run untouched in the same binary and
// prove requirement 8's navigation half.
//
// Timelines are traced exactly: a touch at t=2000 arms the inactivity
// clock, so the persistent angry mood becomes displayed at exactly
// t=12000 (idle == angryAfterMs == 10000); the growl interval is 1000
// ms and every tick below lands on that grid.
// ============================================================
#include <string.h>

#include "facepack/dasai_mochi.h"
#include "facepack/mood_engine.h"
#include "hal/input_hal.h"

#include "test_main.h"

using facepack::MoodConfig;
using facepack::MoodEngine;
using facepack::MoodPhase;
using facepack::MoodSound;
using facepack::MoodTransient;

namespace {

// Deterministic RNG: always the same value. 0 picks the first pool
// entry (smile reactions / minimum windows / Love on the angry-phase
// touch, since 0 < loveChance 30); 5 lands exactly on the angry
// expression in the reaction pool (pool[5 % 24] == 6).
class FixedRng : public facepack::MoodRng {
 public:
  explicit FixedRng(uint32_t v) : v_(v) {}
  uint32_t next() override { return v_; }

 private:
  uint32_t v_;
};

// Deterministic pseudo-random source (fixed-seed LCG) for the long
// mixed-interaction run.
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

// Records every sound with its timestamp and every cancel. The engine
// plays at most ONE burst per tick, so play index k was recorded
// during the tick whose `now` is at_[k].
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

// Accelerated but behavior-faithful timing set (same ratios as the
// firmware defaults; the growl interval is aligned to the 100 ms test
// grid so repetition instants are exact).
MoodConfig soundCfg() {
  MoodConfig c;
  c.boredAfterMs = 5000;
  c.angryAfterMs = 10000;
  c.boredFirstMinMs = 400;
  c.boredFirstMaxMs = 800;
  c.boredMinMs = 3000;
  c.boredMaxMs = 4000;
  c.loveChancePercent = 30;
  c.reactionMs = 800;
  c.autoMinMs = 3000;
  c.autoMaxMs = 5000;
  c.showMinMs = 600;
  c.showMaxMs = 900;
  c.soundOnAngryEntry = true;
  c.angrySoundRepeatMs = 1000;
  return c;
}

void run(MoodEngine& e, uint32_t from, uint32_t to, uint32_t step) {
  for (uint32_t t = from; t < to; t += step) e.tick(t);
}

// begin + one silent touch at 2000 (the standard interaction start):
// the angry mood therefore becomes displayed at exactly t=12000.
void armEngine(MoodEngine& e, facepack::MoodRng& rng, LogHook& hook) {
  e.setConfig(soundCfg());
  e.setRng(&rng);
  e.setSoundHook(&hook);
  e.begin(1000, 0);
  e.onTouch(2000);  // silent smile reaction (FixedRng 0 -> pool[0])
}

}  // namespace

// ============================================================

void run_emotion_sound_tests() {
  // ---- 1. Touch without an emotion sound does not produce sound ----
  // FixedRng(0) reacts with "smile" (pool[0]) — a SILENT emotion; the
  // reaction must play nothing, and the following calm/bored peeks
  // (also silent emotions) must stay silent too.
  {
    MoodEngine e;
    FixedRng rng(0);
    LogHook hook;
    armEngine(e, rng, hook);
    CHECK(e.currentExpression() == 1);
    CHECK(e.transient() == MoodTransient::TOUCH_REACT);
    run(e, 2000, 5000, 100);  // reaction + first peeks
    CHECK(hook.n_ == 0);      // touch alone NEVER sounds
    CHECK(hook.cancels_ == 0);
    CHECK(e.transient() == MoodTransient::NONE);  // reaction ended on time
    CHECK(e.currentExpression() == 0);            // back to Default
  }

  // ---- 2. The angry emotion starts the growling sound ----
  // (a) the persistent angry mood (idle >= angryAfterMs): the first
  //     tick that displays the angry face fires exactly one growl;
  {
    MoodEngine e;
    FixedRng rng(0);
    LogHook hook;
    armEngine(e, rng, hook);    // touch at 2000
    run(e, 2000, 12000, 100);   // silent peeks on the way, still calm
    CHECK(hook.n_ == 0);
    e.tick(12000);              // idle hits 10000 -> angry face displayed
    CHECK(e.phase() == MoodPhase::ANGRY);
    CHECK(e.currentExpression() == facepack::MOOD_EXPR_ANGRY);
    CHECK(hook.n_ == 1);
    CHECK(hook.kinds_[0] == MoodSound::ANGRY);
    CHECK(hook.at_[0] == 12000);
    // (b) a touch reaction that lands on the angry expression sounds
    //     for the SAME reason — the DISPLAYED emotion is angry — not
    //     because a touch happened.
    MoodEngine e2;
    FixedRng rng2(5);  // reaction pool pick -> expression 6 (angry)
    LogHook hook2;
    e2.setConfig(soundCfg());
    e2.setRng(&rng2);
    e2.setSoundHook(&hook2);
    e2.begin(1000, 0);
    e2.onTouch(2000);
    CHECK(e2.currentExpression() == facepack::MOOD_EXPR_ANGRY);
    e2.tick(2000);
    CHECK(hook2.n_ == 1);
    CHECK(hook2.kinds_[0] == MoodSound::ANGRY);
    CHECK(hook2.at_[0] == 2000);
    // (c) a serial preview of the angry face sounds identically (the
    //     sound follows the displayed face, whatever put it there).
    MoodEngine e3;
    FixedRng rng3(0);
    LogHook hook3;
    e3.setConfig(soundCfg());
    e3.setRng(&rng3);
    e3.setSoundHook(&hook3);
    e3.begin(1000, 0);
    e3.preview(facepack::MOOD_EXPR_ANGRY, 2000);
    e3.tick(2000);
    CHECK(hook3.n_ == 1);
    CHECK(hook3.kinds_[0] == MoodSound::ANGRY);
    CHECK(hook3.at_[0] == 2000);
  }

  // ---- 3. The growl repeats at controlled intervals while angry ----
  // Ticks every 100 ms; the repeat fires exactly every
  // angrySoundRepeatMs (1000 ms) — never per frame, never per loop
  // iteration, never bunched.
  {
    MoodEngine e;
    FixedRng rng(0);
    LogHook hook;
    armEngine(e, rng, hook);
    run(e, 2000, 12000, 100);   // up to (not incl.) the angry entry
    CHECK(hook.n_ == 0);
    e.tick(12000);              // entry growl at exactly 12000
    CHECK(hook.n_ == 1);
    run(e, 12100, 15600, 100);  // 3.5 s of angry face
    CHECK(hook.n_ == 4);        // entry + repeats at 13000/14000/15000
    CHECK(hook.at_[1] == 13000);
    CHECK(hook.at_[2] == 14000);
    CHECK(hook.at_[3] == 15000);
    for (uint32_t i = 0; i < hook.n_; i++) {
      CHECK(hook.kinds_[i] == MoodSound::ANGRY);
      if (i > 0) CHECK(hook.at_[i] - hook.at_[i - 1] == 1000);
    }
    CHECK(e.currentExpression() == facepack::MOOD_EXPR_ANGRY);
  }

  // ---- 4. Leaving the angry emotion stops further growling ----
  // A touch on the angry face reacts happy/Love (a SILENT emotion):
  // the pending repetitions are cancelled on that very tick and no
  // further growl ever fires.
  {
    MoodEngine e;
    FixedRng rng(0);  // angry-phase touch -> Love (0 < loveChance 30)
    LogHook hook;
    armEngine(e, rng, hook);
    run(e, 2000, 12000, 100);
    e.tick(12000);              // angry entry growl
    CHECK(hook.n_ == 1);
    run(e, 12100, 15500, 100);  // repeats at 13000/14000/15000
    CHECK(hook.n_ == 4);
    e.onTouch(15600);           // touch while angry -> Love reaction
    CHECK(e.phase() == MoodPhase::CALM);
    CHECK(e.currentExpression() == facepack::MOOD_EXPR_LOVE);
    e.tick(15600);              // displayed emotion changed -> cancel
    CHECK(hook.cancels_ >= 1);
    CHECK(hook.n_ == 4);        // no growl for the Love reaction
    run(e, 15700, 22000, 100);  // reaction end, calm peeks — all silent
    CHECK(hook.n_ == 4);        // the growl never came back
    CHECK(e.currentExpression() == 0);
  }

  // ---- 5. Switching to a silent emotion stops the angry sound ----
  // While the angry mood is growling, a serial preview of a silent
  // emotion (love) replaces the displayed face: cancel on that tick,
  // and nothing plays for the rest of the preview window.
  {
    MoodEngine e;
    FixedRng rng(0);
    LogHook hook;
    armEngine(e, rng, hook);
    run(e, 2000, 12000, 100);
    e.tick(12000);              // angry entry growl, cycle armed
    CHECK(hook.n_ == 1);
    e.preview(facepack::MOOD_EXPR_LOVE, 12500);  // silent emotion
    e.tick(12500);
    CHECK(e.currentExpression() == facepack::MOOD_EXPR_LOVE);
    CHECK(hook.cancels_ >= 1);
    run(e, 12600, 16600, 100);  // preview window + return to Default
    CHECK(hook.n_ == 1);        // no further growls
    CHECK(e.currentExpression() == 0);
  }

  // ---- 6. Re-entering the angry emotion starts a FRESH cycle ----
  // After the cancel above, idle runs out again: the re-entry fires a
  // new growl immediately and the repeat interval restarts from THAT
  // instant (not from the cancelled schedule).
  {
    MoodEngine e;
    FixedRng rng(0);
    LogHook hook;
    armEngine(e, rng, hook);
    run(e, 2000, 12000, 100);
    e.tick(12000);              // first angry window (growl #1)
    e.preview(facepack::MOOD_EXPR_LOVE, 12500);
    e.tick(12500);              // cancelled
    CHECK(hook.cancels_ >= 1);
    run(e, 12600, 22500, 100);  // calm again, silent peeks
    CHECK(hook.n_ == 1);
    e.tick(22500);              // idle 10000 -> ANGRY again
    CHECK(e.phase() == MoodPhase::ANGRY);
    CHECK(hook.n_ == 2);        // fresh entry growl NOW
    CHECK(hook.at_[1] == 22500);
    e.tick(23500);              // interval restarted from 22500
    CHECK(hook.n_ == 3);
    CHECK(hook.at_[2] == 23500);
    CHECK(hook.kinds_[1] == MoodSound::ANGRY);
    CHECK(hook.kinds_[2] == MoodSound::ANGRY);
  }

  // ---- 7. No overlapping or stacked sound sequences ----
  // A long mixed run (touches every 12 s cross the anger threshold in
  // between; reactions vary via the LCG). Invariants: every sound is
  // the angry growl and only while the angry face is displayed; two
  // plays never share a tick; consecutive plays are either at least a
  // full interval apart (steady repetition) or separated by a cancel
  // (a fresh cycle after an interruption) — the engine can never run
  // two sound cycles at once.
  {
    MoodEngine e;
    e.setConfig(soundCfg());
    LcgRng rng(777);
    e.setRng(&rng);
    LogHook hook;
    e.setSoundHook(&hook);
    e.begin(1000, 0);
    uint32_t checked = 0;
    uint32_t lastCancelCount = 0;
    for (uint32_t t = 1000; t < 100000; t += 100) {
      if (t % 12000 == 0) e.onTouch(t);
      e.tick(t);
      while (checked < hook.n_ && checked < 128) {
        CHECK(hook.kinds_[checked] == MoodSound::ANGRY);
        CHECK(e.currentExpression() == facepack::MOOD_EXPR_ANGRY);
        CHECK(checked == 0 || hook.at_[checked] > hook.at_[checked - 1]);
        if (checked > 0) {
          const uint32_t gap = hook.at_[checked] - hook.at_[checked - 1];
          const bool freshCycle = hook.cancels_ > lastCancelCount;
          CHECK(gap >= 1000 || freshCycle);
        }
        lastCancelCount = hook.cancels_;
        checked++;
      }
    }
    CHECK(hook.n_ > 0);        // the run did growl
    CHECK(hook.cancels_ > 0);  // ...and every window ended in a cancel
  }

  // ---- 8. Touch, gyro, display and navigation are unaffected ----
  // The reaction lifecycle is identical to the pre-update behavior:
  // one reaction per touch, the scheduled window, the return to
  // Default, the phase machine — only the sound layer changed.
  {
    MoodEngine e;
    FixedRng rng(0);
    LogHook hook;
    armEngine(e, rng, hook);
    // Touch still fires exactly one reaction, displayed immediately
    // (a NON-resting expression; the pick never repeats the previous
    // one, so this second reaction is not the smile from armEngine).
    e.onTouch(4000);
    const uint8_t reactionExpr = e.currentExpression();
    CHECK(reactionExpr != 0);
    CHECK(e.transient() == MoodTransient::TOUCH_REACT);
    CHECK(e.transientUntilMs() == 4800);  // scheduled end unchanged
    // The reaction still ends exactly on schedule -> Default face.
    e.tick(4799);
    CHECK(e.currentExpression() == reactionExpr);  // still playing before
    e.tick(4800);
    CHECK(e.transient() == MoodTransient::NONE);
    CHECK(e.currentExpression() == 0);
    // The phase machine still enters anger on the same idle threshold,
    // the angry mood growls there (policy, not touch), and a touch
    // still restores calm immediately with a silent Love reaction.
    run(e, 4800, 14000, 100);  // touch clock was reset at 4000
    e.tick(14000);                         // idle hits 10000 here
    CHECK(e.phase() == MoodPhase::ANGRY);  // same threshold as before
    CHECK(hook.n_ == 1);                   // the ANGRY mood's own growl
    CHECK(hook.at_[0] == 14000);
    e.onTouch(14100);
    CHECK(e.phase() == MoodPhase::CALM);
    e.tick(14100);                         // Love reaction: silent
    CHECK(hook.n_ == 1);                   // no sound for the touch
    CHECK(hook.cancels_ >= 1);             // growl cycle cancelled
    // Glue level: the pack still renders reactions and returns to
    // Default; the sound policy holds through facepack::* too.
    facepack::setMoodConfig(soundCfg());
    facepack::setMoodRng(&rng);
    LogHook glueHook;
    facepack::setMoodSoundHook(&glueHook);
    facepack::configure(true, 0, 1000);
    CHECK(facepack::active());
    facepack::onTouch(30000);
    CHECK(facepack::currentExpression() != 0);  // reaction still fires
    facepack::tick(30800);                      // reaction window over
    CHECK(facepack::currentExpression() == 0);  // ALWAYS Default
    CHECK(glueHook.n_ == 0);                    // and silent
    facepack::configure(false, 0, 0);
    facepack::setMoodRng(nullptr);
    facepack::setMoodSoundHook(nullptr);
    facepack::setMoodConfig(MoodConfig());
    CHECK(!facepack::active());
    // Gyro/touch navigation routing, same-cycle priority and the
    // startup gate are exercised unchanged by test_gyro_nav,
    // test_shell_nav, test_startup_nav and test_touch in this binary —
    // this update touches none of their inputs.
  }
}
