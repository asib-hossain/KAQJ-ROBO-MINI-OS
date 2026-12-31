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
// hz 0 is a silent pause inside a burst (the TuneSequencer advances
// through it without driving the pin).
//
// 0.7.0 emotion-sound update: the angry effect is the ONLY emotion
// sound. It is a short, cute, LOW-pitched "Grrr... Grrr..." pair —
// two tiny growls (117 Hz -> 98 Hz) separated by a pause — repeated
// at MoodConfig::angrySoundRepeatMs while the angry face is displayed
// (the repetition lives in the engine's sound cycle, never here; the
// table stays a finite one-shot burst so nothing can drone).
const MoodNote TUNE_ANGRY[] = {{117, 90}, {0, 80}, {98, 110}};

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
  // Buzzer-cooldown guard for the emotion-sound cycle: the growl can
  // never repeat faster than this, no matter what a caller configures.
  if (out.angrySoundRepeatMs < 400) out.angrySoundRepeatMs = 400;
  if (out.angrySoundRepeatMs > 10000) out.angrySoundRepeatMs = 10000;
  return out;
}

// 0.7.0 emotion-driven sound policy: the sound depends ONLY on the
// displayed emotion. Exactly one emotion has an assigned effect (the
// angry face -> MoodSound::ANGRY, the repeating low growl); every
// other expression — resting face, touch reactions, autonomous peeks,
// serial previews — is completely silent. Touch alone can therefore
// never produce a buzzer sound: a touch that reacts to a silent
// emotion stays silent, and a touch that lands on the angry face
// simply starts that emotion's own sound cycle.
MoodSound moodSoundForExpression(uint8_t idx) {
  return (idx == MOOD_EXPR_ANGRY) ? MoodSound::ANGRY : MoodSound::NONE;
}

const MoodNote* moodSoundTune(MoodSound s, uint8_t* count) {
  if (count != nullptr) *count = 0;
  switch (s) {
    case MoodSound::ANGRY:
      if (count != nullptr) *count = 3;
      return TUNE_ANGRY;
    case MoodSound::HAPPY:
    case MoodSound::LOVE:
    case MoodSound::SOFT:
    case MoodSound::BLIP:
    case MoodSound::NONE:
    default:
      // 0.7.0 policy: silent emotions have NO effect table. The enum
      // members stay for wire/config compatibility; nothing maps to
      // them anymore and no tune exists for them.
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
                                 uint32_t now, uint32_t durationMs) {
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
  // 0.7.0: NO sound here. Sounds are emotion-state-driven — the sound
  // cycle at the end of tick() starts (or stops) them from the
  // DISPLAYED emotion, never from the event that caused a change.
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
    // 0.7.0: no direct growl here — the sound cycle in tick() sees the
    // angry face on THIS tick (recomputePhase_ runs first) and starts
    // its growl cycle; cfg_.soundOnAngryEntry gates it. No peeks while
    // angry; the next schedule only matters after a touch anyway.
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
  // Fresh boot = silent until an emotion with a sound is displayed.
  soundActive_ = false;
  soundKind_ = MoodSound::NONE;
  nextSoundAt_ = 0;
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

  // Idle: autonomous behavior. Nothing while the robot is angry.
  if (transient_ == MoodTransient::NONE && phase_ != MoodPhase::ANGRY) {
    if ((int32_t)(now - nextPeekAt_) >= 0) {
      const bool bored = (phase_ == MoodPhase::BORED);
      const uint8_t e =
          bored ? pickFromPool_(MOOD_BORED_POOL, MOOD_BORED_POOL_COUNT)
                : pickFromPool_(MOOD_REACTION_POOL, MOOD_REACTION_POOL_COUNT);
      const uint32_t dur = randRange_(cfg_.showMinMs, cfg_.showMaxMs);
      startTransient_(MoodTransient::AUTO_PEEK, e, now, dur);
      // After this peek the NEXT one is scheduled by endTransient_ with
      // the (rare) repeat cadence — no back-to-back peeks are possible.
    }
  }

  // 0.7.0 emotion-sound cycle — runs LAST so it observes the display
  // state after any expiry or peek that happened in this same tick.
  serviceEmotionSound_(now);
}

// The single sound authority of the mood engine (0.7.0): the buzzer
// follows the DISPLAYED emotion, never the event that changed it.
//   - an emotion with an assigned sound (today only the angry face)
//     starts its cycle on the first tick it is displayed: one short
//     burst now, the next burst exactly angrySoundRepeatMs later;
//   - the burst repeats at that interval while the emotion STAYS
//     displayed — never per frame, never per loop iteration (the
//     interval guard), never overlapping (one burst is far shorter
//     than the interval and the hook is a single-slot sequencer);
//   - the tick the displayed emotion changes, the pending schedule is
//     cancelled immediately (hook cancel; no further repetitions); a
//     later re-entry starts a FRESH cycle.
void MoodEngine::serviceEmotionSound_(uint32_t now) {
  const MoodSound s = moodSoundForExpression(currentExpression());
  if (hook_ != nullptr && s != MoodSound::NONE && cfg_.soundOnAngryEntry) {
    if (!soundActive_ || soundKind_ != s) {
      // Fresh cycle: the emotion just became the displayed face (or
      // its sound changed). One burst now, then the interval.
      soundActive_ = true;
      soundKind_ = s;
      hook_->play(s, now);
      nextSoundAt_ = now + cfg_.angrySoundRepeatMs;
    } else if ((int32_t)(now - nextSoundAt_) >= 0) {
      // Controlled repetition while the same emotion stays displayed.
      hook_->play(s, now);
      nextSoundAt_ = now + cfg_.angrySoundRepeatMs;
    }
  } else if (soundActive_) {
    // The sounding emotion ended (reaction expired, another emotion
    // replaced it, angry mood left): stop repetitions NOW. The hook
    // drops its pending burst notes; nothing is scheduled further.
    soundActive_ = false;
    soundKind_ = MoodSound::NONE;
    nextSoundAt_ = 0;
    hook_->cancel(now);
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
