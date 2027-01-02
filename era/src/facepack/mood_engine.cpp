// ============================================================
// mood_engine.cpp — Era Pet Mood System implementation (0.6.1)
//
// A single small state machine decides which approved Dasai Mochi
// expression the pack displays and when short sound effects fire.
// Only ONE transient (touch reaction / peek) can be active at any
// time, so animation and mood timers can never overlap. Every
// transient is time-bounded TWICE over: its scheduled duration and a
// hard watchdog cap (reactionMs + MOOD_TRANSIENT_SLACK_MS) — when it
// ends, the resting face (or the angry face while ignored) takes over
// again. There is no completion callback that could re-arm anything:
// the "animation completion" authority is this time-based engine.
//
// Anti-repetition: every pick excludes the currently shown expression
// AND the resting face, so the robot can never get stuck repeating
// one expression, no matter how the scripted/hardware RNG behaves.
//
// 0.6.1 owner fixes for the "stuck and repeats" report:
//   - one touch = one reaction (the greeting chain is removed)
//   - boredom shows ONE brief peek after the 30 s threshold and then
//     stays rare (40–80 s), instead of peeking every 8–15 s forever
//   - a hard watchdog force-expires any runaway transient, so the
//     resting face is always restored (persistent mood state and the
//     displayed temporary expression are strictly separated)
// ============================================================
#include "facepack/mood_engine.h"

namespace facepack {

namespace {

constexpr uint32_t MS_PERCENT = 100;

// Sound effect tables (each a finite one-shot burst = ONE PHRASE of
// the mood's continuous cycle). hz 0 is a silent pause inside a burst
// (the TuneSequencer advances through it without driving the pin).
// `level` (1..100) is the per-note duty-depth intensity — soft whisper
// vs strong drive — applied per tone without ever touching the global
// volume setting.
//
// 0.7.2 (Fix 6) redesign — CONTINUOUS Ghar Ghar, hardware-report
// driven: Fix 5's higher-frequency short pulses (150–190 Hz) read as
// "beep-beep" on the passive buzzer and the one-shot cycles made the
// sounds stop while the face stayed. Every pattern below now lives in
// the LOW vocal band (~68–134 Hz, the region the hardware-confirmed
// angry growl proved works on this buzzer), starts and ends at a
// whisper so the phrase boundary is inaudible, and REPEATS (see
// moodSoundRepeatMs) with a breath gap while its face stays displayed
// — a seamless continuous robotic vocal expression, not a beep
// sequence. Every repeat interval is LONGER than its own burst (the
// seamless-loop invariant, host-tested) so a repetition can never
// truncate the previous phrase (the sequencer would restart mid-burst
// otherwise).
//
// ANGRY (hardware-confirmed, PRESERVED EXACTLY): two tiny growls
// (117 Hz -> 98 Hz) separated by a pause, repeated at
// MoodConfig::angrySoundRepeatMs while the angry face is displayed
// (the repetition lives in the engine's sound cycle, never here; the
// table stays a finite one-shot burst so nothing can drone).
const MoodNote TUNE_ANGRY[] = {{117, 90}, {0, 80}, {98, 110}};

// WOW ("stars" face): soft → stronger → strongest → softer repeating
// Grrrrrr — one breathing swell per phrase. Begins and ends at a
// whisper so consecutive phrases flow into each other.
constexpr uint32_t WOW_REPEAT_MS = 760;  // burst below is 685 ms
const MoodNote TUNE_WOW[] = {
    {110, 110, 18},  // very soft start (whisper drive)
    {0, 40},         // breath
    {122, 120, 42},  // growing
    {0, 40},         // breath
    {134, 130, 75},  // strongest point of the arc
    {0, 45},         // breath
    {112, 110, 32},  // softening
    {86, 90, 14},    // fading whisper — the next phrase rises from here
};

// HAPPY ("smile" / "laugh"): light, quick, playful pulses — short
// bouncy growls in the low band (the quick rhythm is the playfulness,
// NOT the frequency: beeps come from high notes, this stays below
// 135 Hz).
constexpr uint32_t HAPPY_REPEAT_MS = 500;  // burst below is 425 ms
const MoodNote TUNE_HAPPY[] = {
    {122, 70, 42}, {0, 35}, {132, 70, 52}, {0, 35},
    {116, 70, 40}, {0, 45}, {128, 60, 48}, {0, 40},
};

// LOVE ("love"): soft, slow, gentle pulses — two long, warm, quiet
// low swells per phrase with generous breaths.
constexpr uint32_t LOVE_REPEAT_MS = 650;  // burst below is 575 ms
const MoodNote TUNE_LOVE[] = {
    {88, 150, 28}, {0, 70}, {96, 170, 36}, {0, 65}, {82, 120, 16},
};

// SURPRISED ("sneeze"): expressive stronger Grrrrrr — starts suddenly
// (loudest note first) and gradually fades away to a whisper, ready
// for the next sudden onset.
constexpr uint32_t SURPRISED_REPEAT_MS = 620;  // burst below is 545 ms
const MoodNote TUNE_SURPRISED[] = {
    {128, 80, 68}, {0, 45}, {114, 95, 48}, {0, 50},
    {100, 105, 32}, {0, 55}, {84, 115, 18},
};

// SLEEPY ("sleepy"): very soft, slow, low-frequency growl — the
// quietest, slowest pattern of the set, drifting even lower as it
// fades.
constexpr uint32_t SLEEPY_REPEAT_MS = 860;  // burst below is 780 ms
const MoodNote TUNE_SLEEPY[] = {
    {74, 200, 20}, {0, 90}, {68, 240, 14}, {0, 100}, {72, 150, 10},
};

// DIZZY (Fix 6, gyro rotation gesture): rotating-style Grrrrrr — a
// woozy up/down frequency wobble (the alternation is the "spinning")
// that repeats without a hard edge while the dizzy condition lasts.
constexpr uint32_t DIZZY_REPEAT_MS = 520;  // burst below is 455 ms
const MoodNote TUNE_DIZZY[] = {
    {92, 75, 32}, {0, 30}, {112, 75, 44}, {0, 30},
    {94, 75, 32}, {0, 30}, {76, 85, 22}, {0, 45},
};

}  // namespace

MoodConfig MoodConfig::normalized(const MoodConfig& c) {
  MoodConfig out = c;
  if (out.autoMaxMs < out.autoMinMs) {
    const uint32_t t = out.autoMinMs;
    out.autoMinMs = out.autoMaxMs;
    out.autoMaxMs = t;
  }
  if (out.boredMaxMs < out.boredMinMs) {
    const uint32_t t = out.boredMinMs;
    out.boredMinMs = out.boredMaxMs;
    out.boredMaxMs = t;
  }
  if (out.boredFirstMaxMs < out.boredFirstMinMs) {
    const uint32_t t = out.boredFirstMinMs;
    out.boredFirstMinMs = out.boredFirstMaxMs;
    out.boredFirstMaxMs = t;
  }
  if (out.showMaxMs < out.showMinMs) {
    const uint32_t t = out.showMinMs;
    out.showMinMs = out.showMaxMs;
    out.showMaxMs = t;
  }
  // Phase 1A glance windows: same min<=max repair as the other
  // randomized windows above.
  if (out.glanceMaxMs < out.glanceMinMs) {
    const uint32_t t = out.glanceMinMs;
    out.glanceMinMs = out.glanceMaxMs;
    out.glanceMaxMs = t;
  }
  if (out.glanceShowMaxMs < out.glanceShowMinMs) {
    const uint32_t t = out.glanceShowMinMs;
    out.glanceShowMinMs = out.glanceShowMaxMs;
    out.glanceShowMaxMs = t;
  }
  // Sane floors/ceilings (fail-safe against nonsense build-time values).
  if (out.reactionMs < 400) out.reactionMs = 400;
  if (out.reactionMs > 10000) out.reactionMs = 10000;
  if (out.serialPreviewMs < 400) out.serialPreviewMs = 400;
  if (out.serialPreviewMs > 10000) out.serialPreviewMs = 10000;
  if (out.showMinMs < 500) out.showMinMs = 500;
  if (out.showMaxMs > 10000) out.showMaxMs = 10000;
  if (out.showMaxMs < out.showMinMs) out.showMaxMs = out.showMinMs;
  // Glance floors/ceilings: the interval must stay occasional (never
  // a slideshow), the display window a quick subtle look.
  if (out.glanceMinMs < 2000) out.glanceMinMs = 2000;
  if (out.glanceMaxMs > 600000) out.glanceMaxMs = 600000;
  if (out.glanceMaxMs < out.glanceMinMs) out.glanceMaxMs = out.glanceMinMs;
  if (out.glanceShowMinMs < 300) out.glanceShowMinMs = 300;
  if (out.glanceShowMaxMs > 3000) out.glanceShowMaxMs = 3000;
  if (out.glanceShowMaxMs < out.glanceShowMinMs) {
    out.glanceShowMaxMs = out.glanceShowMinMs;
  }
  if (out.boredAfterMs < 1000) out.boredAfterMs = 1000;
  // Anger must always come after boredom (strictly later).
  if (out.angryAfterMs <= out.boredAfterMs) {
    out.angryAfterMs = out.boredAfterMs + 1;
  }
  if (out.loveChancePercent > 100) out.loveChancePercent = 100;
  // Buzzer-cooldown guard for the emotion-sound cycle: no cycle can
  // repeat faster than this, no matter what a caller configures.
  if (out.angrySoundRepeatMs < MOOD_SOUND_REPEAT_FLOOR_MS) {
    out.angrySoundRepeatMs = MOOD_SOUND_REPEAT_FLOOR_MS;
  }
  if (out.angrySoundRepeatMs > MOOD_SOUND_REPEAT_CEILING_MS) {
    out.angrySoundRepeatMs = MOOD_SOUND_REPEAT_CEILING_MS;
  }
  return out;
}

// 0.7.1 emotion-driven sound policy: the sound depends ONLY on the
// displayed emotion (plus the dizzy STATE override handled inside the
// engine's sound cycle). The assigned set (verified against the 25
// wire names in dasai_mochi_data.cpp — nothing guessed): smile + laugh
// -> HAPPY, love -> LOVE, stars -> WOW, angry -> ANGRY, sleepy ->
// SLEEPY, sneeze -> SURPRISED. Every other expression — resting face,
// touch reactions, autonomous peeks, serial previews of those faces —
// is completely silent. Touch alone can therefore never produce a
// buzzer sound: a touch that reacts to a silent emotion stays silent,
// and a touch that lands on a sounding emotion simply starts that
// emotion's own sound cycle. Note the dizzy face ("glitch", 17) stays
// silent here BY DESIGN: its sound belongs to the dizzy state, not to
// the expression index.
MoodSound moodSoundForExpression(uint8_t idx) {
  switch (idx) {
    case MOOD_EXPR_SMILE:    // "smile"
    case MOOD_EXPR_LAUGH:    // "laugh"
      return MoodSound::HAPPY;
    case MOOD_EXPR_LOVE:     // "love"
      return MoodSound::LOVE;
    case MOOD_EXPR_STARS:    // "stars" (the wow face)
      return MoodSound::WOW;
    case MOOD_EXPR_ANGRY:    // "angry"
      return MoodSound::ANGRY;
    case MOOD_EXPR_SLEEPY:   // "sleepy"
      return MoodSound::SLEEPY;
    case MOOD_EXPR_SNEEZE:   // "sneeze" (the surprised face)
      return MoodSound::SURPRISED;
    default:
      return MoodSound::NONE;  // the other 18 expressions stay silent
  }
}

const MoodNote* moodSoundTune(MoodSound s, uint8_t* count) {
  if (count != nullptr) *count = 0;
  switch (s) {
    case MoodSound::ANGRY:
      if (count != nullptr) *count = 3;
      return TUNE_ANGRY;
    case MoodSound::WOW:
      if (count != nullptr) *count = 8;
      return TUNE_WOW;
    case MoodSound::HAPPY:
      if (count != nullptr) *count = 8;
      return TUNE_HAPPY;
    case MoodSound::LOVE:
      if (count != nullptr) *count = 5;
      return TUNE_LOVE;
    case MoodSound::SURPRISED:
      if (count != nullptr) *count = 7;
      return TUNE_SURPRISED;
    case MoodSound::SLEEPY:
      if (count != nullptr) *count = 5;
      return TUNE_SLEEPY;
    case MoodSound::DIZZY:
      if (count != nullptr) *count = 8;
      return TUNE_DIZZY;
    case MoodSound::SOFT:
    case MoodSound::BLIP:
    case MoodSound::NONE:
    default:
      // Reserved legacy members and the idle state have NO effect
      // table: nothing maps to them and no tune exists for them.
      return nullptr;
  }
}

// Repetition policy (0.7.2 Fix 6 — CONTINUOUS Grrr): EVERY assigned
// mood repeats its own phrase while its face stays displayed, each at
// its own designed tempo, with a breath gap after the burst (the
// interval is always longer than the burst — the seamless-loop
// invariant). ANGRY keeps the owner-confirmed configurable interval;
// the other moods use the sound-design constants next to their
// tables. All intervals are clamped to the shared
// [MOOD_SOUND_REPEAT_FLOOR_MS, MOOD_SOUND_REPEAT_CEILING_MS] band;
// sounds with no effect table never repeat (0).
uint32_t moodSoundRepeatMs(MoodSound s, const MoodConfig& cfg) {
  uint32_t ms;
  switch (s) {
    case MoodSound::ANGRY:
      ms = cfg.angrySoundRepeatMs;
      break;
    case MoodSound::WOW:
      ms = WOW_REPEAT_MS;
      break;
    case MoodSound::HAPPY:
      ms = HAPPY_REPEAT_MS;
      break;
    case MoodSound::LOVE:
      ms = LOVE_REPEAT_MS;
      break;
    case MoodSound::SURPRISED:
      ms = SURPRISED_REPEAT_MS;
      break;
    case MoodSound::SLEEPY:
      ms = SLEEPY_REPEAT_MS;
      break;
    case MoodSound::DIZZY:
      ms = DIZZY_REPEAT_MS;
      break;
    case MoodSound::SOFT:
    case MoodSound::BLIP:
    case MoodSound::NONE:
    default:
      return 0;  // no effect table -> no repetition
  }
  if (ms < MOOD_SOUND_REPEAT_FLOOR_MS) return MOOD_SOUND_REPEAT_FLOOR_MS;
  if (ms > MOOD_SOUND_REPEAT_CEILING_MS) return MOOD_SOUND_REPEAT_CEILING_MS;
  return ms;
}

// ---------------- internals ----------------

uint32_t MoodEngine::draw_() {
  if (rng_ != nullptr) return rng_->next();
  // Deterministic xorshift fallback (host tests without injection;
  // firmware always injects the hardware RNG before first use).
  uint32_t x = fbState_;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  fbState_ = x ? x : 1;
  return fbState_;
}

bool MoodEngine::percentDraw_(uint8_t percent) {
  return (draw_() % MS_PERCENT) < percent;
}

uint32_t MoodEngine::randRange_(uint32_t minMs, uint32_t maxMs) {
  if (maxMs <= minMs) return minMs;
  return minMs + draw_() % (maxMs - minMs + 1);
}

// Pick from a pool avoiding the currently shown expression and the
// resting face (a reaction/peek must always be visibly different).
// Bounded rerolls, then a deterministic scan — never repeats.
uint8_t MoodEngine::pickFromPool_(const uint8_t* pool, uint8_t count) {
  if (count == 0) return restingIndex_;
  for (uint8_t t = 0; t < 8; t++) {
    const uint8_t e = pool[draw_() % count];
    if (e != lastShownExpr_ && e != restingIndex_) return e;
  }
  for (uint8_t i = 0; i < count; i++) {
    const uint8_t e = pool[i];
    if (e != lastShownExpr_ && e != restingIndex_) return e;
  }
  // Pools always have >= 3 members and at most 2 are excluded, so the
  // scan above cannot fail; this line only keeps the compiler happy.
  return pool[0];
}

void MoodEngine::startTransient_(MoodTransient kind, uint8_t expr,
                                 uint32_t now, uint32_t durationMs) {
  // Hard cap: a transient may never be scheduled beyond the watchdog
  // window. Whatever future code passes in, the reaction still ends.
  // The window is the largest configured display duration + slack, so
  // serial previews and peeks are bounded by their OWN configured
  // maximums (not the touch-reaction window).
  uint32_t biggest = cfg_.reactionMs;
  if (cfg_.serialPreviewMs > biggest) biggest = cfg_.serialPreviewMs;
  if (cfg_.showMaxMs > biggest) biggest = cfg_.showMaxMs;
  if (cfg_.glanceShowMaxMs > biggest) biggest = cfg_.glanceShowMaxMs;
  const uint32_t cap = biggest + MOOD_TRANSIENT_SLACK_MS;
  if (durationMs > cap) durationMs = cap;
  transient_ = kind;
  transExpr_ = expr;
  transUntil_ = now + durationMs;
  lastShownExpr_ = expr;
  // 0.7.0: NO sound here. Sounds are emotion-state-driven — the sound
  // cycle at the end of tick() starts (or stops) them from the
  // DISPLAYED emotion, never from the event that caused a change.
}

void MoodEngine::endTransient_(uint32_t now) {
  // Back to the persistent mood: the displayed temporary expression is
  // dropped unconditionally (no completion callback can re-arm it).
  transient_ = MoodTransient::NONE;
  scheduleNextPeek_(now, false);  // also re-arms the Phase 1A glance
}

void MoodEngine::scheduleNextGlance_(uint32_t now) {
  nextGlanceAt_ = now + randRange_(cfg_.glanceMinMs, cfg_.glanceMaxMs);
}

void MoodEngine::scheduleNextPeek_(uint32_t now, bool firstBored) {
  if (phase_ == MoodPhase::BORED) {
    // First bored peek lands shortly after crossing the 30 s
    // threshold; further peeks stay RARE while the robot is ignored.
    nextPeekAt_ = firstBored
                      ? now + randRange_(cfg_.boredFirstMinMs,
                                         cfg_.boredFirstMaxMs)
                      : now + randRange_(cfg_.boredMinMs, cfg_.boredMaxMs);
  } else {
    nextPeekAt_ = now + randRange_(cfg_.autoMinMs, cfg_.autoMaxMs);
  }
  scheduleNextGlance_(now);
}

void MoodEngine::recomputePhase_(uint32_t now) {
  const uint32_t idle = now - lastTouchMs_;
  const MoodPhase p = (idle >= cfg_.angryAfterMs)
                          ? MoodPhase::ANGRY
                          : ((idle >= cfg_.boredAfterMs) ? MoodPhase::BORED
                                                         : MoodPhase::CALM);
  if (p == phase_) return;
  phase_ = p;
  if (p == MoodPhase::ANGRY) {
    // The annoyed mood takes the screen at once: drop any peek that
    // may still be playing (no overlapping mood/animation timers).
    if (transient_ != MoodTransient::NONE) {
      transient_ = MoodTransient::NONE;
    }
    // 0.7.0: no direct growl here — the sound cycle in tick() sees the
    // angry face on THIS tick (recomputePhase_ runs first) and starts
    // its growl cycle; cfg_.soundOnAngryEntry gates it. No peeks while
    // angry; the next schedule only matters after a touch anyway.
    nextPeekAt_ = now + cfg_.angryAfterMs;
    // Phase 1A: glances are equally suppressed while the angry mood
    // owns the display; re-arm so none fires right after it ends.
    scheduleNextGlance_(now);
  } else if (p == MoodPhase::BORED) {
    // ONE brief bored peek shortly after the 30 s threshold.
    nextPeekAt_ = now + randRange_(cfg_.boredFirstMinMs,
                                   cfg_.boredFirstMaxMs);
    scheduleNextGlance_(now);
  }
}

// ---------------- public API ----------------

void MoodEngine::begin(uint32_t now, uint8_t restingIndex) {
  cfg_ = MoodConfig::normalized(cfg_);
  restingIndex_ = restingIndex;
  lastShownExpr_ = restingIndex_;
  phase_ = MoodPhase::CALM;
  transient_ = MoodTransient::NONE;
  transExpr_ = restingIndex_;
  transUntil_ = now;
  lastTouchMs_ = now;
  fbState_ = now ? now : 1;  // time-derived fallback seed (nonzero)
  nextPeekAt_ = now + randRange_(cfg_.autoMinMs, cfg_.autoMaxMs);
  scheduleNextGlance_(now);
  // Fresh boot = silent until an emotion with a sound is displayed.
  soundActive_ = false;
  soundKind_ = MoodSound::NONE;
  soundRepeatMs_ = 0;
  nextSoundAt_ = 0;
  dizzyActive_ = false;  // the override never survives a restart
}

void MoodEngine::setResting(uint8_t idx, uint32_t now) {
  if (idx == restingIndex_) return;
  restingIndex_ = idx;
  // The user's selection must be visible immediately: cancel any
  // transient; the resting face becomes the shown face again.
  transient_ = MoodTransient::NONE;
  lastShownExpr_ = idx;  // future reactions avoid repeating this face
  scheduleNextPeek_(now, false);
}

void MoodEngine::preview(uint8_t idx, uint32_t now) {
  if (idx >= MOOD_EXPRESSION_COUNT) return;  // fail closed
  // Serial is user activity: reset the inactivity clock (boredom and
  // anger recede) and re-arm the autonomy schedule — exactly like a
  // touch, but WITHOUT the forced happy/Love reaction semantics.
  lastTouchMs_ = now;
  recomputePhase_(now);
  scheduleNextPeek_(now, false);
  if (dizzyActive_) {
    // The dizzy override owns the display: a preview started under it
    // would be invisible and would pop back after the override ends —
    // fail safe instead (the activity credit above still counts).
    return;
  }
  // One-shot preview: the same transient machinery, watchdog-bounded.
  // 0.7.0: silent at start here — a preview of a SOUNDING emotion (the
  // angry face) gets its growl from the display-state sound cycle on
  // the next tick, exactly like every other path that shows it.
  startTransient_(MoodTransient::SERIAL_PREVIEW, idx, now,
                  cfg_.serialPreviewMs);
}

void MoodEngine::returnToDefault(uint32_t now) {
  // Drop any transient so the resting Default face is shown on the
  // next currentExpression(); the peek schedule re-arms from now.
  transient_ = MoodTransient::NONE;
  scheduleNextPeek_(now, false);
}

// ---------------- 0.7.2 (Fix 6) dizzy override ----------------

void MoodEngine::enterDizzy(uint32_t now) {
  if (dizzyActive_) return;  // idempotent (repeat START events)
  dizzyActive_ = true;
  // The dizzy face owns the display from now on. Drop any live
  // transient cleanly (same cleanup endTransient_ does): a suspended
  // reaction/peek/preview must never pop back out of nowhere when the
  // override ends. Nothing else changes — the phase machine, resting
  // selection and inactivity clock stay untouched, so the
  // previous/default mood resumes unchanged at exit (the controlled
  // transition). The sound switch happens in the next tick's
  // display-state authority: the previous mood's cycle is cancelled
  // there and the DIZZY cycle starts (never two at once).
  if (transient_ != MoodTransient::NONE) {
    transient_ = MoodTransient::NONE;
    scheduleNextPeek_(now, false);
  }
}

void MoodEngine::exitDizzy(uint32_t now) {
  if (!dizzyActive_) return;  // idempotent
  dizzyActive_ = false;
  // No transient is started here: currentExpression() falls back to
  // the persistent state (resting face / angry phase) on the next
  // call, and the sound cycle restores that mood's own behavior on
  // the same tick (cancel DIZZY, start the displayed mood's cycle or
  // stay silent). The transients the override had suppressed cannot
  // resurrect — they were dropped at entry.
  // Phase 1A: the glance window is re-armed fresh — a window that
  // elapsed (or went stale) under the override must never fire a
  // glance right after the previous mood returns.
  scheduleNextGlance_(now);
}

uint32_t MoodEngine::previewRemainMs(uint32_t now) const {
  if (transient_ != MoodTransient::SERIAL_PREVIEW) return 0;
  return ((int32_t)(transUntil_ - now) > 0) ? (transUntil_ - now) : 0;
}

void MoodEngine::onTouch(uint32_t now) {
  // Phase BEFORE this touch resets the inactivity clock: a touch that
  // lands while the robot is bored/annoyed must react happy/Love even
  // though the clock reset below recomputes the phase to CALM.
  const MoodPhase prePhase = phase_;
  lastTouchMs_ = now;

  // A touch always restores the calm mood (also clears ANGRY and its
  // growl state) and refreshes the autonomous schedule.
  recomputePhase_(now);
  scheduleNextPeek_(now, false);

  if (dizzyActive_) {
    // 0.7.2 (Fix 6): the dizzy override owns the display and its
    // sound. The touch still counts as user activity (boredom/anger
    // recede, the schedules re-arm) but starts NO reaction — one
    // would be invisible under the override and pop back after it
    // ends. The dizzy condition itself ends on the motion classifier's
    // settle authority, never on a touch.
    return;
  }

  // Exactly ONE expression per touch (owner spec 0.6.1): no chained
  // follow-up beat, no greeting cascade. The 0.6.0 greeting chain
  // made one touch look like two reactions and is removed entirely.
  uint8_t e;
  if (prePhase == MoodPhase::BORED || prePhase == MoodPhase::ANGRY) {
    // Touch while the robot is bored/annoyed: the spec asks for an
    // immediate happy or Love reaction (30% Love / 70% Smile).
    e = percentDraw_(cfg_.loveChancePercent) ? MOOD_EXPR_LOVE
                                             : MOOD_EXPR_SMILE;
    if (e == lastShownExpr_) {
      e = (e == MOOD_EXPR_LOVE) ? MOOD_EXPR_SMILE : MOOD_EXPR_LOVE;
    }
    if (e == restingIndex_) {
      // Degenerate config (resting = smile/love): fall back to a
      // random reaction so a reaction is always visibly different.
      e = pickFromPool_(MOOD_REACTION_POOL, MOOD_REACTION_POOL_COUNT);
    }
  } else {
    // Subsequent touch while calm: random suitable expression from the
    // approved 25 (excluding the resting face), never the one shown.
    e = pickFromPool_(MOOD_REACTION_POOL, MOOD_REACTION_POOL_COUNT);
  }
  startTransient_(MoodTransient::TOUCH_REACT, e, now, cfg_.reactionMs);
}

void MoodEngine::forceResting(uint32_t now) {
  // 0.6.2 pack-supervisor recovery: drop the displayed temporary
  // expression unconditionally (persistent mood state is kept — the
  // inactivity clock and phase machine stay authoritative and boredom/
  // anger re-enter on their own via recomputePhase_). The next
  // currentExpression() is therefore the resting face unless the phase
  // machine has legitimately re-entered ANGRY, which is the spec's
  // controlled behavior, not a stuck animation.
  transient_ = MoodTransient::NONE;
  scheduleNextPeek_(now, false);
}

void MoodEngine::tick(uint32_t now) {
  recomputePhase_(now);

  if (transient_ != MoodTransient::NONE) {
    // Two independent expiry authorities:
    //   1. the scheduled end of this transient,
    //   2. the hard watchdog cap (scheduled end + slack).
    // The watchdog makes it impossible for ANY future code path (or a
    // mangled transUntil_) to keep a reaction on screen indefinitely.
    const uint32_t cap = transUntil_ + MOOD_TRANSIENT_SLACK_MS;
    if ((int32_t)(now - cap) >= 0) {
      endTransient_(now);  // watchdog force-expiry (defensive)
    } else if ((int32_t)(now - transUntil_) >= 0) {
      endTransient_(now);  // scheduled end: ALWAYS back to the resting face
    }
    // (no early return: the sound cycle below must see the post-expiry
    // display state on the same tick so a sounding emotion is cancelled
    // the moment its face leaves)
  }

  // Idle: autonomous behavior. Nothing while the robot is angry OR
  // while the dizzy override owns the display (0.7.2 Fix 6: a peek
  // started under the override would be invisible and pop back after
  // it ends; autonomy resumes when the override clears).
  // Phase 1A: idle glances share this exact eligibility gate — they
  // are the subtlest tier of the same idle autonomy (never angry,
  // never under the override, never while any transient plays).
  if (transient_ == MoodTransient::NONE && phase_ != MoodPhase::ANGRY &&
      !dizzyActive_) {
    if ((int32_t)(now - nextPeekAt_) >= 0) {
      const bool bored = (phase_ == MoodPhase::BORED);
      const uint8_t e =
          bored ? pickFromPool_(MOOD_BORED_POOL, MOOD_BORED_POOL_COUNT)
                : pickFromPool_(MOOD_REACTION_POOL, MOOD_REACTION_POOL_COUNT);
      const uint32_t dur = randRange_(cfg_.showMinMs, cfg_.showMaxMs);
      startTransient_(MoodTransient::AUTO_PEEK, e, now, dur);
      // After this peek the NEXT one is scheduled by endTransient_ with
      // the (rare) repeat cadence — no back-to-back peeks are possible.
      // Phase 1A: the glance is pushed out too — the two schedulers
      // never stack in the same window (one transient per tick).
      scheduleNextGlance_(now);
    } else if ((int32_t)(now - nextGlanceAt_) >= 0) {
      // Subtle idle glance: one of the verified look-left / look-right
      // / look-down clips (MOOD_GLANCE_POOL). pickFromPool_ excludes
      // the currently displayed expression (the resting face while
      // idle) AND the last shown one, so a glance never repeats the
      // face it replaces, never fires back-to-back with the same
      // look, and always differs from the resting selection. All
      // three pool members are silent expressions — the display-state
      // sound authority below handles that automatically.
      if (now - nextGlanceAt_ > cfg_.glanceMaxMs) {
        // The whole window elapsed while the engine was INELIGIBLE
        // (asleep, angry, under the dizzy override — anything that
        // kept this branch from running): that glance was missed.
        // Re-arm a fresh randomized window instead of firing a stale
        // glance on the first idle tick (naturalness guard; wrap-safe
        // unsigned difference, same convention as the rest of the
        // engine's time math).
        scheduleNextGlance_(now);
      } else {
        const uint8_t e =
            pickFromPool_(MOOD_GLANCE_POOL, MOOD_GLANCE_POOL_COUNT);
        const uint32_t dur =
            randRange_(cfg_.glanceShowMinMs, cfg_.glanceShowMaxMs);
        startTransient_(MoodTransient::GLANCE, e, now, dur);
        // The NEXT glance is scheduled by endTransient_ when this one
        // ends (glanceShow window) — no back-to-back glances possible.
      }
    }
  }

  // 0.7.0 emotion-sound cycle — runs LAST so it observes the display
  // state after any expiry or peek that happened in this same tick.
  serviceEmotionSound_(now);
}

// The single sound authority of the mood engine (0.7.0/0.7.1,
// continuous in 0.7.2): the buzzer follows the DISPLAYED emotion (or
// the dizzy override), never the event that changed it.
//   - an emotion with an assigned sound starts its cycle on the first
//     tick it is displayed: one phrase now, then — Fix 6 — the SAME
//     phrase repeats at the mood's own interval for as long as that
//     face stays displayed (never per frame, never per loop iteration
//     — the interval guard; every interval exceeds its burst so a
//     repetition can never truncate the previous phrase);
//   - the tick the displayed emotion changes, the previous mood's
//     pending sound is cancelled immediately (hook cancel; a switch
//     between two sounding moods cancels the old cycle before the
//     new one starts — the single-slot sequencer can never stack or
//     overlap two mood bursts), and a later re-entry starts a FRESH
//     cycle;
//   - while the dizzy override is active the cycle is the DIZZY sound
//     regardless of which expression index the override displays; on
//     exit the displayed mood's own cycle resumes (or silence).
void MoodEngine::serviceEmotionSound_(uint32_t now) {
  const MoodSound s = dizzyActive_
                          ? MoodSound::DIZZY
                          : moodSoundForExpression(currentExpression());
  if (hook_ != nullptr && s != MoodSound::NONE && cfg_.soundOnAngryEntry) {
    if (!soundActive_ || soundKind_ != s) {
      // Fresh cycle: the emotion just became the displayed face (or
      // its sound changed). Kill any previous mood's pending schedule
      // first, then play this emotion's own burst.
      if (soundActive_) hook_->cancel(now);
      soundActive_ = true;
      soundKind_ = s;
      soundRepeatMs_ = moodSoundRepeatMs(s, cfg_);
      hook_->play(s, now);
      nextSoundAt_ =
          (soundRepeatMs_ == 0) ? 0 : now + soundRepeatMs_;
    } else if (soundRepeatMs_ != 0 &&
               (int32_t)(now - nextSoundAt_) >= 0) {
      // Controlled repetition while the same emotion stays displayed
      // (0.7.2 Fix 6: EVERY assigned mood — each at its own interval,
      // one-shot table-sounds have none and never enter this branch).
      hook_->play(s, now);
      nextSoundAt_ = now + soundRepeatMs_;
    }
  } else if (soundActive_) {
    // The sounding emotion ended (reaction expired, another emotion
    // replaced it, angry mood left): stop repetitions NOW. The hook
    // drops its pending burst notes; nothing is scheduled further.
    soundActive_ = false;
    soundKind_ = MoodSound::NONE;
    soundRepeatMs_ = 0;
    nextSoundAt_ = 0;
    hook_->cancel(now);
  }
}

uint8_t MoodEngine::currentExpression() const {
  // 0.7.2 (Fix 6): the dizzy override is the display authority while
  // active (sleep/navigation priorities are enforced upstream by the
  // shell, which ends the override before the face could render).
  if (dizzyActive_) return MOOD_EXPR_DIZZY_FACE;
  if (transient_ != MoodTransient::NONE) return transExpr_;
  // Ignored too long: the annoyed face IS the mood (stays until a
  // touch, which immediately reacts happy/love and restores calm).
  if (phase_ == MoodPhase::ANGRY) return MOOD_EXPR_ANGRY;
  return restingIndex_;
}

bool MoodEngine::touchReactionActive(uint32_t now) const {
  if (transient_ != MoodTransient::TOUCH_REACT) return false;
  return (int32_t)(now - (transUntil_ + MOOD_TRANSIENT_SLACK_MS)) < 0;
}

}  // namespace facepack
