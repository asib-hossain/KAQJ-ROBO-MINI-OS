// ============================================================
// test_emotion_sound.cpp — 0.7.1/0.7.2 emotion-based Ghar Ghar sound
//
// The required owner scenarios, all pure/host-testable:
//   1. Touch input itself NEVER produces sound (a touch that reacts
//      to a silent emotion stays silent; a sound only ever comes
//      from the DISPLAYED emotion's own assigned effect)
//   2. The angry emotion starts the growling sound
//   3. The angry emotion repeats the growl at controlled intervals
//   4. Leaving the angry emotion stops further growling
//   5. Switching to a silent emotion stops the angry sound
//   6. Re-entering the angry emotion starts a fresh sound cycle
//   7. No overlapping sound sequences occur (any mood combination)
//   8. Touch, gyro, display and application navigation are unaffected
//   9. Cancellation when changing moods (sounding -> sounding ->
//      silent); every new mood (wow/happy/love/surprised/sleepy)
//      repeats its own phrase at ITS OWN interval while displayed
//      (0.7.2 Fix 6: continuous Grrr, no per-frame restarts)
//  10. Silent moods produce no sound (exhaustive preview sweep over
//      every one of the 18 silent expressions)
//  11. Continuous-sound invariants (Fix 6): every assigned mood's
//      repeat interval is longer than its own burst (seamless loop —
//      a repetition can never truncate the previous phrase) and every
//      pattern stays in the low Ghar-Ghar band (no beeps)
//
// The sound authority under test is MoodEngine::serviceEmotionSound_()
// (the display-state cycle). Assigned set (verified wire names):
// smile+laugh -> HAPPY, love -> LOVE, stars -> WOW, angry -> ANGRY,
// sleepy -> SLEEPY, sneeze -> SURPRISED; every other expression is
// silent. EVERY assigned mood repeats while its face stays displayed
// (each at its own designed interval; angry keeps its configurable
// angrySoundRepeatMs). The dizzy mood's sound is STATE-driven and is
// covered by test_dizzy_gyro.cpp together with the rotation channel.
// The gyro/touch routing and startup-gate suites (test_gyro_nav /
// test_shell_nav / test_startup_nav / test_touch) run untouched in
// the same binary and prove requirement 8's navigation half.
//
// Timelines are traced exactly with the deterministic FixedRng: a
// touch at t=2000 shows the smile reaction (FixedRng 0 -> pool[0])
// until 2800; the calm peeks then land on laugh (the pick excludes
// the shown expression, so pool[0]=smile rerolls into pool[1]=laugh)
// at 5800-6400 and the boredom threshold schedules the sleepy peek;
// the persistent angry mood becomes displayed at exactly t=12000
// (idle == angryAfterMs == 10000); the angry interval is 1000 ms and
// every tick below lands on that grid. Every play/cancel instant
// asserted below follows from that derivation, including each mood's
// own repeat interval (happy 500 / wow 760 / love 650 / surprised 620
// / sleepy 860 ms).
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
// touch, since 0 < loveChance 30); 3 lands on smirk (a silent
// expression); 5 lands exactly on the angry expression in the
// reaction pool (pool[5 % 24] == 6).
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

// begin + one smile touch at 2000 (the standard interaction start):
// the smile reaction plays its HAPPY burst at 2000 and repeats it at
// 500 ms while the face stays; the angry mood therefore becomes
// displayed at exactly t=12000.
void armEngine(MoodEngine& e, facepack::MoodRng& rng, LogHook& hook) {
  e.setConfig(soundCfg());
  e.setRng(&rng);
  e.setSoundHook(&hook);
  e.begin(1000, 0);
  e.onTouch(2000);  // FixedRng 0 -> pool[0] (smile reaction)
}

}  // namespace

// ============================================================

void run_emotion_sound_tests() {
  // ---- 1. Touch input itself NEVER produces sound ----
  // (a) A touch that reacts to a SILENT emotion (FixedRng 3 ->
  //     pool[3] = smirk) stays completely silent through the whole
  //     reaction window; the touch event itself added nothing.
  {
    MoodEngine e;
    FixedRng rng(3);
    LogHook hook;
    armEngine(e, rng, hook);
    CHECK(e.currentExpression() == 4);  // smirk
    CHECK(e.transient() == MoodTransient::TOUCH_REACT);
    run(e, 2000, 4900, 100);  // reaction window ends at 2800
    CHECK(hook.n_ == 0);      // touch alone NEVER sounds
    CHECK(hook.cancels_ == 0);
    CHECK(e.transient() == MoodTransient::NONE);  // ended on time
    CHECK(e.currentExpression() == 0);            // back to Default
  }

  // (c) The SAME emotion displayed through a touch and through a
  //     serial preview sound IDENTICALLY — the sound belongs to the
  //     displayed emotion, not to the touch event.
  {
    MoodEngine touchPath;
    FixedRng rng(0);
    LogHook touchHook;
    armEngine(touchPath, rng, touchHook);  // smile via touch
    touchPath.tick(2000);                  // the cycle observes it here
    CHECK(touchHook.n_ == 1);
    CHECK(touchHook.kinds_[0] == MoodSound::HAPPY);
    CHECK(touchHook.at_[0] == 2000);

    MoodEngine previewPath;
    FixedRng rng2(0);
    LogHook previewHook;
    previewPath.setConfig(soundCfg());
    previewPath.setRng(&rng2);
    previewPath.setSoundHook(&previewHook);
    previewPath.begin(1000, 0);
    previewPath.preview(facepack::MOOD_EXPR_SMILE, 2000);
    previewPath.tick(2000);
    CHECK(previewHook.n_ == 1);
    CHECK(previewHook.kinds_[0] == MoodSound::HAPPY);
    CHECK(previewHook.at_[0] == 2000);
  }

  // ---- 2. The angry emotion starts the growling sound ----
  // (a) the persistent angry mood (idle >= angryAfterMs): the first
  //     tick that displays the angry face fires exactly one growl
  //     (after the deterministic earlier bursts: plays 0..4 are the
  //     smile reaction's burst + repeat, the laugh peek's burst +
  //     repeat and the sleepy peek's burst — each repeats at its own
  //     interval while its face stays);
  {
    MoodEngine e;
    FixedRng rng(0);
    LogHook hook;
    armEngine(e, rng, hook);    // smile reaction at 2000
    run(e, 2000, 12000, 100);   // peeks at 5800 (laugh) and 7400 (sleepy
                                // bored peek); each sounding face repeats
                                // its burst while displayed
    CHECK(hook.n_ == 5);        // smile@2000 +2500, laugh@5800 +6300,
                                // sleepy@7400 (peek ends before a repeat)
    CHECK(hook.kinds_[0] == MoodSound::HAPPY);
    CHECK(hook.kinds_[1] == MoodSound::HAPPY);
    CHECK(hook.kinds_[2] == MoodSound::HAPPY);
    CHECK(hook.kinds_[3] == MoodSound::HAPPY);
    CHECK(hook.kinds_[4] == MoodSound::SLEEPY);
    CHECK(hook.at_[1] == 2500);   // HAPPY repeats at 500 ms
    CHECK(hook.at_[2] == 5800);
    CHECK(hook.at_[3] == 6300);   // laugh peek burst + its repeat
    CHECK(hook.at_[4] == 7400);
    e.tick(12000);              // idle hits 10000 -> angry face displayed
    CHECK(e.phase() == MoodPhase::ANGRY);
    CHECK(e.currentExpression() == facepack::MOOD_EXPR_ANGRY);
    CHECK(hook.n_ == 6);
    CHECK(hook.kinds_[5] == MoodSound::ANGRY);
    CHECK(hook.at_[5] == 12000);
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
    e.tick(12000);              // entry growl at exactly 12000
    CHECK(hook.n_ == 6);
    run(e, 12100, 15600, 100);  // 3.5 s of angry face
    CHECK(hook.n_ == 9);        // repeats at 13000/14000/15000
    CHECK(hook.at_[6] == 13000);
    CHECK(hook.at_[7] == 14000);
    CHECK(hook.at_[8] == 15000);
    CHECK(hook.kinds_[5] == MoodSound::ANGRY);  // the entry growl
    for (uint32_t i = 6; i < hook.n_; i++) {
      CHECK(hook.kinds_[i] == MoodSound::ANGRY);
      CHECK(hook.at_[i] - hook.at_[i - 1] == 1000);
    }
    CHECK(e.currentExpression() == facepack::MOOD_EXPR_ANGRY);
  }

  // ---- 4. Leaving the angry emotion stops further growling ----
  // A touch on the angry face reacts Love (a sounding mood): the
  // pending growl repetitions are cancelled on that very tick, the
  // Love reaction plays its OWN cycle (repeating at Love's 650 ms
  // interval while the face stays), and no further growl ever fires.
  {
    MoodEngine e;
    FixedRng rng(0);  // angry-phase touch -> Love (0 < loveChance 30)
    LogHook hook;
    armEngine(e, rng, hook);
    run(e, 2000, 12000, 100);
    e.tick(12000);              // angry entry growl
    run(e, 12100, 15500, 100);  // repeats at 13000/14000/15000
    CHECK(hook.n_ == 9);
    e.onTouch(15600);           // touch while angry -> Love reaction
    CHECK(e.phase() == MoodPhase::CALM);
    CHECK(e.currentExpression() == facepack::MOOD_EXPR_LOVE);
    e.tick(15600);              // displayed emotion changed
    CHECK(hook.cancels_ >= 1);  // growl cycle cancelled
    CHECK(hook.n_ == 10);       // + Love's own cycle
    CHECK(hook.kinds_[9] == MoodSound::LOVE);
    CHECK(hook.at_[9] == 15600);
    run(e, 15700, 16500, 100);  // reaction end (16400); Love repeats at
                                // 16300 (reaction still displayed) and
                                // is cancelled exactly at its end
    CHECK(hook.n_ == 11);
    CHECK(hook.kinds_[10] == MoodSound::LOVE);
    CHECK(hook.at_[10] == 16300);
    for (uint32_t i = 9; i < hook.n_; i++) {
      CHECK(hook.kinds_[i] != MoodSound::ANGRY);
    }
    CHECK(e.currentExpression() == 0);
  }

  // ---- 5. Switching to a silent emotion stops the angry sound ----
  // While the angry mood is growling, a serial preview of a silent
  // emotion (smirk) replaces the displayed face: cancel on that tick,
  // and nothing plays for the rest of the preview window.
  {
    MoodEngine e;
    FixedRng rng(0);
    LogHook hook;
    armEngine(e, rng, hook);
    run(e, 2000, 12000, 100);
    e.tick(12000);              // angry entry growl, cycle armed
    CHECK(hook.n_ == 6);
    e.preview(4, 12500);        // "smirk" — a silent emotion
    e.tick(12500);
    CHECK(e.currentExpression() == 4);
    CHECK(hook.cancels_ >= 1);
    CHECK(hook.n_ == 6);        // nothing for the silent preview
    run(e, 12600, 16400, 100);  // smirk stays displayed: fully silent
    CHECK(hook.n_ == 6);        // no further growls
  }

  // ---- 6. Re-entering the angry emotion starts a FRESH cycle ----
  // After the cancel above, idle runs out again: the re-entry fires a
  // new growl immediately and the repeat interval restarts from THAT
  // instant (not from the cancelled schedule). The deterministic
  // intermediate plays are the Love preview's own cycle (repeating at
  // Love's 650 ms interval inside its preview window) plus the
  // post-preview sleepy BORED peek's own burst (the first calm window
  // after the preview crosses the boredom threshold).
  {
    MoodEngine e;
    FixedRng rng(0);
    LogHook hook;
    armEngine(e, rng, hook);
    run(e, 2000, 12000, 100);
    e.tick(12000);              // first angry window (growl #6)
    CHECK(hook.n_ == 6);
    e.preview(facepack::MOOD_EXPR_LOVE, 12500);
    e.tick(12500);              // cancelled + Love's own cycle
    CHECK(hook.cancels_ >= 1);
    CHECK(hook.n_ == 7);
    CHECK(hook.kinds_[6] == MoodSound::LOVE);
    run(e, 12600, 16500, 100);  // Love preview window: repeats at its
                                // 650 ms interval (13200/13900/14600/
                                // 15300/16000) until the window ends
    CHECK(hook.n_ == 12);
    e.tick(16500);  // preview ends -> Default -> cancel (peek at 19500)
    CHECK(hook.n_ == 12);       // no play for the silent return
    e.tick(17500);              // idle crosses boredAfterMs -> first
                                // bored peek scheduled at 17900
    e.tick(17900);
    CHECK(hook.n_ == 13);       // sleepy peek's own SLEEPY burst
    CHECK(hook.kinds_[12] == MoodSound::SLEEPY);
    CHECK(hook.at_[12] == 17900);
    e.tick(18500);              // peek ends -> cancel (before a repeat)
    run(e, 18600, 22500, 100);  // a squint bored peek passes (silent)
    CHECK(hook.n_ == 13);
    e.tick(22500);              // idle 10000 -> ANGRY again
    CHECK(e.phase() == MoodPhase::ANGRY);
    CHECK(hook.n_ == 14);       // fresh entry growl NOW
    CHECK(hook.at_[13] == 22500);
    e.tick(23500);              // interval restarted from 22500
    CHECK(hook.n_ == 15);
    CHECK(hook.at_[14] == 23500);
    CHECK(hook.kinds_[13] == MoodSound::ANGRY);
    CHECK(hook.kinds_[14] == MoodSound::ANGRY);
  }

  // ---- 7. No overlapping or stacked sound sequences ----
  // A long mixed run (touches every 12 s cross the anger threshold in
  // between; reactions vary via the LCG). Invariants: every sound is
  // the DISPLAYED emotion's own assigned effect; two plays never
  // share a tick; every mood repeats only a full interval apart (its
  // own moodSoundRepeatMs) or after a cancel (a fresh cycle) — the
  // engine can never run two sound cycles at once.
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
        const MoodSound shown =
            facepack::moodSoundForExpression(e.currentExpression());
        CHECK(shown != MoodSound::NONE);
        CHECK(hook.kinds_[checked] == shown);
        CHECK(checked == 0 || hook.at_[checked] > hook.at_[checked - 1]);
        if (checked > 0) {
          const uint32_t gap = hook.at_[checked] - hook.at_[checked - 1];
          const bool freshCycle = hook.cancels_ > lastCancelCount;
          const uint32_t rep = facepack::moodSoundRepeatMs(
              hook.kinds_[checked], e.config());
          CHECK(gap >= rep || freshCycle);  // controlled repetition only
        }
        lastCancelCount = hook.cancels_;
        checked++;
      }
    }
    CHECK(hook.n_ > 0);        // the run did sound
    CHECK(hook.cancels_ > 0);  // ...and windows ended in cancels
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
    // one, so this second reaction is the laugh, not the smile).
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
    // still restores calm immediately with the Love reaction's own
    // single cycle.
    run(e, 4800, 14000, 100);  // touch clock was reset at 4000
    e.tick(14000);                         // idle hits 10000 here
    CHECK(e.phase() == MoodPhase::ANGRY);  // same threshold as before
    CHECK(hook.n_ == 5);                   // laugh burst + the smile/sleepy
                                           // peek bursts + the ANGRY growl
    CHECK(hook.at_[4] == 14000);
    CHECK(hook.kinds_[4] == MoodSound::ANGRY);
    e.onTouch(14100);
    CHECK(e.phase() == MoodPhase::CALM);
    e.tick(14100);                         // Love reaction's own cycle
    CHECK(hook.n_ == 6);
    CHECK(hook.kinds_[5] == MoodSound::LOVE);
    CHECK(hook.cancels_ >= 1);             // growl cycle cancelled
    // Glue level: the pack still renders reactions and returns to
    // Default; the sound policy holds through facepack::* too. The
    // reaction here is expired by the single tick below before the
    // sound cycle ever observes the smile, so the glue stays silent.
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
    CHECK(glueHook.n_ == 0);                    // silent (expired first)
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

  // ---- 9. Cancellation when changing moods; every mood is ----
  // ---- continuous (0.7.2): repeats at its own interval while  ----
  // ---- its face stays, stops the tick the face changes        ----
  // Sounding -> sounding -> silent switches: each change cancels the
  // previous mood's cycle on the very tick and starts the new mood's
  // own cycle. The wow cycle repeats every 760 ms while the stars face
  // stays displayed (3300/4100/4900/5700 on the 100 ms grid), and the
  // sleepy/surprised switches cancel it exactly on their entry ticks.
  {
    MoodEngine e;
    FixedRng rng(0);
    LogHook hook;
    e.setConfig(soundCfg());
    e.setRng(&rng);
    e.setSoundHook(&hook);
    e.begin(1000, 0);
    e.preview(facepack::MOOD_EXPR_ANGRY, 2000);
    e.tick(2000);               // angry growl cycle armed
    CHECK(hook.n_ == 1);
    CHECK(hook.kinds_[0] == MoodSound::ANGRY);
    e.preview(facepack::MOOD_EXPR_STARS, 2500);   // the wow face
    e.tick(2500);
    CHECK(hook.cancels_ >= 1);  // angry cycle cancelled immediately
    CHECK(hook.n_ == 2);
    CHECK(hook.kinds_[1] == MoodSound::WOW);
    CHECK(hook.at_[1] == 2500);
    run(e, 2600, 6400, 100);    // stars displayed for ~4 s: the wow
                                // swell repeats at 760 ms intervals
    CHECK(hook.n_ == 6);        // repeats at 3300/4100/4900/5700
    for (uint32_t i = 1; i < hook.n_; i++) {
      CHECK(hook.kinds_[i] == MoodSound::WOW);
    }
    e.preview(facepack::MOOD_EXPR_SLEEPY, 7000);
    e.tick(7000);
    CHECK(hook.n_ == 7);
    CHECK(hook.kinds_[6] == MoodSound::SLEEPY);
    CHECK(hook.at_[6] == 7000);
    e.preview(facepack::MOOD_EXPR_SNEEZE, 7500);
    e.tick(7500);
    CHECK(hook.n_ == 8);
    CHECK(hook.kinds_[7] == MoodSound::SURPRISED);
    CHECK(hook.at_[7] == 7500);
    e.returnToDefault(8000);
    e.tick(8000);
    CHECK(hook.cancels_ == 4);  // every change cancelled its predecessor
    run(e, 8100, 10900, 100);   // Default face: fully silent
    CHECK(hook.n_ == 8);
    CHECK(e.currentExpression() == 0);
  }

  // ---- 10. Silent moods produce NO sound (exhaustive sweep) ----
  // Every one of the 18 silent expressions is displayed for a full
  // preview window: not one play, not one cancel, ever.
  {
    static const uint8_t kSilent[] = {0, 4, 7, 9, 10, 11, 12, 13, 15,
                                      16, 17, 18, 19, 20, 21, 22, 23, 24};
    const uint8_t silentCount = sizeof(kSilent) / sizeof(kSilent[0]);
    CHECK(silentCount == 18);  // 25 approved - 7 assigned
    for (uint8_t s = 0; s < silentCount; s++) {
      MoodEngine e;
      FixedRng rng(0);
      LogHook hook;
      e.setConfig(soundCfg());
      e.setRng(&rng);
      e.setSoundHook(&hook);
      e.begin(1000, 0);
      CHECK(facepack::moodSoundForExpression(kSilent[s]) ==
            MoodSound::NONE);
      e.preview(kSilent[s], 2000);
      e.tick(2000);
      e.tick(2100);
      CHECK(hook.n_ == 0);
      CHECK(hook.cancels_ == 0);
    }
  }

  // ---- 11. Continuous-sound invariants (Fix 6) ----
  // Every assigned mood REPEATS its own phrase while displayed: the
  // repeat interval is inside the shared clamp band and STRICTLY
  // LONGER than its own burst (the seamless-loop invariant — the
  // sequencer restarts a repetition only after the previous burst and
  // its breath finished), and every pattern stays in the LOW Ghar
  // Ghar band (<= 140 Hz — higher notes read as beeps on the passive
  // buzzer) with bounded note counts, windows and duty levels.
  {
    const MoodConfig cfg = soundCfg();
    static const MoodSound kAssigned[] = {
        MoodSound::HAPPY, MoodSound::LOVE,    MoodSound::ANGRY,
        MoodSound::WOW,   MoodSound::SURPRISED, MoodSound::SLEEPY,
        MoodSound::DIZZY};
    const uint8_t assignedCount =
        sizeof(kAssigned) / sizeof(kAssigned[0]);
    CHECK(assignedCount == 7);  // 6 expression-assigned + the dizzy state
    for (uint8_t k = 0; k < assignedCount; k++) {
      const MoodSound s = kAssigned[k];
      uint8_t n = 0;
      const facepack::MoodNote* notes = facepack::moodSoundTune(s, &n);
      CHECK(notes != nullptr);
      CHECK(n >= 1 && n <= facepack::MOOD_SOUND_MAX_NOTES);
      uint32_t total = 0;
      uint16_t maxHz = 0;
      for (uint8_t j = 0; j < n; j++) {
        CHECK(notes[j].hz == 0 || notes[j].hz <= 140);  // NO beeps
        CHECK(notes[j].ms >= 20);
        CHECK(notes[j].level >= 1 && notes[j].level <= 100);
        if (notes[j].hz > maxHz) maxHz = notes[j].hz;
        total += notes[j].ms;
      }
      CHECK(maxHz >= 60);  // still a growl, not near-silence
      CHECK(total <= facepack::MOOD_SOUND_MAX_MS);
      const uint32_t rep = facepack::moodSoundRepeatMs(s, cfg);
      CHECK(rep >= facepack::MOOD_SOUND_REPEAT_FLOOR_MS);
      CHECK(rep <= facepack::MOOD_SOUND_REPEAT_CEILING_MS);
      CHECK(rep > total);  // a breath always separates the repetitions
    }
    // The DIZZY sound is state-driven: the dizzy FACE ("glitch") is
    // NOT in the expression->sound table (it stays silent whenever it
    // is shown as an ordinary touch reaction / peek face).
    CHECK(facepack::moodSoundForExpression(facepack::MOOD_EXPR_DIZZY_FACE) ==
          MoodSound::NONE);
  }
}
