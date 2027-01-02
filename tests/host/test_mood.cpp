// ============================================================
// test_mood.cpp — Era Pet Mood System (0.6.1)
//
// Owner-required behaviors, all pure/host-testable:
//   1. Default (resting) face remains stable without interaction
//   2. ONE touch triggers exactly ONE temporary reaction (the 0.6.0
//      greeting chain / follow-up beat is REMOVED)
//   3. Reaction completion ALWAYS returns to Default
//   4. Repeated touches produce different reactions, no consecutive
//      duplication
//   5. Inactivity (~30 s default; accelerated here) triggers ONE brief
//      bored peek; further bored peeks stay RARE
//   6. Long inactivity triggers the angry mood (controlled: no peeks)
//   7. Touch during the angry mood reacts happy/Love and restores calm
//   8. Autonomous expressions always return to the resting face
//   9. A user touch interrupts autonomous behavior immediately (and
//      autonomy can never interrupt a touch reaction)
//  10. No infinite animation loop / no stuck expression (watchdog +
//      fuzz): every non-resting streak is time-bounded
//  11. Emotion-driven sound policy (0.7.0): touch never sounds, the
//      angry face growls and repeats at the controlled interval, idle
//      stays silent
//  12. Headless/pack-off glue is inert (no renderer exists to fall
//      back to — 0.6.3 removed the original Era face engine entirely)
//  13. HOME face carries NO expression-name overlay (BUG 1): the draw
//      output is pixel-identical to the raw animation frame
// plus: MoodConfig normalization, the emotion-sound assignment table
// (only the angry face sounds — 0.7.0),
// display-name mapping (names live in the wire vocabulary lists
// only — 0.6.4 removed the on-device Faces selector app; names are
// never drawn over the HOME face).
// ============================================================
#include <string.h>

#include "facepack/dasai_mochi.h"
#include "facepack/mood_engine.h"
#include "hal/input_hal.h"

#include "test_main.h"

using facepack::DASAI_EXPRESSION_COUNT;
using facepack::MoodConfig;
using facepack::MoodEngine;
using facepack::MoodPhase;
using facepack::MoodSound;
using facepack::MoodTransient;

namespace {

// Deterministic RNG: always the same value (0 picks the first pool
// entry / minimum windows; 99 rolls above the love chance).
class FixedRng : public facepack::MoodRng {
 public:
  explicit FixedRng(uint32_t v) : v_(v) {}
  uint32_t next() override { return v_; }

 private:
  uint32_t v_;
};

// Deterministic pseudo-random source (fixed-seed LCG, full 32-bit
// range). Pure tests need determinism, not hand-scripted values: an
// LCG spreads picks/windows so the scheduler's own draws cannot
// collapse the visible variety (a scripted small cycle can).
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

// Records every mood-sound request (bounded) and every cancel.
class RecordHook : public facepack::MoodSoundHook {
 public:
  void play(MoodSound s, uint32_t now) override {
    (void)now;
    if (count_ < 256) sounds_[count_] = s;
    count_++;
  }
  void cancel(uint32_t now) override {
    (void)now;
    cancels_++;
  }
  uint32_t count_ = 0;
  MoodSound sounds_[256];
  uint32_t cancels_ = 0;
};

// Accelerated but behavior-faithful timing set (normalization keeps
// floors/ceilings; ratios match the firmware defaults).
MoodConfig fastCfg() {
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
  return c;
}

void run(MoodEngine& e, uint32_t from, uint32_t to, uint32_t step) {
  for (uint32_t t = from; t < to; t += step) e.tick(t);
}

bool inBoredPool(uint8_t e) { return e == 8 || e == 9 || e == 10; }

// Independent frame oracle: decodes frames 0..`frame` of `clip` into
// a scratch buffer (frames are XOR deltas against the zeroed buffer,
// so the sequential decode is required for frame > 0) and paints it.
// This lets tests prove facepack::draw() paints EXACTLY the animation
// frame — nothing else, no caption band, no overlay text.
bool expectedFramePixels(const facepack::DasaiClip& clip, uint16_t frame,
                         Adafruit_GFX& target) {
  static uint8_t raw[facepack::DASAI_FRAME_BUFFER_BYTES];
  memset(raw, 0, sizeof(raw));
  for (uint16_t f = 0; f <= frame && f < clip.frames; f++) {
    if (!facepack::DasaiPlayer::applyFrame(clip, f, raw)) return false;
  }
  target.fillScreen(0);
  target.drawBitmap(0, 0, raw, 128, 64, 1);
  return true;
}

}  // namespace

// ============================================================

void run_mood_tests() {
  // ---- 0. defaults + normalization ----
  {
    MoodConfig d;
    CHECK(d.boredAfterMs == 30000);
    CHECK(d.angryAfterMs == 120000);
    CHECK(d.reactionMs == 2000);
    CHECK(d.showMinMs == 2000 && d.showMaxMs == 4000);
    CHECK(d.autoMinMs == 30000 && d.autoMaxMs == 55000);
    CHECK(d.boredFirstMinMs == 2000 && d.boredFirstMaxMs == 8000);
    CHECK(d.boredMinMs == 40000 && d.boredMaxMs == 80000);
    CHECK(d.loveChancePercent == 30);
    CHECK(d.soundOnAngryEntry == true);
    CHECK(d.angrySoundRepeatMs == 1800);  // 0.7.0 growl repeat interval

    MoodConfig weird;
    weird.autoMinMs = 9000;
    weird.autoMaxMs = 2000;  // swapped by normalization
    weird.boredMinMs = 900;
    weird.boredMaxMs = 100;
    weird.boredFirstMinMs = 900;
    weird.boredFirstMaxMs = 100;
    weird.showMinMs = 900;
    weird.showMaxMs = 300;
    weird.angryAfterMs = 2000;   // must stay above boredAfterMs
    weird.boredAfterMs = 5000;   // (strictly later)
    weird.loveChancePercent = 200;
    weird.angrySoundRepeatMs = 5;   // cooldown floor
    const MoodConfig n = MoodConfig::normalized(weird);
    CHECK(n.autoMinMs == 2000 && n.autoMaxMs == 9000);
    CHECK(n.boredMinMs == 100 && n.boredMaxMs == 900);
    CHECK(n.boredFirstMinMs == 100 && n.boredFirstMaxMs == 900);
    CHECK(n.showMinMs == 500 && n.showMaxMs == 900);  // floor applied
    CHECK(n.angryAfterMs > n.boredAfterMs);
    CHECK(n.loveChancePercent == 100);
    CHECK(n.angrySoundRepeatMs == 400);  // buzzer-cooldown floor applied

    MoodConfig huge;
    huge.angrySoundRepeatMs = 99999;  // clamped ceiling
    CHECK(MoodConfig::normalized(huge).angrySoundRepeatMs == 10000);
  }

  // ---- 1. Default face remains stable without interaction ----
  {
    MoodEngine e;
    MoodConfig c = fastCfg();
    c.boredAfterMs = 100000;  // calm-phase autonomy only in this check
    c.angryAfterMs = 120000;  // (boredom/anger have dedicated checks)
    e.setConfig(c);
    FixedRng rng(0);  // peeks fire at the minimum interval (worst case)
    e.setRng(&rng);
    e.begin(1000, 0);  // factory resting = "default" (index 0)

    CHECK(e.currentExpression() == 0);
    uint32_t firstPeekStart = 0;
    uint32_t transientCount = 0;
    uint32_t maxTransientMs = 0;
    uint32_t transStart = 0;
    uint32_t transEndedAt = 0;
    uint32_t minIdleGap = 0xFFFFFFFF;
    uint8_t prevExpr = 255;
    for (uint32_t t = 1000; t < 1000 + 60000; t += 50) {
      e.tick(t);
      const uint8_t expr = e.currentExpression();
      if (!e.idle()) {
        if (prevExpr != expr) {  // transient just started
          if (firstPeekStart == 0) firstPeekStart = t;
          if (transEndedAt != 0 && t > transEndedAt) {
            const uint32_t gap = t - transEndedAt;
            if (gap < minIdleGap) minIdleGap = gap;
          }
          transStart = t;
          transientCount++;
        }
      } else if (transStart != 0) {
        const uint32_t dur = t - transStart;
        if (dur > maxTransientMs) maxTransientMs = dur;
        transStart = 0;
        transEndedAt = t;
        CHECK(expr == 0);  // always returns to the Default face
      }
      prevExpr = expr;
      if (e.idle()) CHECK(expr == 0);  // idle is ALWAYS the Default face
      else CHECK(expr != 0);           // peeks never use the resting face
    }
    CHECK(transientCount >= 5);   // autonomous peeks do happen
    CHECK(firstPeekStart >= 1000 + 3000);  // but only after autoMinMs
    CHECK(maxTransientMs <= 900 + 50);     // every peek time-bounded (2-4s spec)
    // No continuous cycling: peeks are separated by the full randomized
    // calm interval on the resting Default face.
    CHECK(minIdleGap >= 3000 - 100);
  }

  // ---- 2. ONE touch = exactly ONE temporary reaction ----
  {
    // rng 0 -> reaction pool pick = index 1 ("smile"); boredom/anger
    // thresholds are pushed out so this touch lands in the CALM phase
    // (the bored/angry touch path has its own dedicated checks).
    MoodEngine e1;
    MoodConfig c1 = fastCfg();
    c1.boredAfterMs = 100000;
    c1.angryAfterMs = 120000;
    e1.setConfig(c1);
    FixedRng r1(0);
    e1.setRng(&r1);
    e1.begin(1000, 0);
    e1.tick(3900);  // calm idle, BEFORE the first scheduled peek (4000)
    e1.onTouch(3900);
    CHECK(e1.transient() == MoodTransient::TOUCH_REACT);
    CHECK(e1.currentExpression() == 1);  // Smile
    CHECK(e1.phase() == MoodPhase::CALM);
    CHECK(e1.inactivityMs(3900) == 0);  // timer reset by the touch
    // The reaction ENDS at reactionMs and the resting face returns —
    // with NO chained second beat (0.6.0's follow-up is removed).
    e1.tick(4699);
    CHECK(e1.transient() == MoodTransient::TOUCH_REACT);  // still playing
    e1.tick(4700);
    CHECK(e1.idle());                     // reaction finished
    CHECK(e1.currentExpression() == 0);   // Default restored
    // Watch the next 10 s: any expression change in this window must
    // be an AUTONOMOUS peek only — a TOUCH_REACT here would mean the
    // touch chained a second beat (removed in 0.6.1). Every transient
    // still ends on Default.
    bool chainSeen = false;
    bool peekSeen = false;
    for (uint32_t t = 4750; t < 14750; t += 50) {
      e1.tick(t);
      if (!e1.idle()) {
        if (e1.transient() != MoodTransient::AUTO_PEEK) chainSeen = true;
        else peekSeen = true;
      } else if (e1.phase() == MoodPhase::CALM) {
        CHECK(e1.currentExpression() == 0);  // idle+calm is ALWAYS Default
      } else {
        CHECK(e1.currentExpression() == 6);  // angry resting face, legal
      }
    }
    CHECK(!chainSeen);  // one touch = one reaction (no follow-up beat)
    CHECK(peekSeen);    // ...while calm autonomy continues normally
  }

  // ---- 3. Reaction completion ALWAYS returns to Default ----
  {
    // Every touch ends on the resting face within reactionMs (+ tick
    // slack), no matter which expression the RNG picked. fuzz across
    // LCG values; assert after every reaction window.
    MoodEngine e;
    e.setConfig(fastCfg());
    LcgRng rng(20261229u);
    e.setRng(&rng);
    e.begin(1000, 0);
    for (int i = 0; i < 40; i++) {
      const uint32_t t = 1000 + (uint32_t)i * 2000;
      e.tick(t);
      e.onTouch(t + 10);
      CHECK(!e.idle());                        // reaction started
      CHECK(e.transient() == MoodTransient::TOUCH_REACT);
      e.tick(t + 10 + 800 + 50);               // past the reaction window
      CHECK(e.idle());                         // ALWAYS ends
      CHECK(e.currentExpression() == 0);       // ALWAYS Default
    }
  }

  // ---- 4. Repeated touches: different reactions, no consecutive dup ----
  {
    MoodEngine e;
    e.setConfig(fastCfg());
    LcgRng rng(7);
    e.setRng(&rng);
    e.begin(1000, 0);
    uint8_t prev = 255;
    uint8_t seen[25] = {0};
    uint32_t distinct = 0;
    for (int i = 0; i < 60; i++) {
      e.tick(1000 + (uint32_t)i * 1500);
      e.onTouch(1000 + (uint32_t)i * 1500 + 50);
      const uint8_t cur = e.currentExpression();
      CHECK(cur != prev);   // never the same expression twice in a row
      CHECK(cur != 0);      // never the resting face as a reaction
      seen[cur] = 1;
      prev = cur;
      e.tick(1000 + (uint32_t)i * 1500 + 900);  // reaction ends -> Default
      CHECK(e.currentExpression() == 0);
    }
    for (uint8_t i = 0; i < 25; i++) distinct += seen[i];
    CHECK(distinct >= 6);  // real variety across the reaction pool
  }

  // ---- 5. Inactivity triggers ONE brief bored peek (then rare) ----
  // One MONOTONIC timeline (firmware time never goes backwards): walk
  // the engine once and record the boredom crossing, the first bored
  // peek window and the rare repeat cadence.
  {
    MoodEngine e;
    MoodConfig c = fastCfg();
    c.angryAfterMs = 100000;  // keep anger out of this window
    e.setConfig(c);
    FixedRng rng(0);  // windows at their minimum (worst case)
    e.setRng(&rng);
    e.begin(1000, 0);
    uint32_t boredAt = 0;
    uint32_t firstPeekAt = 0;
    uint32_t firstPeekEnd = 0;
    uint32_t secondPeekAt = 0;
    for (uint32_t t = 1000; t < 19000; t += 50) {
      e.tick(t);
      if (boredAt == 0 && e.phase() == MoodPhase::BORED) boredAt = t;
      if (boredAt != 0 && firstPeekAt == 0 && !e.idle()) {
        firstPeekAt = t;
        CHECK(e.transient() == MoodTransient::AUTO_PEEK);
        CHECK(inBoredPool(e.currentExpression()));
      }
      if (firstPeekAt != 0 && firstPeekEnd == 0 && e.idle()) {
        firstPeekEnd = t;
        CHECK(e.currentExpression() == 0);  // peek ended -> Default
      }
      if (firstPeekEnd != 0 && secondPeekAt == 0 && !e.idle()) {
        secondPeekAt = t;
        CHECK(inBoredPool(e.currentExpression()));
      }
    }
    CHECK(boredAt != 0 && boredAt <= 6050);  // ~30 s threshold (accel.)
    CHECK(firstPeekAt != 0);
    // First bored peek lands inside boredFirstMin..Max after the
    // threshold (400..800 ms here), NOT immediately and not late.
    CHECK(firstPeekAt >= boredAt + 400 - 50);
    CHECK(firstPeekAt <= boredAt + 800 + 50);
    CHECK(firstPeekEnd != 0 && firstPeekEnd > firstPeekAt);
    CHECK(secondPeekAt != 0);
    // The SECOND bored peek waits the RARE repeat window
    // (boredMin..Max = 3000..4000 here) — no peek machine.
    CHECK(secondPeekAt >= firstPeekEnd + 3000 - 50);
  }

  // ---- 6. Long inactivity triggers the angry mood ----
  {
    MoodEngine e;
    e.setConfig(fastCfg());
    FixedRng rng(0);
    e.setRng(&rng);
    e.begin(1000, 0);
    run(e, 1000, 10950, 100);
    CHECK(e.phase() != MoodPhase::ANGRY);
    e.tick(11000);  // crosses angryAfterMs (10000 of idle)
    CHECK(e.phase() == MoodPhase::ANGRY);
    CHECK(e.currentExpression() == 6);  // the approved "angry" face
    CHECK(e.idle());
    // The mood holds (no peeks, no sliding back) until a touch.
    for (uint32_t t = 11000; t < 70000; t += 250) {
      e.tick(t);
      CHECK(e.phase() == MoodPhase::ANGRY);
      CHECK(e.idle());
      CHECK(e.currentExpression() == 6);
    }
  }

  // ---- 7. Touch during the angry mood: happy/Love + restore ----
  {
    MoodEngine e;
    e.setConfig(fastCfg());
    FixedRng rng(0);  // below love chance -> Love
    e.setRng(&rng);
    e.begin(1000, 0);
    run(e, 1000, 11001, 100);  // ticks through the angry threshold
    CHECK(e.phase() == MoodPhase::ANGRY);
    e.onTouch(11000);
    CHECK(e.phase() == MoodPhase::CALM);           // mood restored at once
    CHECK(e.transient() == MoodTransient::TOUCH_REACT);
    const uint8_t rx = e.currentExpression();
    CHECK(rx == 1 || rx == 3);                     // happy / Love reaction
    CHECK(e.touchReactionActive(11000));
    e.tick(11850);
    CHECK(e.idle());                               // exactly ONE reaction
    CHECK(e.phase() == MoodPhase::CALM);
    CHECK(e.currentExpression() == 0);             // normal Default face
    // ...and the mood stays calm for a while (touch reset the clock).
    run(e, 11900, 15900, 200);  // stops before boredom (5000 ms) kicks in
    CHECK(e.phase() == MoodPhase::CALM);
    // rng 99 -> above the love chance -> Smile ("happy")
    MoodEngine e2;
    e2.setConfig(fastCfg());
    FixedRng r2(99);
    e2.setRng(&r2);
    e2.begin(1000, 0);
    run(e2, 1000, 11001, 100);
    e2.onTouch(11000);
    CHECK(e2.currentExpression() == 1);  // Smile
  }

  // ---- 8. Autonomous expressions return to Default ----
  {
    MoodEngine e;
    MoodConfig c = fastCfg();
    c.angryAfterMs = 100000;  // calm/bored autonomy only in this check
    e.setConfig(c);
    LcgRng rng(99);
    e.setRng(&rng);
    e.begin(1000, 0);
    bool peekSeen = false;
    for (uint32_t t = 1000; t < 60000; t += 50) {
      e.tick(t);
      if (e.transient() == MoodTransient::AUTO_PEEK) {
        peekSeen = true;
        CHECK(e.currentExpression() != 0);
      }
      if (e.idle()) CHECK(e.currentExpression() == 0);
    }
    CHECK(peekSeen);
  }

  // ---- 9. Touch interrupts autonomy; autonomy never interrupts ----
  {
    MoodEngine e;
    e.setConfig(fastCfg());
    FixedRng rng(0);  // peek at exactly begin + autoMinMs = 4000
    e.setRng(&rng);
    e.begin(1000, 0);
    e.tick(4000);
    CHECK(e.transient() == MoodTransient::AUTO_PEEK);
    const uint8_t peekExpr = e.currentExpression();
    CHECK(peekExpr != 0);
    e.tick(4300);  // peek still playing (ends at 4900)
    CHECK(!e.idle());
    e.onTouch(4350);  // mid-peek touch: highest priority
    CHECK(e.transient() == MoodTransient::TOUCH_REACT);
    CHECK(e.currentExpression() != peekExpr);  // replaced immediately
    CHECK(e.inactivityMs(4350) == 0);
    e.tick(4350 + 850);
    CHECK(e.idle());  // ONE reaction, then Default (no chain)
    CHECK(e.currentExpression() == 0);

    // Converse: while a touch reaction plays, no autonomous peek may
    // start (nextPeekAt is pushed beyond the reaction; and the single-
    // transient rule forbids stacking).
    MoodEngine e2;
    e2.setConfig(fastCfg());
    FixedRng r2(0);
    e2.setRng(&r2);
    e2.begin(1000, 0);
    e2.onTouch(2000);  // reaction until 2800
    for (uint32_t t = 2000; t < 2850; t += 50) {
      e2.tick(t);
      if (!e2.idle()) {
        CHECK(e2.transient() == MoodTransient::TOUCH_REACT);
      } else {
        CHECK(e2.currentExpression() == 0);
      }
    }
  }

  // ---- 10. No stuck expression / no infinite restart (watchdog) ----
  {
    MoodEngine e;
    e.setConfig(fastCfg());
    LcgRng rng(1234);
    e.setRng(&rng);
    e.begin(1000, 0);
    // Measure PER SEGMENT: each transient (touch reaction or peek) is
    // individually time-bounded; the angry mood is the ONLY legal
    // long-lived non-resting state and it is stable (expr 6, idle).
    const uint32_t segBound = 900 + facepack::MOOD_TRANSIENT_SLACK_MS;
    uint32_t segStart = 0;
    MoodTransient segKind = MoodTransient::NONE;
    uint8_t segExpr = 0;
    uint32_t segments = 0;
    for (uint32_t t = 1000; t < 1000 + 600000; t += 100) {  // 10 minutes
      if (t % 7000 == 0) e.onTouch(t);  // occasional user touches
      e.tick(t);
      const bool inTrans = !e.idle();
      const uint8_t expr = e.currentExpression();
      if (inTrans) {
        if (segStart == 0 || e.transient() != segKind || expr != segExpr) {
          if (segStart != 0) {
            CHECK(t - segStart <= segBound);  // every segment ends itself
            segments++;
          }
          segStart = t;
          segKind = e.transient();
          segExpr = expr;
        }
      } else if (segStart != 0) {
        CHECK(t - segStart <= segBound);  // ...and returns to the face
        segments++;
        segStart = 0;
      } else if (e.phase() == MoodPhase::ANGRY) {
        CHECK(expr == 6);  // angry mood: stable, controlled, no peeks
      }
      CHECK(e.currentExpression() <= 24);  // always a valid expression
    }
    CHECK(segments > 100);  // the sim really exercised the state machine
    // Settle past the last transient (the loop may end mid-peek); with
    // no further touches the engine MUST come to rest (angry is a
    // legal resting state; 11 s of idle crosses this cfg's anger).
    for (uint32_t t = 600100; t < 606000; t += 100) e.tick(t);
    CHECK(e.idle());
  }

  // ---- 11. Emotion-driven sound policy (0.7.1, continuous 0.7.2): ----
  // ---- sound follows the displayed emotion, every assigned mood   ----
  // ---- repeats at its own controlled interval, silent idle        ----
  {
    MoodEngine e;
    MoodConfig c = fastCfg();
    c.angryAfterMs = 25000;  // touches every 30 s let anger kick in
    c.angrySoundRepeatMs = 1500;
    e.setConfig(c);
    LcgRng rng(555);
    e.setRng(&rng);
    RecordHook hook;
    e.setSoundHook(&hook);
    e.begin(1000, 0);
    uint32_t checked = 0;   // plays verified so far (<= 1 per tick)
    uint32_t lastPlayAt = 0;
    uint32_t lastCancelCount = 0;
    for (uint32_t t = 1000; t < 1000 + 91000; t += 100) {
      if (t % 30000 == 0) e.onTouch(t);  // reactions show their own emotion
      e.tick(t);
      // Any sound this tick is the DISPLAYED emotion's own assigned
      // effect, never a sound for a silent face, and repetition only
      // happens a full moodSoundRepeatMs interval apart — every mood
      // (0.7.2 Fix 6) continues its own phrase while its face stays
      // displayed, and can only sound sooner after the engine
      // cancelled (the emotion changed away and back).
      while (checked < hook.count_ && checked < 256) {
        const MoodSound shown =
            facepack::moodSoundForExpression(e.currentExpression());
        CHECK(shown != MoodSound::NONE);
        CHECK(hook.sounds_[checked] == shown);
        CHECK(checked == 0 || t - lastPlayAt >= 100);
        if (checked > 0) {
          const uint32_t gap = t - lastPlayAt;
          const bool freshCycle = hook.cancels_ > lastCancelCount;
          const uint32_t rep = facepack::moodSoundRepeatMs(
              hook.sounds_[checked], c);
          CHECK(gap >= rep || freshCycle);  // controlled repetition only
        }
        lastPlayAt = t;
        lastCancelCount = hook.cancels_;
        checked++;
      }
    }
    CHECK(hook.count_ > 0);  // the run did exercise angry growls
    CHECK(hook.cancels_ > 0);  // ...and every window was cancelled
    // Every effect is short, finite, audible-range and pause-capable.
    for (uint32_t i = 0; i < hook.count_ && i < 256; i++) {
      uint8_t n = 0;
      const facepack::MoodNote* notes = facepack::moodSoundTune(hook.sounds_[i], &n);
      CHECK(notes != nullptr);
      CHECK(n >= 1 && n <= facepack::MOOD_SOUND_MAX_NOTES);
      uint32_t total = 0;
      for (uint8_t j = 0; j < n; j++) {
        CHECK(notes[j].hz == 0 || (notes[j].hz >= 50 && notes[j].hz <= 4000));
        CHECK(notes[j].ms >= 20);
        CHECK(notes[j].level >= 1 && notes[j].level <= 100);
        total += notes[j].ms;
      }
      CHECK(total <= facepack::MOOD_SOUND_MAX_MS);
    }
    // Long run with no touches at all: idle must stay fully silent
    // (soundOnAngryEntry=false leaves even the angry mood silent and
    // mutes every assigned mood effect with it — the master gate).
    MoodEngine e2;
    MoodConfig c2 = fastCfg();
    c2.soundOnAngryEntry = false;
    e2.setConfig(c2);
    FixedRng rng2(0);
    e2.setRng(&rng2);
    RecordHook hook2;
    e2.setSoundHook(&hook2);
    e2.begin(1000, 0);
    run(e2, 1000, 120000, 200);  // 2 minutes untouched
    CHECK(hook2.count_ == 0);    // idle never sounds
    CHECK(hook2.cancels_ == 0);
    CHECK(e2.phase() == MoodPhase::ANGRY);
  }

  // ---- 12. Pack-off regression: the glue is inert (headless) ----
  // 0.6.3: configure(false) is only reachable without a 128x64 panel
  // (headless sim). Nothing paints and there is NO fallback renderer —
  // the original Era face engine no longer exists to hand the screen
  // back to.
  {
    facepack::setMoodRng(nullptr);
    facepack::setMoodSoundHook(nullptr);
    facepack::setMoodConfig(fastCfg());
    facepack::configure(false, 0, 0);
    CHECK(!facepack::active());
    CHECK(facepack::currentExpression() == DASAI_EXPRESSION_COUNT);
    facepack::onTouch(5000);  // must be a no-op (no crash, no state)
    CHECK(!facepack::active());
    facepack::tick(5100);
    CHECK(!facepack::active());
    Adafruit_GFX gfx(128, 64);
    gfx.fillScreen(0);
    facepack::draw(gfx);
    CHECK(gfx.pixelCount() == 0);  // nothing painted when disabled

    // Glue happy path: fresh enable starts on the resting selection.
    FixedRng rng(0);
    facepack::setMoodRng(&rng);
    facepack::configure(true, 0, 1000);
    CHECK(facepack::active());
    CHECK(facepack::expressionIndex() == 0);   // resting selection kept
    CHECK(facepack::currentExpression() == 0); // Default face on open
    CHECK(facepack::moodPhase() == MoodPhase::CALM);
    facepack::tick(3200);
    CHECK(facepack::currentExpression() == 0);
    facepack::onTouch(5000);
    CHECK(facepack::currentExpression() == 1);  // Smile (rng 0, calm)
    CHECK(facepack::moodTransient() == MoodTransient::TOUCH_REACT);
    facepack::tick(5850);  // reaction window (800 ms) ends
    CHECK(facepack::moodTransient() == MoodTransient::NONE);
    CHECK(facepack::currentExpression() == 0);  // Default again
    // Long inactivity -> angry face through the glue too.
    facepack::setMoodConfig([] {
      MoodConfig c = fastCfg();
      c.angryAfterMs = 10000;
      c.boredAfterMs = 5000;
      return c;
    }());
    // touch clock was reset at 5000; run past angryAfterMs
    for (uint32_t t = 5950; t < 15600; t += 100) facepack::tick(t);
    CHECK(facepack::moodPhase() == MoodPhase::ANGRY);
    CHECK(facepack::currentExpression() == 6);
    // cleanup: restore defaults for later suites
    facepack::configure(false, 0, 0);
    facepack::setMoodRng(nullptr);
    facepack::setMoodSoundHook(nullptr);
    facepack::setMoodConfig(MoodConfig());
    CHECK(!facepack::active());
  }

  // ---- 13. BUG 1: the HOME face carries NO expression-name overlay ----
  // facepack::draw() must be pixel-identical to the raw animation
  // frame (the artwork owns the full 128x64 area). This is checked at
  // rest AND right after a touch (where 0.6.0 painted the caption
  // band over rows 45..63 for 2 s).
  {
    FixedRng rng(0);
    facepack::setMoodRng(&rng);
    facepack::setMoodConfig(fastCfg());
    facepack::configure(true, 0, 1000);
    facepack::tick(1000);  // Default frame 0 on the player

    Adafruit_GFX home(128, 64);
    home.fillScreen(0);
    facepack::draw(home);
    Adafruit_GFX oracle(128, 64);
    CHECK(expectedFramePixels(facepack::DASAI_CLIPS[0], 0, oracle));
    CHECK(home.pixelCount() == oracle.pixelCount());
    for (int16_t y = 0; y < 64; y += 8) {
      CHECK(home.pixelCountIn(0, y, 128, 8) ==
            oracle.pixelCountIn(0, y, 128, 8));
    }

    // Touch -> reaction -> immediately draw: still PURE animation.
    facepack::onTouch(2000);
    CHECK(facepack::currentExpression() != 0);
    facepack::tick(2000);
    home.fillScreen(0);
    facepack::draw(home);
    const uint8_t shown = facepack::currentExpression();
    CHECK(expectedFramePixels(facepack::DASAI_CLIPS[shown], 0, oracle));
    CHECK(home.pixelCount() == oracle.pixelCount());
    // The former caption-band region is untouched artwork only.
    CHECK(home.pixelCountIn(0, 45, 128, 19) ==
          oracle.pixelCountIn(0, 45, 128, 19));

    // Autonomous peek -> draw: still pure (0.6.0 armed the band here).
    // With rng 0 the reaction ends at 2850 and the first calm peek is
    // scheduled +3000 -> it fires exactly at tick 5850, restarting the
    // player on the peek expression (frame 0).
    facepack::tick(2850);  // reaction ends -> Default (player restart)
    facepack::tick(5850);  // calm autonomy peek due (autoMinMs = 3000)
    const uint8_t pk = facepack::currentExpression();
    CHECK(pk != 0);  // a peek is a non-resting expression
    home.fillScreen(0);
    facepack::draw(home);
    CHECK(expectedFramePixels(facepack::DASAI_CLIPS[pk], 0, oracle));
    CHECK(home.pixelCount() == oracle.pixelCount());

    // Mid-playback frame (the player advanced one window): the drawn
    // pixels must STILL equal one of the clip's own frames — any
    // overlay text would break this for every frame of the clip.
    facepack::tick(5950);  // 100 ms frame window elapsed -> frame 1
    home.fillScreen(0);
    facepack::draw(home);
    bool matchesSomeFrame = false;
    for (uint16_t f = 0; f < facepack::DASAI_CLIPS[pk].frames;
         f++) {
      if (expectedFramePixels(facepack::DASAI_CLIPS[pk], f, oracle) &&
          oracle.pixelCount() == home.pixelCount() &&
          oracle.pixelCountIn(0, 45, 128, 19) ==
              home.pixelCountIn(0, 45, 128, 19)) {
        matchesSomeFrame = true;
        break;
      }
    }
    CHECK(matchesSomeFrame);

    // 0.6.2: the caption-band helper is DELETED entirely (compile-time
    // proof: facepack::drawNameBand no longer exists). 0.6.3: the Faces
    // menu shows the LIVE ANIMATION directly — no name card screen —
    // so NOTHING in the firmware can paint text over the face.
    facepack::configure(false, 0, 0);
    facepack::setMoodRng(nullptr);
    facepack::setMoodConfig(MoodConfig());
    CHECK(!facepack::active());
  }

  // ---- 14. Glue: touch always ends on Default; repeated touches vary ----
  {
    facepack::setMoodConfig(fastCfg());
    LcgRng rng(424242);
    facepack::setMoodRng(&rng);
    facepack::configure(true, 0, 1000);
    uint8_t prev = 255;
    for (int i = 0; i < 40; i++) {
      const uint32_t t = 1000 + (uint32_t)i * 1500;
      facepack::tick(t);
      facepack::onTouch(t + 50);
      const uint8_t cur = facepack::currentExpression();
      CHECK(cur != prev);   // no consecutive duplication (glue level)
      CHECK(cur != 0);
      prev = cur;
      facepack::tick(t + 50 + 900);  // reaction window elapsed
      CHECK(facepack::currentExpression() == 0);  // ALWAYS Default
      CHECK(facepack::moodTransient() == MoodTransient::NONE);
    }
    // cleanup
    facepack::configure(false, 0, 0);
    facepack::setMoodRng(nullptr);
    facepack::setMoodConfig(MoodConfig());
    CHECK(!facepack::active());
  }

  // ---- 15. Emotion sound assignment (0.7.1): the selected mood set ----
  {
    // The verified mapping (wire names from DASAI_EXPRESSION_NAMES;
    // nothing guessed): smile+laugh -> HAPPY, love -> LOVE,
    // stars -> WOW, angry -> ANGRY, sleepy -> SLEEPY, sneeze ->
    // SURPRISED. Every one of the other 18 expressions is silent.
    static const uint8_t kSounding[] = {
        facepack::MOOD_EXPR_SMILE,  facepack::MOOD_EXPR_LAUGH,
        facepack::MOOD_EXPR_LOVE,   facepack::MOOD_EXPR_STARS,
        facepack::MOOD_EXPR_ANGRY,  facepack::MOOD_EXPR_SLEEPY,
        facepack::MOOD_EXPR_SNEEZE};
    static const MoodSound kExpected[] = {
        MoodSound::HAPPY, MoodSound::HAPPY, MoodSound::LOVE,
        MoodSound::WOW,   MoodSound::ANGRY, MoodSound::SLEEPY,
        MoodSound::SURPRISED};
    const uint8_t soundingCount =
        sizeof(kSounding) / sizeof(kSounding[0]);
    uint8_t sounding = 0;
    for (uint8_t i = 0; i < facepack::MOOD_EXPRESSION_COUNT; i++) {
      const MoodSound s = facepack::moodSoundForExpression(i);
      MoodSound expected = MoodSound::NONE;
      for (uint8_t k = 0; k < soundingCount; k++) {
        if (kSounding[k] == i) expected = kExpected[k];
      }
      CHECK(s == expected);
      if (s != MoodSound::NONE) sounding++;
    }
    CHECK(sounding == 7);
    // The resting face is silent...
    CHECK(facepack::moodSoundForExpression(facepack::MOOD_EXPR_DEFAULT) ==
          MoodSound::NONE);
    // ...and every assigned mood has a finite, pause-separated, LOW-
    // pitched effect table (the growl band — never a beep, click,
    // notification tone or melody register).
    for (uint8_t i = 0; i < facepack::MOOD_EXPRESSION_COUNT; i++) {
      uint8_t n = 0;
      const MoodSound s = facepack::moodSoundForExpression(i);
      const facepack::MoodNote* t = facepack::moodSoundTune(s, &n);
      if (s == MoodSound::NONE) {
        CHECK(t == nullptr && n == 0);
        continue;
      }
      CHECK(t != nullptr);
      CHECK(n >= 1 && n <= facepack::MOOD_SOUND_MAX_NOTES);
      uint32_t total = 0;
      bool hasPause = false;
      for (uint8_t j = 0; j < n; j++) {
        CHECK(t[j].hz == 0 ||
              (t[j].hz >= 50 && t[j].hz < 220));  // low growl band
        CHECK(t[j].ms >= 20);
        CHECK(t[j].level >= 1 && t[j].level <= 100);
        if (t[j].hz == 0) hasPause = true;
        total += t[j].ms;
      }
      CHECK(hasPause);
      CHECK(total <= facepack::MOOD_SOUND_MAX_MS);
    }
    uint8_t n = 99;
    CHECK(facepack::moodSoundTune(MoodSound::NONE, &n) == nullptr);
    CHECK(n == 0);
    CHECK(facepack::moodSoundTune(MoodSound::SOFT, &n) == nullptr);
    CHECK(facepack::moodSoundTune(MoodSound::BLIP, &n) == nullptr);
    // The angry growl is preserved EXACTLY (hardware-confirmed):
    // two low growls separated by a pause, full drive.
    uint8_t gn = 0;
    const facepack::MoodNote* g =
        facepack::moodSoundTune(MoodSound::ANGRY, &gn);
    CHECK(g != nullptr);
    CHECK(gn == 3);
    CHECK(g[0].hz == 117 && g[0].ms == 90 && g[0].level == 100);
    CHECK(g[1].hz == 0 && g[1].ms == 80);
    CHECK(g[2].hz == 98 && g[2].ms == 110 && g[2].level == 100);
    // Repetition policy (0.7.2 Fix 6): EVERY assigned mood repeats
    // its own phrase while displayed — ANGRY at the configured
    // interval, the others at their designed intervals (each longer
    // than its own burst); table-less sounds never repeat.
    MoodConfig rc;
    rc.angrySoundRepeatMs = 1234;
    CHECK(facepack::moodSoundRepeatMs(MoodSound::ANGRY, rc) == 1234);
    CHECK(facepack::moodSoundRepeatMs(MoodSound::HAPPY, rc) == 500);
    CHECK(facepack::moodSoundRepeatMs(MoodSound::LOVE, rc) == 650);
    CHECK(facepack::moodSoundRepeatMs(MoodSound::WOW, rc) == 760);
    CHECK(facepack::moodSoundRepeatMs(MoodSound::SURPRISED, rc) == 620);
    CHECK(facepack::moodSoundRepeatMs(MoodSound::SLEEPY, rc) == 860);
    CHECK(facepack::moodSoundRepeatMs(MoodSound::DIZZY, rc) == 520);
    CHECK(facepack::moodSoundRepeatMs(MoodSound::NONE, rc) == 0);
    CHECK(facepack::moodSoundRepeatMs(MoodSound::SOFT, rc) == 0);
    CHECK(facepack::moodSoundRepeatMs(MoodSound::BLIP, rc) == 0);
    // WOW: ONE smooth intensity arc — soft -> stronger -> strongest
    // -> softer -> silent; the frequencies rise then fall inside the
    // low band; breath pauses separate the stages.
    uint8_t wn = 0;
    const facepack::MoodNote* w =
        facepack::moodSoundTune(MoodSound::WOW, &wn);
    CHECK(w != nullptr && wn == 8);
    CHECK(w[0].level < w[2].level && w[2].level < w[4].level);  // rise
    CHECK(w[4].level > w[6].level && w[6].level > w[7].level);  // fall
    CHECK(w[0].hz < w[2].hz && w[2].hz < w[4].hz);              // rise
    CHECK(w[4].hz > w[7].hz);                                   // fall
    CHECK(w[1].hz == 0 && w[3].hz == 0 && w[5].hz == 0);        // breaths
    // SURPRISED: starts suddenly (loudest note first), then fades.
    uint8_t sn = 0;
    const facepack::MoodNote* sp =
        facepack::moodSoundTune(MoodSound::SURPRISED, &sn);
    CHECK(sp != nullptr && sn == 7);
    CHECK(sp[0].level > sp[2].level && sp[2].level > sp[4].level);
    CHECK(sp[4].level > sp[6].level);
    // SLEEPY: the quietest pattern (very soft), lowest band (<100 Hz).
    uint8_t yn = 0;
    const facepack::MoodNote* yp =
        facepack::moodSoundTune(MoodSound::SLEEPY, &yn);
    CHECK(yp != nullptr && yn == 5);
    CHECK(yp[0].level <= 25 && yp[2].level <= 25);
    CHECK(yp[0].hz < 100 && yp[2].hz < 100);
    // HAPPY: quick playful pulses (every sounding window short).
    uint8_t hn = 0;
    const facepack::MoodNote* hp =
        facepack::moodSoundTune(MoodSound::HAPPY, &hn);
    CHECK(hp != nullptr && hn == 8);
    CHECK(hp[0].ms <= 70 && hp[2].ms <= 70 && hp[4].ms <= 70);
    // LOVE: slow gentle pulses (long windows, soft levels).
    uint8_t ln = 0;
    const facepack::MoodNote* lp =
        facepack::moodSoundTune(MoodSound::LOVE, &ln);
    CHECK(lp != nullptr && ln == 5);
    CHECK(lp[0].ms >= 90 && lp[2].ms >= 90);
    CHECK(lp[0].level <= 40 && lp[2].level <= 40);
    // DIZZY (0.7.2 Fix 6): the rotating-style wobble — the frequency
    // alternates up/down around the low band (the "spinning" read).
    uint8_t dn = 0;
    const facepack::MoodNote* dz =
        facepack::moodSoundTune(MoodSound::DIZZY, &dn);
    CHECK(dz != nullptr && dn == 8);
    CHECK(dz[0].hz < dz[2].hz);           // up-stroke
    CHECK(dz[2].hz > dz[4].hz);           // down-stroke
    CHECK(dz[4].hz > dz[6].hz);           // settling downward
    CHECK(dz[1].hz == 0 && dz[3].hz == 0 && dz[5].hz == 0);  // gaps
  }

  // ---- 16. Expression display names (Faces menu captions) ----
  {
    char buf[24];
    facepack::expressionDisplayName(0, buf, sizeof(buf));
    CHECK(strcmp(buf, "Default") == 0);
    facepack::expressionDisplayName(1, buf, sizeof(buf));
    CHECK(strcmp(buf, "Smile") == 0);
    facepack::expressionDisplayName(3, buf, sizeof(buf));
    CHECK(strcmp(buf, "Love") == 0);
    facepack::expressionDisplayName(11, buf, sizeof(buf));
    CHECK(strcmp(buf, "Look Left") == 0);
    facepack::expressionDisplayName(16, buf, sizeof(buf));
    CHECK(strcmp(buf, "Upside Down") == 0);
    facepack::expressionDisplayName(21, buf, sizeof(buf));
    CHECK(strcmp(buf, "Police") == 0);
    facepack::expressionDisplayName(24, buf, sizeof(buf));
    CHECK(strcmp(buf, "Pong") == 0);
    facepack::expressionDisplayName(25, buf, sizeof(buf));  // out of range
    CHECK(buf[0] == '\0');
    char small[6];
    facepack::expressionDisplayName(16, small, sizeof(small));  // truncates
    CHECK(strlen(small) < 6);
    CHECK(small[5] == '\0');
  }

  // 0.6.4 FIX 1: the "Faces menu" section was retired with the
  // on-device selector app (the two duplicate face menu rows are
  // removed from navigation). Direct-launch and text-free
  // guarantees for the HOME face path are proven in
  // test_single_engine.cpp sections 3+4.
}
