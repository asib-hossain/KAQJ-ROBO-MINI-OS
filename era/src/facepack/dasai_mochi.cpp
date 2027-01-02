// ============================================================
// dasai_mochi.cpp — face pack decoder + OS glue (0.6.2)
//
// Faithful non-blocking port of the original sketch's playback:
//   dasaiApply():  [skip n][write m][m XOR-bytes] runs over 1024 bytes
//   dasaiPlay():   zero buffer -> frames 0..N-1 -> repeat
// Differences by design (0.5.0 requirements, kept):
//   - no delay(): frame windows are timestamped, advanced from the
//     OS loop (touch response time is unaffected)
//   - bounds-checked decode (the original trusted the data) — an
//     out-of-range run stops the player instead of corrupting memory
//   - no original demo behaviors (random mood picker, idle shuffles,
//     OptoEye boot logo): Era's own personality stays in charge
//
// 0.6.0 — Era Pet Mood System: a pure MoodEngine (mood_engine.h)
// decides which approved expression is shown: the resting face when
// calm, one random non-repeating reaction per touch, occasional bored
// / autonomous peeks that always return to the resting face, and the
// annoyed mood after long inactivity.
//
// 0.6.1 — owner fixes: no caption band on HOME; mood watchdog.
//
// 0.6.2 — the two hardware-confirmed regressions, fixed at the root:
//   BUG 1 (text over the face): draw() is the ONLY pack paint path and
//     paints exactly one full-frame image — fillScreen(0) + the frame
//     bitmap — so the artwork owns every pixel of the 128x64 area.
//     drawNameBand() and the name-band state are DELETED (expression
//     names live only in the wire vocabulary selection lists).
//   BUG 2 (unreliable playback): the old render stack let the Era face
//     engine keep clearing + drawing the framebuffer under the pack's
//     drawBitmap (which paints only set bits), so the Era face bled
//     through every 0-bit of the artwork and kept animating under it.
//     Now the pack OWNS the display while enabled (active() == pack
//     setting; the shell gates the Era renderer off), the frame is
//     painted background-and-all, and a bounded PackSupervisor
//     recovers a stopped player to the resting Default face — or
//     latches a visible internal error pattern — instead of silently
//     switching engines or restarting an animation forever.
// ============================================================
#include "facepack/dasai_mochi.h"

#include <string.h>

namespace facepack {

namespace {

// OS-level pack state (mirrors shell.settings.facePack*).
bool g_enabled = false;
uint8_t g_index = 0;
DasaiPlayer g_player;

// 0.6.x mood system state (pack-on behavior).
MoodEngine g_mood;
uint8_t g_drawnExpr = 0xFF;  // expression the player is currently fed
uint32_t g_now = 0;          // last tick(now) timestamp (draw() reads it;
                             // render always ticks immediately before draw)

// 0.6.2 bounded playback supervisor + diagnostics.
PackSupervisor::State g_super;
PackError g_lastError = PackError::NONE;
uint32_t g_watchdogRecoveries = 0;

// Phase 1A cosmetic eye-follow: the horizontal pixel offset the shell
// hands in (already computed by the pure EyeFollow mapper from the
// gyro driver's read-only sample copy; clamped to the Phase 1A
// [-2, +2] maximum here). Applied by draw() ONLY when eligible —
// forced to 0 while dizzy or error-latched (freeze contract).
int8_t g_eyeOffsetPx = 0;

// startClip_: attempt to start a clip with exact supervisor + error
// bookkeeping. Returns true when the player is running afterwards.
bool startClip_(uint8_t expr, uint32_t now) {
  g_player.start(expr, now);
  if (g_player.running()) {
    PackSupervisor::onPlayerStarted(g_super);
    g_lastError = PackError::NONE;
    return true;
  }
  // start() rejected the request: an out-of-range expression id is a
  // caller bug (the mood engine only emits valid ids); anything else
  // is bad frame data (fail-closed decode of frame 0).
  g_lastError = (expr >= DASAI_EXPRESSION_COUNT)
                    ? PackError::START_FAILED
                    : PackError::DECODE_FAILED;
  return false;
}

}  // namespace

// Defined in dasai_mochi_data.cpp (generated, byte-exact artwork).
// DASAI_CLIPS / DASAI_EXPRESSION_NAMES live there.

uint8_t dasaiExpressionIndex(const char* name) {
  if (name == nullptr) return DASAI_EXPRESSION_COUNT;
  for (uint8_t i = 0; i < DASAI_EXPRESSION_COUNT; i++) {
    if (strcmp(DASAI_EXPRESSION_NAMES[i], name) == 0) return i;
  }
  return DASAI_EXPRESSION_COUNT;
}

// ---------------- pure decoder ----------------

bool DasaiPlayer::applyFrame(const DasaiClip& clip, uint16_t frame,
                             uint8_t* buf) {
  if (clip.offs == nullptr || clip.data == nullptr) return false;
  if (frame >= clip.frames) return false;
  // The offsets table has frames + 1 entries and offs[frames] is the
  // total compressed size — use it as the clip's own end-of-data bound.
  // The absolute cap catches a corrupt table (a wild end must never
  // walk outside the clip's flash region at runtime).
  const uint32_t dataSize = clip.offs[clip.frames];
  const uint32_t start = clip.offs[frame];
  const uint32_t end = clip.offs[frame + 1];
  if (start >= end || end > dataSize) return false;
  if (end > DASAI_FRAME_BUFFER_BYTES * 64) return false;  // 64 KiB sanity cap

  uint16_t pos = 0;
  const uint8_t* p = clip.data + start;
  const uint8_t* e = clip.data + end;
  while (p < e) {
    if (pos >= DASAI_FRAME_BUFFER_BYTES) return false;
    const uint16_t skip = *p++;
    const uint16_t count = *p++;
    pos += skip;
    if (pos > DASAI_FRAME_BUFFER_BYTES) return false;
    for (uint16_t i = 0; i < count; i++) {
      if (p >= e) return false;         // run underrun
      if (pos >= DASAI_FRAME_BUFFER_BYTES) return false;  // write overflow
      buf[pos++] ^= *p++;
    }
  }
  return true;
}

void DasaiPlayer::start(uint8_t clipIndex, uint32_t now) {
  if (clipIndex >= DASAI_EXPRESSION_COUNT) {
    stop();
    return;
  }
  clipIndex_ = clipIndex;
  clip_ = &DASAI_CLIPS[clipIndex];
  frame_ = 0;
  memset(buf_, 0, sizeof(buf_));
  if (!decodeCurrent_()) {
    stop();  // fail closed: bad frame data never blocks or corrupts
    return;
  }
  frameUntil_ = now + clip_->delayMs;
}

void DasaiPlayer::stop() {
  clip_ = nullptr;
  frame_ = 0;
}

bool DasaiPlayer::decodeCurrent_() {
  if (clip_ == nullptr) return false;
  return applyFrame(*clip_, frame_, buf_);
}

void DasaiPlayer::tick(uint32_t now) {
  if (clip_ == nullptr) return;
  if ((int32_t)(now - frameUntil_) < 0) return;  // frame still showing
  frame_++;
  if (frame_ >= clip_->frames) {
    // Loop exactly like the original player: zero the buffer, replay
    // from frame 0 (frames are deltas against the zeroed buffer).
    frame_ = 0;
    memset(buf_, 0, sizeof(buf_));
  }
  if (!decodeCurrent_()) {
    stop();
    return;
  }
  frameUntil_ = now + clip_->delayMs;
}

// ---------------- 0.6.2 bounded playback supervisor ----------------

PackSupervisor::Action PackSupervisor::onPlayerStopped(State& st,
                                                       uint32_t now) {
  st.failedStarts++;
  if (st.errorLatch) {
    // Latched: keep retrying the resting clip on the slow fixed
    // cadence. Bounded work, never a fast restart loop.
    if ((int32_t)(now - st.nextRetryAt) < 0) return Action::NONE;
    st.nextRetryAt = now + ERROR_RETRY_MS;
    return Action::FORCE_RESTING_RETRY;
  }
  st.failStreak++;
  if (st.failStreak >= FAIL_STREAK_LATCH) {
    // Second consecutive failure: latch the visible error state and
    // drop to the slow retry cadence.
    st.errorLatch = true;
    st.nextRetryAt = now + ERROR_RETRY_MS;
    return Action::FORCE_RESTING_RETRY;
  }
  // First failure: one immediate Default-recovery attempt, then a
  // short backoff before any further action.
  st.nextRetryAt = now + RETRY_BACKOFF_MS;
  return Action::FORCE_RESTING_RETRY;
}

void PackSupervisor::onPlayerStarted(State& st) {
  st.failStreak = 0;
  st.errorLatch = false;
  st.nextRetryAt = 0;
  st.recoveries++;
}

// ---------------- OS glue ----------------

void configure(bool enabled, uint8_t expressionIndex, uint32_t now) {
  if (!enabled || expressionIndex >= DASAI_EXPRESSION_COUNT) {
    // Disabled or invalid selection (fail closed).
    g_enabled = false;
    g_index = 0;
    g_player.stop();
    g_drawnExpr = 0xFF;
    g_super = PackSupervisor::State{};
    g_lastError = PackError::NONE;
    return;
  }
  const bool freshEnable = !g_enabled;
  const bool changed = freshEnable || g_index != expressionIndex;
  g_enabled = true;
  g_index = expressionIndex;
  if (freshEnable) {
    // Fresh Mochi experience: calm, resting face, touch clock armed;
    // any previous error latch is cleared by the fresh state.
    g_super = PackSupervisor::State{};
    g_lastError = PackError::NONE;
    g_mood.begin(now, g_index);
  } else if (changed) {
    // New resting selection: visible immediately (transient canceled);
    // the new clip gets a clean supervisor slate. A dizzy override
    // also ends here — a deliberate wire-side selection outranks the
    // override (selection priority), and the new resting face must be
    // visible at once.
    g_super = PackSupervisor::State{};
    g_lastError = PackError::NONE;
    g_mood.exitDizzy(now);
    g_mood.setResting(g_index, now);
  } else {
    // Same selection re-applied (any unrelated settings save): never
    // disturb the running mood timers or the playing animation.
    return;
  }
  const uint8_t shown = g_mood.currentExpression();
  g_drawnExpr = shown;
  startClip_(shown, now);  // fresh animation on switch
}

// 0.6.2: ownership follows the pack SETTING, not the player state —
// a stopped player must never silently hand the HOME face back to the
// Era face engine (the supervisor owns recovery; draw() owns the
// pixels either way).
bool active() { return g_enabled; }

uint8_t expressionIndex() { return g_index; }

uint8_t currentExpression() {
  return g_enabled ? g_mood.currentExpression() : DASAI_EXPRESSION_COUNT;
}

void setMoodRng(MoodRng* rng) { g_mood.setRng(rng); }

void setMoodSoundHook(MoodSoundHook* hook) { g_mood.setSoundHook(hook); }

void setMoodConfig(const MoodConfig& cfg) { g_mood.setConfig(cfg); }

MoodConfig moodConfig() { return g_mood.config(); }

MoodPhase moodPhase() { return g_mood.phase(); }

MoodTransient moodTransient() { return g_mood.transient(); }

void onTouch(uint32_t now) {
  if (g_enabled) g_mood.onTouch(now);
}

bool preview(uint8_t idx, uint32_t now) {
  if (!g_enabled || idx >= DASAI_EXPRESSION_COUNT) return false;
  g_mood.preview(idx, now);
  // The expression switch itself happens in tick() (the render path
  // runs tick immediately before draw, so the preview's first frame
  // paints on the very next frame — no intermediate text screen).
  return true;
}

void returnToDefault(uint32_t now) {
  if (g_enabled) g_mood.returnToDefault(now);
}

// ---------------- 0.7.2 (Fix 6) dizzy override ----------------

void enterDizzy(uint32_t now) {
  if (g_enabled) g_mood.enterDizzy(now);
  // The clip switch to the dizzy face happens in tick() (the render
  // path ticks before draw), exactly like every other expression
  // change; the engine's display-state sound cycle starts the DIZZY
  // Grrr on that same tick.
}

void exitDizzy(uint32_t now) {
  if (g_enabled) g_mood.exitDizzy(now);
  // Idempotent when inactive or already cleared: the display-state
  // authority on the next tick restores the persistent mood's own
  // sound behavior (or silence).
}

bool dizzyActive() { return g_enabled && g_mood.dizzyActive(); }

void expressionDisplayName(uint8_t idx, char* out, size_t cap) {
  if (out == nullptr || cap == 0) return;
  out[0] = '\0';
  if (idx >= DASAI_EXPRESSION_COUNT) return;
  const char* wire = DASAI_EXPRESSION_NAMES[idx];
  size_t o = 0;
  bool upperNext = true;
  for (size_t i = 0; wire[i] != '\0' && o + 1 < cap; i++) {
    char c = wire[i];
    if (c == '-') {
      c = ' ';
      upperNext = true;
    } else if (upperNext && c >= 'a' && c <= 'z') {
      c = (char)(c - 'a' + 'A');
      upperNext = false;
    } else {
      upperNext = false;
    }
    out[o++] = c;
  }
  out[o] = '\0';
}

void tick(uint32_t now) {
  if (!g_enabled) return;
  g_now = now;
  // Mood engine first: it may switch the shown expression (transient
  // ended — its watchdog ALWAYS restores the resting face — or a peek
  // is due, or a touch reaction was staged by an earlier onTouch()).
  g_mood.tick(now);
  const uint8_t want = g_mood.currentExpression();
  if (want != g_drawnExpr) {
    g_drawnExpr = want;
    startClip_(want, now);  // fresh animation on expression change
  }
  // 0.6.2 bounded supervisor: a stopped player (start failure or a
  // mid-playback decode failure) is recovered toward the RESTING face
  // with a bounded retry budget — never an infinite restart loop and
  // never a silent hand-back to the Era face engine.
  if (!g_player.running()) {
    const bool transientWasLive = g_mood.transientActive();
    const PackSupervisor::Action a =
        PackSupervisor::onPlayerStopped(g_super, now);
    if (a == PackSupervisor::Action::FORCE_RESTING_RETRY) {
      if (transientWasLive) g_watchdogRecoveries++;
      g_mood.forceResting(now);  // safe target: the resting face
      if (g_lastError == PackError::NONE) {
        g_lastError = PackError::DECODE_FAILED;
      }
      g_drawnExpr = g_mood.currentExpression();
      startClip_(g_drawnExpr, now);
      if (!g_player.running() && g_super.errorLatch) {
        g_lastError = PackError::ERROR_LATCH;
      }
    }
    // Action::NONE: backoff active. The last painted state stays on
    // screen until the retry window opens; while latched draw() shows
    // the static error pattern instead.
  }
  g_player.tick(now);
  // A decode failure DURING playback also stops the player; tag the
  // error so the report distinguishes it from a start rejection (the
  // supervisor pass on a later tick performs the recovery).
  if (!g_player.running() && g_lastError == PackError::NONE) {
    g_lastError = PackError::DECODE_FAILED;
  }
}

void drawErrorPattern(Adafruit_GFX& gfx) {
  // Visible internal error state (owner spec 5): unmistakably not a
  // face and not the Era engine — a bordered screen with an X. Static,
  // no text, cheap; recovery to Default happens automatically if the
  // resting clip ever starts again.
  gfx.fillScreen(0);
  gfx.drawRect(0, 0, 128, 64, 1);
  gfx.drawLine(0, 0, 127, 63, 1);
  gfx.drawLine(127, 0, 0, 63, 1);
  gfx.fillRect(60, 28, 8, 8, 1);
}

void draw(Adafruit_GFX& gfx) {
  if (!g_enabled) return;
  if (g_super.errorLatch) {
    drawErrorPattern(gfx);
    return;
  }
  // 0.6.2 BUG 2 (display ownership): the frame REPLACES the whole
  // framebuffer. Adafruit_GFX::drawBitmap paints ONLY the set bits;
  // without the clear first, whatever the Era face engine last drew
  // stayed visible in the artwork's 0-bits and kept animating under
  // the pack — the hardware "sometimes it does not play" defect.
  gfx.fillScreen(0);
  // Full-screen 128x64 bitmap, MSB-first horizontal — identical to the
  // original sketch's u8g2.drawBitmap(0, 0, 16, 64, buf) rendering.
  // 0.6.2 BUG 1: NOTHING else is painted here — no caption band, no
  // expression names, no overlay text of any kind, no hold bar. The
  // animation owns the full display area; names live only in the wire
  // vocabulary (website/serial selection lists).
  //
  // Phase 1A eye-follow: the whole frame paints at the cosmetic X
  // offset (±1-2 px). Freeze gates: 0 while the dizzy override owns
  // the face (the executor also keeps the mapper reset under the
  // override — this is the render-side guarantee) and while the
  // supervisor has latched the error state (handled by the early
  // return above — the error pattern never shifts). drawBitmap clips
  // out-of-range pixels, so a ±2 px shift just vacates 1-2 edge
  // columns (they stay black from the fillScreen) and never wraps.
  const int16_t off =
      g_mood.dizzyActive() ? 0 : (int16_t)g_eyeOffsetPx;
  gfx.drawBitmap(off, 0, g_player.buffer(), 128, 64, 1);
}

void setEyeOffsetPx(int8_t px) {
  if (px > 2) px = 2;    // Phase 1A hard maximum (1-2 px translation)
  if (px < -2) px = -2;
  g_eyeOffsetPx = px;
}

int8_t eyeOffsetPx() { return g_eyeOffsetPx; }

void faceDiagnostics(PackDiagnostics* out, uint32_t now) {
  if (out == nullptr) return;
  *out = PackDiagnostics{};
  out->enabled = g_enabled;
  out->playerRunning = g_player.running();
  out->errorLatch = g_super.errorLatch;
  out->shownExpr =
      (g_drawnExpr < DASAI_EXPRESSION_COUNT) ? g_drawnExpr : 0xFF;
  if (g_player.running()) {
    const uint8_t idx = g_player.clipIndex();
    out->animId = idx;
    out->frameIndex = g_player.frame();
    const DasaiClip& c = DASAI_CLIPS[idx];
    out->frameCount = c.frames;
    out->frameMs = c.delayMs;
  }
  out->moodPhase = (uint8_t)g_mood.phase();
  out->moodTransient = (uint8_t)g_mood.transient();
  if (g_mood.transientActive()) {
    out->watchdogArmed = true;
    const uint32_t tEnd = g_mood.transientUntilMs();
    out->transientRemainMs =
        ((int32_t)(tEnd - now) > 0) ? (tEnd - now) : 0;
    const uint32_t wd = g_mood.watchdogDeadlineMs();
    out->watchdogRemainMs = ((int32_t)(wd - now) > 0) ? (wd - now) : 0;
  }
  out->failedStarts = g_super.failedStarts;
  out->recoveries = g_super.recoveries;
  out->watchdogRecoveries = g_watchdogRecoveries;
  out->lastError = (uint8_t)g_lastError;
}

}  // namespace facepack
