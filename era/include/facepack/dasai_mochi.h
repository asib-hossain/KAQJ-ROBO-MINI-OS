// ============================================================
// dasai_mochi.h — Dasai Mochi face pack (0.5.0, additive)
//
// An OPTIONAL face pack: exactly 25 owner-selected animated
// expressions from the owner-supplied "The Mochi Studio" export,
// played by a small non-blocking decoder instead of the Era face
// engine when enabled. The Era face engine is NOT replaced or
// modified: it keeps ticking underneath, and the pack only overlays
// the HOME screen visuals. Switching the pack off restores the
// original Era face (emotions, reactions, auto sequence) untouched.
//
// Display policy (0.6.1; 0.6.4 revision): the HOME face is the PURE
// animation — the full 128x64 area, no expression-name band, no
// text overlay of any kind. Readable expression names exist only in
// the wire vocabulary (website/serial selection lists); the
// on-device Faces selector app was removed in 0.6.4 with the
// duplicate face menu rows.
//
// Frame format (preserved from the original artwork):
//   each frame = sequence of [skip n][write m][m XOR-bytes] runs
//   over a 1024-byte (128x64/8) framebuffer; frames are XOR deltas
//   and frame 0 applies onto a zeroed buffer. Every clip replays:
//   zero buffer -> frame 0..N-1 at 100 ms/frame -> repeat, exactly
//   like the original player.
//
// Everything here is pure and host-testable: no Arduino/ESP headers,
// no dynamic allocation, one static 1024-byte staging buffer per
// player. Decode is bounds-checked and fails closed (an out-of-range
// run aborts playback; host tests prove all 25 clips decode clean).
// ============================================================
#pragma once

#include <stddef.h>
#include <stdint.h>

#include <Adafruit_GFX.h>

#include "facepack/mood_engine.h"

namespace facepack {

// Exactly 25 — the owner-selected subset. Do not add the 5 omitted
// expressions back.
constexpr uint8_t DASAI_EXPRESSION_COUNT = 25;
constexpr uint16_t DASAI_FRAME_BUFFER_BYTES = 1024;  // 128 * 64 / 8

// Wire names (website config schema `facePack.expression`), in the
// owner-defined order (index 0..24). Mirrored by
// lib/device/era-config.ts; both sides' tests assert the same list.
extern const char* const DASAI_EXPRESSION_NAMES[DASAI_EXPRESSION_COUNT];

struct DasaiClip {
  const uint8_t* data;    // compressed frame runs (flash .rodata)
  const uint16_t* offs;   // frames + 1 offsets; offs[last] == data size
                          // (uint16_t since the P1 flash optimization:
                          //  every clip payload stays below 64 KiB —
                          //  largest shipped clip is 31,664 bytes;
                          //  dasai_mochi_data.cpp static_asserts it and
                          //  scripts/gen_dasai_data.py enforces it on
                          //  future regenerations)
  uint16_t frames;        // frame count
  uint16_t delayMs;       // per-frame display time (original: 100)
  bool pingPong;          // preserved flag; false for all 25 clips
};

extern const DasaiClip DASAI_CLIPS[DASAI_EXPRESSION_COUNT];

// Wire name -> index (DASAI_EXPRESSION_COUNT when unknown). Exact
// lowercase match, same convention as net::eraFacePackIndex().
uint8_t dasaiExpressionIndex(const char* name);

// Non-blocking clip player (host-testable core; no Arduino calls).
class DasaiPlayer {
 public:
  // Decode one frame's runs into buf (1024 bytes). Pure/static so the
  // host tests can drive it directly. Returns false on any anomaly
  // (offset out of range, run overflows the buffer, underrun): the
  // buffer content is then unspecified and the caller must stop.
  static bool applyFrame(const DasaiClip& clip, uint16_t frame,
                         uint8_t* buf);

  // Start playing clip index (0..DASAI_EXPRESSION_COUNT-1): zero the
  // buffer, decode frame 0, arm the first frame window. An invalid
  // index is a no-op (player stays stopped) — fail closed.
  void start(uint8_t clipIndex, uint32_t now);
  void stop();

  // Advance playback when the current frame window elapsed. Never
  // blocks, never allocates; at most one frame decode per call.
  void tick(uint32_t now);

  bool running() const { return clip_ != nullptr; }
  uint8_t clipIndex() const { return clipIndex_; }
  uint16_t frame() const { return frame_; }
  uint32_t nextFrameAt() const { return frameUntil_; }
  const uint8_t* buffer() const { return buf_; }

 private:
  bool decodeCurrent_();  // applies frame_ into buf_ (fail-closed)

  uint8_t buf_[DASAI_FRAME_BUFFER_BYTES] = {0};
  const DasaiClip* clip_ = nullptr;
  uint8_t clipIndex_ = 0;
  uint16_t frame_ = 0;
  uint32_t frameUntil_ = 0;
};

// ---------------- OS glue (shell-level pack state) ----------------
// The pack state mirrors shell.settings.facePack* — settings remain
// the single source of truth (last writer wins across the settings
// store, the serial wire commands and the website sync).
//
// 0.6.2 DISPLAY OWNERSHIP CONTRACT: while the pack is enabled it is
// the ONE owner of the HOME face area. facepack::draw() paints the
// complete 128x64 frame (background AND set bits — the artwork owns
// every pixel), the shell gates the original Era face renderer off
// while the pack owns the screen, and a stopped player NEVER falls
// back to the Era engine: a bounded supervisor recovers to Default or
// latches a visible internal error state. No caption band, no name
// overlay, no UI over the animation — names exist only in the wire
// vocabulary (website/serial selection lists).

// Enable/disable + select. `expressionIndex` is the pack's RESTING
// expression (what is shown when calm; factory = "default", index 0).
// A change of state or expression resets the mood system and restarts
// the player (fresh animation from frame 0) and clears any error
// latch; re-saving the SAME selection never disturbs the running mood
// timers. index must be < DASAI_EXPRESSION_COUNT; out-of-range
// disables (fail closed).
void configure(bool enabled, uint8_t expressionIndex, uint32_t now);

// True while the pack setting is enabled (the pack owns the HOME face
// area, even while the supervisor recovers a failed clip). 0.6.2:
// ownership no longer depends on the player running — a stopped
// player must never silently hand the screen back to the Era engine.
bool active();
uint8_t expressionIndex();  // resting selection (valid while active())
// The expression currently on screen (mood engine: resting face,
// touch reaction, autonomous peek or angry mood).
uint8_t currentExpression();

// Advance the mood engine + player (HOME render cadence). Cheap:
// one frame decode per 100 ms at most, a few hundred byte XORs each —
// microseconds. The bounded pack supervisor (below) recovers a
// stopped player to the resting face; repeated failure latches a
// visible error state instead of restarting forever.
void tick(uint32_t now);

// Paint the CURRENT animation frame as the complete 128x64 HOME face.
// 0.6.2: the frame REPLACES the whole framebuffer (clear + bitmap),
// so the artwork owns every pixel — no Era-face bleed-through, no
// caption band, no overlay text, no other UI over the animation.
// While the error latch is active a static internal error pattern is
// painted instead (visible recovery state; still no Era fallback).
// No-op when inactive.
//
// Phase 1A eye-follow: the frame is painted at the cosmetic X offset
// set by setEyeOffsetPx() (a 1-2 pixel horizontal translation; the
// vacated edge columns stay black — the artwork shifts as a whole,
// nothing is scaled or redrawn). The offset is applied ONLY on this
// HOME face path and is forced to 0 while the dizzy override owns
// the face or the pack supervisor has latched the error state (the
// Phase 1A freeze contract). The animation frames themselves are
// untouched — the clip data is never modified.
void draw(Adafruit_GFX& gfx);

// ---- Phase 1A cosmetic gyroscope eye-follow (render plumbing) ----
// The shell computes the offset with the pure facepack::EyeFollow
// mapper (fed from the gyro driver's read-only last-sample copy) and
// hands the RESULT here as a plain value — the face pack never talks
// to the gyro and the cosmetic channel can never produce navigation
// events. px is clamped into [-2, +2] (the Phase 1A maximum);
// anything else is a caller bug clamped away. The offset is applied
// by draw() only when eligible (never while dizzy or error-latched).
void setEyeOffsetPx(int8_t px);
int8_t eyeOffsetPx();  // introspection (diagnostics / host tests)

// ---- 0.6.0 Era Pet Mood System (pack-on behavior) ----

// A valid user touch on the HOME screen (tap or deliberate long
// contact). Fires a mood reaction (one random approved expression for
// reactionMs), resets the inactivity clock and interrupts any
// autonomous peek. No-op when the pack is disabled.
void onTouch(uint32_t now);

// 0.6.3 serial surface: show ONE approved expression for a bounded
// preview window (the legacy serial emotion/action words map onto it)
// and return to Default automatically. `auto`/`wake` map to
// returnToDefault(). Both are no-ops when the pack is disabled or the
// index is invalid (fail closed).
bool preview(uint8_t idx, uint32_t now);
void returnToDefault(uint32_t now);

// ---- 0.7.2 (Fix 6) gyroscope Dizzy mood (shell-driven) ----
// The shell's gyro rotation-gesture classifier (os::decideDizzyMoodAction
// priority decision) calls these. While active, the dizzy face (the
// pack's "glitch" expression, 17) is displayed and its rotating-style
// Grrr repeats; when it ends, the previous/default mood returns and
// its own sound behavior resumes. No-ops when the pack is disabled.
// dizzyActive() reports whether the override currently owns the face.
void enterDizzy(uint32_t now);
void exitDizzy(uint32_t now);
bool dizzyActive();

// Mood engine plumbing (call once at boot, before first configure()).
// rng: randomness source (firmware passes the hardware RNG; null
// selects the deterministic fallback). hook: receives short one-shot
// sound requests for reaction/mood events (null = silent).
void setMoodRng(MoodRng* rng);
void setMoodSoundHook(MoodSoundHook* hook);
// Runtime-adjustable mood timings (normalized on set; see MoodConfig).
void setMoodConfig(const MoodConfig& cfg);
MoodConfig moodConfig();

// Introspection for tests / boot report.
MoodPhase moodPhase();
MoodTransient moodTransient();

// Title-cased display name of an approved expression wire name
// ("look-left" -> "Look Left", "default" -> "Default"). Writes at most
// cap-1 chars + NUL; idx out of range -> empty string. Used ONLY by
// the wire vocabulary surfaces (serial reports) — never drawn over
// the HOME face.
void expressionDisplayName(uint8_t idx, char* out, size_t cap);

// ---------------- 0.6.2 bounded playback supervisor ----------------
// The clip player fails closed (a bad frame stops playback). The old
// self-heal restarted the current clip on every tick — an infinite
// restart loop for corrupt data, and (before 0.6.1) a stopped player
// silently handed the HOME screen back to the Era face engine. The
// supervisor replaces both with one bounded, testable policy:
//   1st failure  -> drop the transient, restart the RESTING clip
//                   (Default recovery) after a short backoff;
//   2nd failure  -> latch the error state (draw() paints a static
//                   internal error pattern — display ownership stays
//                   with the pack, never the Era engine) and keep
//                   retrying the resting clip on a slow fixed cadence;
//   any success  -> clear the failure streak and the latch.
// Every counter is surfaced through faceDiagnostics() for the serial
// `face` report and the host tests.
class PackSupervisor {
 public:
  enum class Action : uint8_t {
    NONE = 0,              // backoff active — keep showing last state
    FORCE_RESTING_RETRY    // drop transient + restart the resting clip
  };
  struct State {
    uint8_t failStreak = 0;      // consecutive failed starts/decodes
    bool errorLatch = false;     // visible error state active
    uint32_t nextRetryAt = 0;    // earliest next recovery attempt
    uint32_t failedStarts = 0;   // lifetime failure count
    uint32_t recoveries = 0;     // lifetime successful recoveries
  };
  // Backoff after a first failure and the slow retry cadence while
  // latched (all host-test constants; firmware never busy-loops).
  static constexpr uint32_t RETRY_BACKOFF_MS = 1000;
  static constexpr uint32_t ERROR_RETRY_MS = 5000;
  static constexpr uint8_t FAIL_STREAK_LATCH = 2;

  // Player was detected stopped at `now`. Returns the action the glue
  // must apply. Pure and deterministic (host tests drive it directly).
  static Action onPlayerStopped(State& st, uint32_t now);
  // A clip started (or recovered) successfully.
  static void onPlayerStarted(State& st);
};

// ---------------- 0.6.2 serial diagnostics (command: face) ---------
enum class PackError : uint8_t {
  NONE = 0,
  START_FAILED = 1,   // start() rejected an invalid clip or bad frame 0
  DECODE_FAILED = 2,  // a frame failed to decode mid-playback
  ERROR_LATCH = 3     // supervisor latched the visible error state
};

struct PackDiagnostics {
  // pack / player
  bool enabled = false;
  bool playerRunning = false;
  bool errorLatch = false;
  uint8_t shownExpr = 0;      // expression the player is fed
  uint8_t animId = 0xFF;      // playing clip index (0xFF = none)
  uint16_t frameIndex = 0;
  uint16_t frameCount = 0;
  uint32_t frameMs = 0;       // per-frame display time of the clip
  // mood engine
  uint8_t moodPhase = 0;      // MoodPhase
  uint8_t moodTransient = 0;  // MoodTransient
  uint32_t transientRemainMs = 0;   // scheduled end - now (0 if idle)
  bool watchdogArmed = false;       // transient active (hard cap armed)
  uint32_t watchdogRemainMs = 0;    // hard-cap deadline - now (0 if idle)
  // supervisor / recovery
  uint32_t failedStarts = 0;
  uint32_t recoveries = 0;
  uint32_t watchdogRecoveries = 0;  // recoveries that dropped a live
                                    // transient (stuck-display rescues)
  uint8_t lastError = 0;      // PackError
  // touch gate
  uint32_t contacts = 0;      // confirmed contacts seen by the gate
};

// Fill `out` with the current pack + mood + supervisor state. `now` is
// the caller's millis() so remainders are computed consistently.
void faceDiagnostics(PackDiagnostics* out, uint32_t now);

// Static error pattern painted by draw() while the supervisor has
// latched (visible internal error state; no text, no Era fallback).
void drawErrorPattern(Adafruit_GFX& gfx);

}  // namespace facepack
