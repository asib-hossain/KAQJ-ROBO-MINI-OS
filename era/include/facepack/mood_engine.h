// ============================================================
// mood_engine.h — Era Pet Mood System (0.6.3, pure, host-testable)
//
// 0.6.3: Dasai Mochi is the ONLY face engine (the old original Era
// vector face engine was removed from the firmware). This module is
// the single expression-selection authority for the robot's face.
//
// Gives the Dasai Mochi face pack a calm "pet" personality.
//
// Behavior contract (owner spec, 0.6.1 revision — fixes the "stuck"
// complaint by making the resting face strictly dominant):
//   Default     — the resting expression (factory: "default", index 0)
//                 is shown whenever no interaction is happening. The
//                 robot NEVER cycles a slideshow on its own.
//   Touch       — EVERY valid touch chooses exactly ONE random
//                 expression (never the previous shown one, never the
//                 resting face) and shows it for reactionMs. A new
//                 touch safely replaces a reaction still playing.
//                 When the reaction ends the resting face ALWAYS
//                 comes back — a touch can never chain, loop or latch
//                 anything (the 0.6.0 greeting chain is removed).
//   Autonomy    — when calm it occasionally (randomized 30–55 s
//                 interval) shows one random expression for 2–4 s and
//                 automatically returns to the resting face. Never
//                 the same autonomous expression consecutively.
//                 Autonomous peeks can never start while a user touch
//                 reaction is playing (touch has strictly higher
//                 priority) and never interrupt one.
//   Boredom     — after boredAfterMs (default 30 s) without touch ONE
//                 brief bored/sleepy expression is shown shortly after
//                 the threshold (boredFirstMinMs..boredFirstMaxMs);
//                 further bored peeks stay RARE (boredMinMs..boredMaxMs
//                 apart). The 0.6.0 every-8–15-s peek machine is gone.
//   Anger       — after angryAfterMs (default 2 min) the mood enters
//                 the annoyed "angry" face and stays controlled (no
//                 peeks, no random looping — only the angry clip
//                 itself plays, exactly like any shown expression).
//                 One touch immediately reacts happy/Love and the
//                 calm Default mood is restored (the inactivity clock
//                 restarts, so anger can only return after another
//                 full angryAfterMs of no touch).
//   Priority    — user touch reaction > autonomous/bored peek; only
//                 ONE transient expression can play at a time (no
//                 overlapping mood/animation timers).
//   Watchdog    — the persistent mood state (phase + resting face +
//                 inactivity clock) is separate from the displayed
//                 temporary expression. Every transient is force-
//                 expired at its scheduled end AND at a hard cap of
//                 reactionMs + MOOD_TRANSIENT_SLACK_MS — no code path
//                 can keep a reaction on screen or restart it
//                 indefinitely (animation "completion" is time-based;
//                 there is no callback that can re-arm it).
//   Sound       — emotion-state-driven (0.7.0, extended 0.7.1, made
//                 CONTINUOUS in 0.7.2 / Fix 6): sound exists ONLY for
//                 emotions with an assigned effect. The assigned set
//                 (verified against the 25 wire names): smile+laugh ->
//                 HAPPY, love -> LOVE, stars -> WOW, angry -> ANGRY,
//                 sleepy -> SLEEPY, sneeze -> SURPRISED. Every other
//                 expression — including the resting face — is
//                 completely silent. The effect starts when the
//                 emotion becomes the displayed face and is cancelled
//                 the tick the displayed emotion changes. EVERY
//                 assigned mood REPEATS its own Grrr cycle for as long
//                 as its face stays displayed (each at its own
//                 designed interval; angry keeps its configurable
//                 angrySoundRepeatMs) — the sound CONTINUES while the
//                 emotion is shown, is never restarted per animation
//                 frame, and every cycle interval is longer than its
//                 own burst so a repetition can never truncate the
//                 previous phrase. Touch itself never sounds — a touch
//                 reaction is silent unless it displays a sounding
//                 emotion. Idle is silent beyond the displayed
//                 emotion's own cycle; nothing per animation frame.
//   Dizzy       — (0.7.2 / Fix 6) an externally driven mood override
//                 for the gyroscope rotation gesture: while active the
//                 displayed face is the dizzy face (the pack's
//                 "glitch" expression — no dedicated dizzy asset exists
//                 in the 25-expression pack; nothing was invented or
//                 overwritten) and its own rotating-style Grrr repeats.
//                 The override beats touch reactions, peeks and the
//                 persistent phase display; no transient can start
//                 under it (nothing pops back after it ends); when it
//                 ends the previous/default mood returns and that
//                 mood's own sound cycle resumes through the same
//                 display-state authority. enterDizzy/exitDizzy are
//                 called by the shell from the gyro classifier (the
//                 priority decision lives in os::decideDizzyMoodAction).
//                 Sleep, navigation away from the home face, a disabled
//                 pack or a lost gyro sensor end it immediately.
//   Glances     — (Phase 1A) occasional SUBTLE idle glances: while the
//                 engine is fully idle (no transient, calm or bored
//                 phase — never angry, never under the dizzy override)
//                 a quick look-left / look-right / look-down fires
//                 every randomized 6–14 s (MOOD_GLANCE_POOL — existing
//                 verified clips, nothing invented) for 600–900 ms and
//                 the previous resting mood returns automatically.
//                 Glances are the subtlest tier of the idle autonomy:
//                 they never interrupt a touch reaction, a preview,
//                 an angry mood or the dizzy override, never select
//                 the currently displayed expression, and never fire
//                 back-to-back with the same look.
//
// All timings live in MoodConfig (single documented table, host-
// tested, clamped by normalization) — no magic numbers elsewhere.
//
// Purity: no Arduino/ESP headers, no heap, no delay(), no RNG hard
// dependency — randomness is injected through MoodRng (firmware uses
// the hardware RNG; host tests script it deterministically). The
// engine is bounded-state (a few dozen bytes) and O(1) per tick.
// ============================================================
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace facepack {

// Approved 25-expression indexes (wire order of DASAI_EXPRESSION_NAMES).
constexpr uint8_t MOOD_EXPRESSION_COUNT = 25;
constexpr uint8_t MOOD_EXPR_DEFAULT = 0;   // "default"
constexpr uint8_t MOOD_EXPR_SMILE = 1;     // "smile"
constexpr uint8_t MOOD_EXPR_LAUGH = 2;     // "laugh"
constexpr uint8_t MOOD_EXPR_LOVE = 3;      // "love"
constexpr uint8_t MOOD_EXPR_STARS = 5;     // "stars" (the wow face)
constexpr uint8_t MOOD_EXPR_ANGRY = 6;     // "angry"
constexpr uint8_t MOOD_EXPR_SLEEPY = 8;    // "sleepy"
constexpr uint8_t MOOD_EXPR_SNEEZE = 14;   // "sneeze" (the surprised face)
// Fix 6 Dizzy mood face: the 25-expression owner pack has NO dedicated
// dizzy asset (verified against DASAI_EXPRESSION_NAMES — nothing
// guessed), so the dizzy mood reuses the existing "glitch" expression
// (17): its scrambling/breaking-apart animation reads as vertigo and
// it carries no other mood semantics. The clip data is NOT modified
// and no expression ID is invented; shown through the pack's normal
// playback path. As a plain expression (touch reaction / peek) glitch
// stays SILENT — only the dizzy STATE sounds (see moodSoundForExpression).
constexpr uint8_t MOOD_EXPR_DIZZY_FACE = 17;  // "glitch" — the dizzy face

// Hard watchdog cap: a transient may never outlive its scheduled
// duration by more than this (the scheduler tick granularity is one
// loop iteration, so a small slack keeps the legal window generous
// while still guaranteeing "returns to Default").
constexpr uint32_t MOOD_TRANSIENT_SLACK_MS = 2000;

enum class MoodPhase : uint8_t { CALM = 0, BORED, ANGRY };
enum class MoodTransient : uint8_t {
  NONE = 0,        // idle: resting (or angry) face
  TOUCH_REACT,     // user-triggered reaction (highest priority)
  AUTO_PEEK,       // autonomous/bored peek (lowest priority)
  SERIAL_PREVIEW,  // serial `face`-protocol preview (0.6.3; same
                   // transient rules as a touch reaction: one-shot,
                   // watchdog-bounded, always returns to Default)
  GLANCE           // Phase 1A idle glance: a quick subtle look-left /
                   // look-right / look-down while calm and idle (see
                   // MOOD_GLANCE_POOL below). Same one-shot,
                   // watchdog-bounded transient rules as every other
                   // transient: it NEVER interrupts a touch reaction,
                   // preview, the angry mood or the dizzy override (it
                   // can only start when the engine is fully idle),
                   // never repeats the currently displayed expression,
                   // and always returns to the previous resting mood.
};
enum class MoodSound : uint8_t {
  NONE = 0,
  HAPPY,   // light, quick, playful growl pulses (smile / laugh)
  LOVE,    // soft, slow, gentle growl pulses (love)
  ANGRY,   // short low growl burst ("ghar-ghar"), the owner-confirmed one
  WOW,     // smooth crescendo-decrescendo swell (stars)
  SURPRISED,  // sudden start, gradual fade (sneeze)
  SLEEPY,  // very soft, slow, low-frequency hum (sleepy)
  DIZZY,   // rotating-style wobble Grrr (gyro dizzy mood, 0.7.2 Fix 6)
  SOFT,    // reserved legacy member: no expression maps to it (silent)
  BLIP     // reserved legacy member: no expression maps to it (silent)
};

// One tone of a mood sound effect. Tiny own struct so this module
// stays independent of the audio HAL; the shell adapter converts to
// hal::TuneNote (same fields). `level` is the per-note intensity
// (duty-depth share 1..100; 100 = full historical drive) — it shapes
// soft/strong growls without touching the global volume setting.
struct MoodNote {
  uint16_t hz;  // 0 = silent pause
  uint16_t ms;  // window length
  uint8_t level = 100;
};

// Sound effect tables (finite, short one-shot bursts). Guaranteed by
// tests: every mood sound has 1..MOOD_SOUND_MAX_NOTES notes, total
// length <= MOOD_SOUND_MAX_MS, each hz within the AudioOutput range,
// and EVERY mood's repeat interval is longer than its own burst so a
// repetition can never truncate the previous one (the seamless-loop
// contract). 0.7.2: the burst is one phrase of the CONTINUOUS cycle;
// the repetition lives in the engine's sound cycle (moodSoundRepeatMs).
constexpr uint8_t MOOD_SOUND_MAX_NOTES = 8;
constexpr uint32_t MOOD_SOUND_MAX_MS = 900;

// Repetition floor/ceiling for every mood cycle (the buzzer-cooldown
// guard): no mood sound may repeat faster than the floor, no matter
// what a caller configures. ANGRY's configured interval is clamped to
// this band by MoodConfig::normalized(); the other moods' designed
// intervals (sound-design constants next to their tables) satisfy it
// by construction and are clamped anyway.
constexpr uint32_t MOOD_SOUND_REPEAT_FLOOR_MS = 400;
constexpr uint32_t MOOD_SOUND_REPEAT_CEILING_MS = 10000;

// Touch-reaction pool: every approved expression except the resting
// "default" face (a reaction must be visible). Reaction and autonomous
// picks additionally never equal the currently shown expression.
constexpr uint8_t MOOD_REACTION_POOL[24] = {
    1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13,
    14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24};
constexpr uint8_t MOOD_REACTION_POOL_COUNT = 24;

// Bored peek pool: "bored or sleepy" reads — sleepy / squint /
// distracted (all from the approved 25; nothing invented).
constexpr uint8_t MOOD_BORED_POOL[3] = {8, 9, 10};
constexpr uint8_t MOOD_BORED_POOL_COUNT = 3;

// Idle glance pool (Phase 1A): the three "looking around" reads of
// the approved 25 — indexes verified against DASAI_EXPRESSION_NAMES
// ("look-left" = 11, "look-right" = 12, "look-down" = 13). Existing
// verified clips are REUSED; no expression asset is added, modified
// or removed, and no expression id is invented. All three are silent
// expressions (moodSoundForExpression returns NONE for 11/12/13), so
// a glance never produces a sound and — through the existing
// display-state sound authority — only ever cancels/restores the
// resting face's own sound cycle exactly like any other transient.
constexpr uint8_t MOOD_GLANCE_POOL[3] = {11, 12, 13};
constexpr uint8_t MOOD_GLANCE_POOL_COUNT = 3;

// All timings configurable here (normalized() clamps / repairs).
struct MoodConfig {
  // Inactivity thresholds (touch resets the inactivity clock).
  uint32_t boredAfterMs = 30000;   // idle before ONE brief bored peek
  uint32_t angryAfterMs = 120000;  // idle before the annoyed/angry mood
  // First bored peek lands shortly AFTER the boredom threshold.
  uint32_t boredFirstMinMs = 2000;
  uint32_t boredFirstMaxMs = 8000;
  // Further bored peeks stay RARE (the 0.6.0 8–15 s machine is gone).
  uint32_t boredMinMs = 40000;
  uint32_t boredMaxMs = 80000;
  // Probability that an angry-mood touch reacts Love instead of Smile
  // (owner spec: "immediately show a happy or Love reaction").
  uint8_t loveChancePercent = 30;
  // Touch reaction display duration (exactly one expression per touch).
  uint32_t reactionMs = 2000;
  // Serial preview display duration (0.6.3). The legacy serial emotion
  // /action words map onto approved pack expressions; each is shown
  // for this window (watchdog-bounded like every transient) and the
  // resting Default face returns automatically afterwards.
  uint32_t serialPreviewMs = 4000;
  // Autonomous peek scheduling window (calm phase): the resting face
  // stays dominant — "occasionally", never a slideshow.
  uint32_t autoMinMs = 30000;
  uint32_t autoMaxMs = 55000;
  // Autonomous expression display duration (spec: ~2-4 s).
  uint32_t showMinMs = 2000;
  uint32_t showMaxMs = 4000;
  // ---- Phase 1A idle glances (subtle, brief, randomized) ----
  // Glance scheduling window: while the engine is eligible (fully
  // idle, calm or bored — never angry, never under the dizzy
  // override) one subtle glance fires every glanceMinMs..glanceMaxMs.
  // Deliberately more frequent but far shorter than the autonomous
  // peek window above (the peek stays the "bigger moment").
  uint32_t glanceMinMs = 6000;
  uint32_t glanceMaxMs = 14000;
  // Glance display duration: a quick look, then the previous resting
  // mood returns automatically (the standard transient expiry).
  uint32_t glanceShowMinMs = 600;
  uint32_t glanceShowMaxMs = 900;
  // One short growl when the angry mood first kicks in (idle stays
  // silent otherwise; reaction sounds always fire).
  bool soundOnAngryEntry = true;
  // 0.7.0/0.7.1 emotion-sound update: repetition interval of the
  // ANGRY sound cycle (the owner-confirmed behavior). 0.7.2 (Fix 6):
  // EVERY assigned mood repeats its own Grrr cycle while its face is
  // displayed — the other moods use their designed fixed intervals
  // (constants next to their pattern tables in mood_engine.cpp),
  // ANGRY keeps this configurable interval. Every interval (this one
  // and the designed ones) is clamped to
  // [MOOD_SOUND_REPEAT_FLOOR_MS, MOOD_SOUND_REPEAT_CEILING_MS], and
  // each mood's interval is longer than its own burst, so repetitions
  // are seamless: the burst ends, a breath of silence follows, the
  // next phrase starts — the sound CONTINUES while the face stays,
  // stops the tick it changes, and is never restarted per frame.
  uint32_t angrySoundRepeatMs = 1800;

  // Returns a repaired copy: min<=max windows swapped where needed,
  // angryAfterMs kept strictly above boredAfterMs, love chance 0..100,
  // reaction/preview/show windows clamped to sane floors/ceilings,
  // the Phase 1A glance windows swapped/clamped the same way, and the
  // sound-repeat interval clamped to its cooldown floor.
  static MoodConfig normalized(const MoodConfig& c);
};

// Injected randomness (firmware: hardware RNG; host tests: scripted).
class MoodRng {
 public:
  virtual ~MoodRng() {}
  virtual uint32_t next() = 0;  // full 32-bit range
};

// Mood events the shell turns into buzzer effects (non-blocking).
// 0.7.0: play() starts ONE finite burst of the emotion's assigned
// effect; cancel() stops the pending schedule (further burst notes /
// repetitions) the moment the displayed emotion changes. The default
// cancel() keeps custom hooks compatible (no pending audio to stop).
class MoodSoundHook {
 public:
  virtual ~MoodSoundHook() {}
  virtual void play(MoodSound s, uint32_t now) = 0;
  virtual void cancel(uint32_t now) { (void)now; }
};

// Sound assignment per approved expression (0.7.1 emotion-driven
// policy): ONLY emotions with an assigned effect sound; every other
// expression — including the resting face — is completely silent.
// Assigned set (verified wire names): smile + laugh -> HAPPY,
// love -> LOVE, stars -> WOW, angry -> ANGRY, sleepy -> SLEEPY,
// sneeze -> SURPRISED. Touch alone can therefore never produce a
// buzzer sound: a touch that reacts to a silent emotion stays silent,
// and a touch that displays a sounding emotion starts that emotion's
// own sound cycle. The dizzy mood is NOT part of this table: its
// sound comes from the dizzy STATE (the engine plays MoodSound::DIZZY
// while dizzyActive()), so the glitch face stays silent whenever it
// is shown as an ordinary expression.
MoodSound moodSoundForExpression(uint8_t idx);

// Finite one-shot effect table for a mood sound (count >= 1 for every
// sound != NONE; never returns null when *count > 0).
const MoodNote* moodSoundTune(MoodSound s, uint8_t* count);

// Repetition policy per mood sound (0.7.2 Fix 6 — continuous Grrr):
// EVERY assigned mood repeats its own cycle while its face stays
// displayed. ANGRY repeats at MoodConfig::angrySoundRepeatMs (the
// owner-confirmed configurable behavior); the other moods repeat at
// their designed intervals (HAPPY light/quick, LOVE slow, WOW swell,
// SURPRISED burst-fade, SLEEPY slowest, DIZZY wobble). All intervals
// are clamped to [MOOD_SOUND_REPEAT_FLOOR_MS,
// MOOD_SOUND_REPEAT_CEILING_MS] and each is longer than its own burst
// so repetitions are seamless and can never truncate a phrase.
// Returns 0 only for sounds with no effect table (NONE / the reserved
// legacy members).
uint32_t moodSoundRepeatMs(MoodSound s, const MoodConfig& cfg);

class MoodEngine {
 public:
  // (Re)start: calm phase, resting face shown, touch clock armed now.
  // A fresh enable always starts on the resting expression (factory
  // resting = "default", index 0 — the spec's Default face).
  void begin(uint32_t now, uint8_t restingIndex);

  void setRng(MoodRng* rng) { rng_ = rng; }          // null = fallback
  void setSoundHook(MoodSoundHook* hook) { hook_ = hook; }
  void setConfig(const MoodConfig& cfg) { cfg_ = MoodConfig::normalized(cfg); }
  const MoodConfig& config() const { return cfg_; }

  // Change the resting expression (website facePack.index / serial
  // emotion words — 0.6.4 removed the on-device selector app).
  // Cancels any transient so the new selection is visible immediately.
  void setResting(uint8_t idx, uint32_t now);

  // A valid user touch (HOME tap / deliberate long contact). Chooses
  // ONE reaction, resets the inactivity clock, reschedules autonomy.
  // Highest priority: replaces any in-flight transient immediately.
  void onTouch(uint32_t now);

  // 0.6.3 serial preview: show ONE approved expression (the legacy
  // serial emotion/action words map onto it) for serialPreviewMs,
  // then the resting Default face returns automatically. Same
  // one-shot, watchdog-bounded transient rules as a touch reaction —
  // a serial command can never latch a permanent expression. Resets
  // the inactivity clock (serial is user activity). Invalid indexes
  // are a no-op (fail closed).
  void preview(uint8_t idx, uint32_t now);

  // 0.6.3 serial `auto`/`wake`: end any transient now so the resting
  // Default face is shown again (the peek schedule re-arms).
  void returnToDefault(uint32_t now);

  // ---- 0.7.2 (Fix 6) gyroscope Dizzy mood override ----
  // enterDizzy: the dizzy face (MOOD_EXPR_DIZZY_FACE, the pack's
  // "glitch" expression) becomes the displayed expression and the
  // engine's display-state sound cycle plays the DIZZY rotating Grrr
  // until the override ends. The persistent mood state (phase, resting
  // selection, inactivity clock) is NOT touched — on exit the
  // previous/default mood returns unchanged (the controlled
  // transition). Any live transient (touch reaction / peek / preview)
  // is dropped cleanly at entry: nothing may keep playing under the
  // override and pop back after it ends. Repeat calls are a no-op.
  // exitDizzy: clears the override; the next tick's display-state
  // authority stops the DIZZY sound and starts/restores whatever the
  // persistent state now displays. Idempotent; safe at any time.
  void enterDizzy(uint32_t now);
  void exitDizzy(uint32_t now);
  bool dizzyActive() const { return dizzyActive_; }

  // Advance the mood state machine (called every loop/render tick).
  // O(1), no blocking, no allocation.
  void tick(uint32_t now);

  // 0.6.2 player-recovery hook: unconditionally drop any transient so
  // the resting face becomes the shown expression again on the next
  // currentExpression() call. Used ONLY by the pack supervisor when a
  // clip failed to start or decode — the safe recovery target is the
  // resting (Default) face, never a mid-playback random expression.
  // Does not touch the inactivity clock: boredom/anger re-enter via
  // the normal recomputePhase_ on the following tick.
  void forceResting(uint32_t now);

  // ---- introspection (host tests + boot report) ----
  // The expression that should be on screen right now.
  uint8_t currentExpression() const;
  uint8_t restingIndex() const { return restingIndex_; }
  MoodPhase phase() const { return phase_; }
  MoodTransient transient() const { return transient_; }
  bool idle() const { return transient_ == MoodTransient::NONE; }
  uint8_t lastShownExpression() const { return lastShownExpr_; }
  uint32_t nextPeekAt() const { return nextPeekAt_; }
  // Phase 1A: scheduled time of the next idle glance (0 = armed by
  // begin/schedule; introspection for host tests and diagnostics).
  uint32_t nextGlanceAt() const { return nextGlanceAt_; }
  // Milliseconds the serial preview still has left (0 when the active
  // transient is not a serial preview).
  uint32_t previewRemainMs(uint32_t now) const;
  // Milliseconds since the last touch (wrap-safe unsigned math).
  uint32_t inactivityMs(uint32_t now) const { return now - lastTouchMs_; }
  // True while a touch reaction is legally on screen (watchdog-aware):
  // transient == TOUCH_REACT and now has not passed the hard cap.
  bool touchReactionActive(uint32_t now) const;
  // 0.6.2 watchdog introspection (serial `face` report + host tests):
  // scheduled end of the active transient and the hard watchdog
  // deadline (scheduled end + MOOD_TRANSIENT_SLACK_MS). Both are only
  // meaningful while transient() != NONE.
  uint32_t transientUntilMs() const { return transUntil_; }
  uint32_t watchdogDeadlineMs() const {
    return transUntil_ + MOOD_TRANSIENT_SLACK_MS;
  }
  bool transientActive() const {
    return transient_ != MoodTransient::NONE;
  }

 private:
  void startTransient_(MoodTransient kind, uint8_t expr, uint32_t now,
                       uint32_t durationMs);
  void endTransient_(uint32_t now);
  void scheduleNextPeek_(uint32_t now, bool firstBored);
  // Phase 1A: re-arm the glance schedule (now + randomized glance
  // window). Called wherever the transient/interaction state resets
  // (the same sites as scheduleNextPeek_) so a glance can never fire
  // immediately after a user interaction or another transient ends.
  void scheduleNextGlance_(uint32_t now);
  void recomputePhase_(uint32_t now);
  void serviceEmotionSound_(uint32_t now);
  uint8_t pickFromPool_(const uint8_t* pool, uint8_t count);
  uint32_t randRange_(uint32_t minMs, uint32_t maxMs);
  uint32_t draw_();
  bool percentDraw_(uint8_t percent);

  MoodConfig cfg_{};
  MoodRng* rng_ = nullptr;       // null -> deterministic fallback
  MoodSoundHook* hook_ = nullptr;
  uint8_t restingIndex_ = 0;
  uint8_t lastShownExpr_ = 0;
  MoodPhase phase_ = MoodPhase::CALM;
  MoodTransient transient_ = MoodTransient::NONE;
  uint8_t transExpr_ = 0;
  uint32_t transUntil_ = 0;      // scheduled end (watchdog: + slack)
  uint32_t lastTouchMs_ = 0;
  uint32_t nextPeekAt_ = 0;
  // Phase 1A idle-glance schedule (independent of nextPeekAt_; the
  // two schedulers never stack: only one transient starts per tick).
  uint32_t nextGlanceAt_ = 0;
  // 0.7.0 emotion-sound cycle state (tick() is the single sound
  // authority — nothing else calls the hook).
  bool soundActive_ = false;     // a sounding emotion is displayed
  MoodSound soundKind_ = MoodSound::NONE;
  uint32_t soundRepeatMs_ = 0;   // active cycle's repeat interval (0 = one-shot)
  uint32_t nextSoundAt_ = 0;     // next repetition (burst start + interval)
  // 0.7.2 (Fix 6) externally driven dizzy override (see enterDizzy).
  bool dizzyActive_ = false;
  uint32_t fbState_ = 1;         // fallback xorshift state (nonzero)
};

// 0.6.2 — per-contact touch dedup (pure, host-testable).
//
// WHY THIS EXISTS: on the shell's HOME screen the touch decoder emits
// PRESS at contact start and TAP at release. Both must map to AT MOST
// ONE mood reaction per physical contact, otherwise:
//   - a momentary TTP223 produces PRESS + TAP for every tap and the
//     mood would fire two reactions back-to-back, and
//   - the deliberate long-contact reaction (fired mid-press) would be
//     stacked with the reaction of the same press's TAP.
// Counting confirmed contacts and remembering whether the OPEN
// contact already reacted makes the policy "one touch = one reaction"
// exact and testable for BOTH sensor wirings (momentary and toggle-
// latch TTP223): a contact that only ever produces PRESS (toggle latch
// waiting for the next touch to release) reacts exactly once, at
// PRESS time. A TAP that arrives with NO contact open (its PRESS was
// consumed by a screen transition) still reacts — every valid touch
// must react; the conservative miss would show up on hardware as
// "sometimes the reaction does not play".
class MoodTouchGate {
 public:
  // A new confirmed contact began (shell PRESS event).
  void onContactStart() {
    contactOpen_ = true;
    reactedThisContact_ = false;
    contactSeq_++;
  }
  // True when this contact (or an orphan TAP with no open contact)
  // has not produced its reaction yet.
  bool shouldReact() const {
    return !contactOpen_ || !reactedThisContact_;
  }
  // Record that the current contact produced its one reaction.
  void markReacted() {
    reactedThisContact_ = true;
    if (!contactOpen_) contactSeq_++;  // orphan TAP: own contact slot
  }
  // Introspection (tests / serial report).
  uint32_t contactSeq() const { return contactSeq_; }

 private:
  bool contactOpen_ = false;    // PRESS seen, release not yet handled
  bool reactedThisContact_ = false;
  uint32_t contactSeq_ = 0;     // confirmed contacts (diagnostics)
};

}  // namespace facepack
