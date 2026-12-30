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

// Sound effect tables (short, finite, one-shot; idle never sounds).
// hz 0 would be a pause — none of these need pauses.
const MoodNote TUNE_HAPPY[] = {{1568, 60}, {2093, 70}};   // rising chirp
const MoodNote TUNE_LOVE[] = {{1047, 50}, {1319, 50}, {1568, 70}};
const MoodNote TUNE_ANGRY[] = {{130, 80}, {98, 80}, {117, 90}};  // growl
const MoodNote TUNE_SOFT[] = {{392, 70}, {330, 90}};      // soft low hum
const MoodNote TUNE_BLIP[] = {{880, 50}};                 // neutral blip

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
  // Sane floors/ceilings (fail-safe against nonsense build-time values).
  if (out.reactionMs < 400) out.reactionMs = 400;
  if (out.reactionMs > 10000) out.reactionMs = 10000;
  if (out.serialPreviewMs < 400) out.serialPreviewMs = 400;
  if (out.serialPreviewMs > 10000) out.serialPreviewMs = 10000;
  if (out.showMinMs < 500) out.showMinMs = 500;
  if (out.showMaxMs > 10000) out.showMaxMs = 10000;
  if (out.showMaxMs < out.showMinMs) out.showMaxMs = out.showMinMs;
  if (out.boredAfterMs < 1000) out.boredAfterMs = 1000;
  // Anger must always come after boredom (strictly later).
  if (out.angryAfterMs <= out.boredAfterMs) {
    out.angryAfterMs = out.boredAfterMs + 1;
  }
  if (out.loveChancePercent > 100) out.loveChancePercent = 100;
  return out;
}

MoodSound moodSoundForExpression(uint8_t idx) {
  switch (idx) {
    case MOOD_EXPR_LOVE:
      return MoodSound::LOVE;
    case MOOD_EXPR_SMILE:  // smile
    case 2:                // laugh
    case 4:                // smirk
    case 5:                // stars
    case 18:               // music
    case 19:               // sakura
    case 20:               // rainbow
    case 24:               // pong
      return MoodSound::HAPPY;
    case MOOD_EXPR_ANGRY:  // angry
    case 17:               // glitch
      return MoodSound::ANGRY;
    case 7:   // crying
    case 8:   // sleepy
    case 9:   // squint
    case 10:  // distracted
    case 14:  // sneeze
    case 15:  // shrink
      return MoodSound::SOFT;
    case MOOD_EXPR_DEFAULT:  // the resting face itself never sounds
      return MoodSound::NONE;
    default:  // look-*, upside-down, police, headlights, revs
      return MoodSound::BLIP;
  }
}

const MoodNote* moodSoundTune(MoodSound s, uint8_t* count) {
  if (count != nullptr) *count = 0;
  switch (s) {
    case MoodSound::HAPPY:
      if (count != nullptr) *count = 2;
      return TUNE_HAPPY;
    case MoodSound::LOVE:
      if (count != nullptr) *count = 3;
      return TUNE_LOVE;
    case MoodSound::ANGRY:
      if (count != nullptr) *count = 3;
      return TUNE_ANGRY;
    case MoodSound::SOFT:
      if (count != nullptr) *count = 2;
      return TUNE_SOFT;
    case MoodSound::BLIP:
      if (count != nullptr) *count = 1;
      return TUNE_BLIP;
    case MoodSound::NONE:
    default:
      return nullptr;
  }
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
                                 uint32_t now, uint32_t durationMs,
                                 bool withSound) {
  // Hard cap: a transient may never be scheduled beyond the watchdog
  // window. Whatever future code passes in, the reaction still ends.
  // The window is the largest configured display duration + slack, so
  // serial previews and peeks are bounded by their OWN configured
  // maximums (not the touch-reaction window).
  uint32_t biggest = cfg_.reactionMs;
  if (cfg_.serialPreviewMs > biggest) biggest = cfg_.serialPreviewMs;
  if (cfg_.showMaxMs > biggest) biggest = cfg_.showMaxMs;
  const uint32_t cap = biggest + MOOD_TRANSIENT_SLACK_MS;
  if (durationMs > cap) durationMs = cap;
  transient_ = kind;
  transExpr_ = expr;
  transUntil_ = now + durationMs;
  lastShownExpr_ = expr;
  if (withSound && hook_ != nullptr) {
    hook_->play(moodSoundForExpression(expr), now);
  }
}

void MoodEngine::endTransient_(uint32_t now) {
  // Back to the persistent mood: the displayed temporary expression is
  // dropped unconditionally (no completion callback can re-arm it).
  transient_ = MoodTransient::NONE;
  scheduleNextPeek_(now, false);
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
    // One short growl to mark the mood; idle stays silent afterwards.
    if (cfg_.soundOnAngryEntry && hook_ != nullptr) {
      hook_->play(MoodSound::ANGRY, now);
    }
    // No autonomous peeks while angry; the next schedule only matters
    // after a touch anyway.
    nextPeekAt_ = now + cfg_.angryAfterMs;
  } else if (p == MoodPhase::BORED) {
    // ONE brief bored peek shortly after the 30 s threshold.
    nextPeekAt_ = now + randRange_(cfg_.boredFirstMinMs,
                                   cfg_.boredFirstMaxMs);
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
  // One-shot preview: the same transient machinery, watchdog-bounded,
  // silent (the serial surface never fired mood sounds).
  startTransient_(MoodTransient::SERIAL_PREVIEW, idx, now,
                  cfg_.serialPreviewMs, false);
}

void MoodEngine::returnToDefault(uint32_t now) {
  // Drop any transient so the resting Default face is shown on the
  // next currentExpression(); the peek schedule re-arms from now.
  transient_ = MoodTransient::NONE;
  scheduleNextPeek_(now, false);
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
  startTransient_(MoodTransient::TOUCH_REACT, e, now, cfg_.reactionMs,
                  true);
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
      return;
    }
    if ((int32_t)(now - transUntil_) < 0) return;  // still playing
    endTransient_(now);  // scheduled end: ALWAYS back to the resting face
    return;
  }

  // Idle: autonomous behavior. Nothing while the robot is angry.
  if (phase_ == MoodPhase::ANGRY) return;
  if ((int32_t)(now - nextPeekAt_) >= 0) {
    const bool bored = (phase_ == MoodPhase::BORED);
    const uint8_t e =
        bored ? pickFromPool_(MOOD_BORED_POOL, MOOD_BORED_POOL_COUNT)
              : pickFromPool_(MOOD_REACTION_POOL, MOOD_REACTION_POOL_COUNT);
    const uint32_t dur = randRange_(cfg_.showMinMs, cfg_.showMaxMs);
    startTransient_(MoodTransient::AUTO_PEEK, e, now, dur, false);
    // After this peek the NEXT one is scheduled by endTransient_ with
    // the (rare) repeat cadence — no back-to-back peeks are possible.
  }
}

uint8_t MoodEngine::currentExpression() const {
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
