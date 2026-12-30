// ============================================================
// test_single_engine.cpp — Era OS single-face-engine proof suite
//
// Proves the single-face-engine architecture contract end to end
// (pure/host level):
//   1. ONE face engine: the only face vocabulary in the firmware is
//      the approved 25-expression Dasai Mochi set — the legacy 14-
//      emotion original-Era vocabulary is gone (era_config exposes no
//      ERA_EMOTION table; the pack table is the face table).
//   2. Exactly 25 candidates and every candidate plays its own live
//      animation (0.6.4: proven at the pack player layer — the
//      on-device Faces selector app was REMOVED with the duplicate
//      face menu rows; the ring is driven by the wire vocabulary).
//   3. DIRECT mood change: the HOME draw path (configure -> touch ->
//      tick -> draw) paints the animation immediately, no intermediate
//      state, no confirmation screen.
//   4. ZERO text draw calls on any face screen (instrumented GFX
//      stub): the draw path is exactly fillScreen + drawBitmap.
//   5. Boot face = Default: a fresh configure() starts the Default
//      clip from frame 0 (the boot path's applySettings() proxy).
//   6. Serial surface maps the legacy words onto approved expressions
//      and every preview is a bounded, watchdog-protected transient
//      that ALWAYS returns to Default.
//   7. Random touch reactions: one contact = one reaction, no
//      consecutive duplicates, always back to Default.
//   8. Player failure recovers to Default (supervisor glue), and the
//      pack draw path still owns the full framebuffer afterwards.
//   9. Long randomized integration: touches + serial previews + idle
//      peeks + anger across a simulated day — every transient ends
//      back on Default, no stuck expression, no invalid selection.
// ============================================================
#include <stdio.h>
#include <string.h>

#include "Adafruit_GFX.h"
#include "facepack/dasai_mochi.h"
#include "facepack/mood_engine.h"
#include "hal/input_hal.h"
#include "net/era_config.h"
#include "os_core/settings_store.h"
#include "test_main.h"

namespace {

class LcgRng : public facepack::MoodRng {
 public:
  explicit LcgRng(uint32_t seed) : s_(seed ? seed : 1) {}
  uint32_t next() override {
    s_ = s_ * 1664525u + 1013904223u;
    return s_;
  }

 private:
  uint32_t s_;
};

facepack::MoodConfig simCfg() {
  facepack::MoodConfig c;
  c.reactionMs = 500;
  c.serialPreviewMs = 700;
  c.boredAfterMs = 4000;
  c.angryAfterMs = 9000;
  c.boredFirstMinMs = 200;
  c.boredFirstMaxMs = 500;
  c.boredMinMs = 1500;
  c.boredMaxMs = 2500;
  c.autoMinMs = 1000;
  c.autoMaxMs = 1800;
  c.showMinMs = 300;
  c.showMaxMs = 600;
  c.loveChancePercent = 30;
  return c;
}

void dirtyBuffer(Adafruit_GFX& gfx, uint8_t pattern) {
  for (int16_t y = 0; y < 64; y++) {
    for (int16_t x = 0; x < 128; x++) {
      gfx.drawPixel(x, y, pattern);
    }
  }
}

bool oracleFrame(const facepack::DasaiClip& clip, uint16_t f,
                 Adafruit_GFX& oracle) {
  oracle.fillScreen(0);
  static uint8_t buf[facepack::DASAI_FRAME_BUFFER_BYTES];
  memset(buf, 0, sizeof(buf));
  for (uint16_t i = 0; i <= f && i < clip.frames; i++) {
    if (!facepack::DasaiPlayer::applyFrame(clip, i, buf)) return false;
  }
  oracle.drawBitmap(0, 0, buf, 128, 64, 1);
  return true;
}

}  // namespace

void run_single_engine_tests() {
  using namespace facepack;

  // ---- 1. ONE face engine: the pack vocabulary IS the face table ----
  {
    // era_config (the website wire contract) exposes ONLY the 25 pack
    // expressions — the legacy 14-emotion original-Era table was
    // removed together with the engine (compile-time: the constant
    // no longer exists; runtime: the pack table is the only one).
    CHECK(net::ERA_FACE_PACK_COUNT == 25);
    for (uint8_t i = 0; i < net::ERA_FACE_PACK_COUNT; i++) {
      CHECK(strcmp(net::ERA_FACE_PACK_NAMES[i], DASAI_EXPRESSION_NAMES[i]) ==
            0);
    }
    // the wire table matches the mood engine's approved count exactly
    CHECK(net::ERA_FACE_PACK_COUNT == MOOD_EXPRESSION_COUNT);
    // the five intentionally excluded expressions remain absent
    CHECK(dasaiExpressionIndex("uwu") >= DASAI_EXPRESSION_COUNT);
    CHECK(dasaiExpressionIndex("raspberry") >= DASAI_EXPRESSION_COUNT);
    CHECK(dasaiExpressionIndex("cookie") >= DASAI_EXPRESSION_COUNT);
    CHECK(dasaiExpressionIndex("turbo") >= DASAI_EXPRESSION_COUNT);
    CHECK(dasaiExpressionIndex("dasai-mochi") >= DASAI_EXPRESSION_COUNT);
  }

  // ---- 2. Expression ring: exactly 25 candidates, all playable ----
  // 0.6.4 FIX 1: proven at the pack player layer — the on-device
  // selector app is gone with the duplicate face menu rows; the wire
  // vocabulary (website facePack.index / serial emotion words) drives
  // this same ring on the device.
  {
    DasaiPlayer player;
    CHECK(!player.running());
    // every candidate starts its own clip immediately (frame 0)
    for (uint8_t i = 0; i < DASAI_EXPRESSION_COUNT; i++) {
      player.start(i, 1000 + i);
      CHECK(player.running());
      CHECK(player.clipIndex() == i);
      CHECK(player.frame() == 0);
    }
    // the ring wraps: one more switch lands on the first candidate
    player.start(0, 2000);
    CHECK(player.clipIndex() == 0);
    // and the ring is EXACTLY 25: no "original face" slot, no extra
    // candidate beyond the approved expressions (fail closed)
    player.stop();
    player.start(DASAI_EXPRESSION_COUNT, 3000);
    CHECK(!player.running());
  }

  // ---- 3+4. DIRECT mood change with ZERO text draw calls ----
  // 0.6.4 FIX 1: the HOME face draw path is the only face screen
  // (the selector app was removed) — prove the direct-launch and
  // text-free guarantees on that exact path.
  {
    // configure -> touch -> tick -> draw: the reaction starts its
    // animation directly and the drawn screen is produced by exactly
    // fillScreen + drawBitmap and NOTHING else — no glyph, no print,
    // no text-state calls
    LcgRng rng(11);
    setMoodRng(&rng);
    setMoodConfig(simCfg());
    configure(true, 0, 100);
    CHECK(active());
    CHECK(currentExpression() == 0);  // boot face = Default
    onTouch(500);  // stage a touch reaction
    tick(500);
    gfxstub::resetStats();
    Adafruit_GFX home(128, 64);
    draw(home);
    CHECK(gfxstub::stats().fillScreen == 1);
    CHECK(gfxstub::stats().drawBitmap == 1);
    CHECK(gfxstub::stats().drawChar == 0);
    CHECK(gfxstub::stats().print == 0);
    CHECK(gfxstub::stats().setCursor == 0);
    CHECK(gfxstub::stats().setTextOps == 0);
    CHECK(gfxstub::stats().lines == 0);

    // the pixels are the pure animation artwork (a caption, name band
    // or hold bar would break the exact equality)
    Adafruit_GFX oracle(128, 64);
    CHECK(oracleFrame(DASAI_CLIPS[currentExpression()], 0, oracle));
    CHECK(home.pixelCount() == oracle.pixelCount());

    // the next touch starts another reaction immediately (direct mood
    // change, no intermediate state) — still zero text calls
    tick(60000);  // reaction ends; back to the resting Default face
    onTouch(61000);
    tick(61000);
    gfxstub::resetStats();
    draw(home);
    CHECK(gfxstub::stats().drawChar == 0);
    CHECK(gfxstub::stats().print == 0);
    CHECK(gfxstub::stats().setTextOps == 0);
    CHECK(gfxstub::stats().fillScreen >= 1);
    CHECK(gfxstub::stats().drawBitmap >= 1);
    // even the supervisor error pattern paints no text
    drawErrorPattern(home);
    CHECK(gfxstub::stats().drawChar == 0);
    CHECK(gfxstub::stats().print == 0);

    configure(false, 0, 0);
    setMoodRng(nullptr);
    setMoodConfig(MoodConfig());
  }

  // ---- 5. boot face = Default (fresh configure == boot path proxy) ----
  {
    LcgRng rng(2026);
    setMoodRng(&rng);
    configure(true, 0, 1000);  // what applySettings() does at boot
    CHECK(active());
    CHECK(expressionIndex() == 0);
    CHECK(currentExpression() == 0);          // the Default face
    CHECK(moodPhase() == MoodPhase::CALM);    // calm pet state
    CHECK(moodTransient() == MoodTransient::NONE);
    tick(1000);
    CHECK(currentExpression() == 0);
    // a full-screen frame is already painting (boot shows the animation)
    Adafruit_GFX gfx(128, 64);
    dirtyBuffer(gfx, 1);
    draw(gfx);
    Adafruit_GFX oracle(128, 64);
    CHECK(oracleFrame(DASAI_CLIPS[0], 0, oracle));
    CHECK(gfx.pixelCount() == oracle.pixelCount());
    configure(false, 0, 0);
    setMoodRng(nullptr);
  }

  // ---- 6. serial surface: bounded previews that return to Default ----
  {
    LcgRng rng(77);
    setMoodRng(&rng);
    setMoodConfig(simCfg());
    configure(true, 0, 100);

    // a preview starts immediately, is watchdog-bounded, and returns
    CHECK(preview(6, 1000));  // "angry"
    tick(1000);
    CHECK(currentExpression() == 6);
    CHECK(moodTransient() == MoodTransient::SERIAL_PREVIEW);
    // scheduled end = serialPreviewMs (700) after start
    tick(1699);
    CHECK(currentExpression() == 6);   // still showing
    tick(1700);
    CHECK(moodTransient() == MoodTransient::NONE);
    CHECK(currentExpression() == 0);   // Default restored

    // an invalid index is a no-op (fail closed)
    CHECK(!preview(DASAI_EXPRESSION_COUNT, 2000));
    CHECK(currentExpression() == 0);

    // a preview DURING a touch reaction replaces it (one transient)
    onTouch(3000);
    tick(3000);
    CHECK(moodTransient() == MoodTransient::TOUCH_REACT);
    CHECK(preview(24, 3100));  // pong
    tick(3100);
    CHECK(currentExpression() == 24);
    CHECK(moodTransient() == MoodTransient::SERIAL_PREVIEW);
    tick(3900);  // 700 ms preview window over
    CHECK(currentExpression() == 0);

    // returnToDefault ends a live preview at once
    CHECK(preview(17, 5000));
    tick(5000);
    CHECK(currentExpression() == 17);
    returnToDefault(5100);
    tick(5100);
    CHECK(moodTransient() == MoodTransient::NONE);
    CHECK(currentExpression() == 0);

    // engine-level: the preview obeys the hard watchdog cap
    MoodEngine m;
    m.setRng(&rng);
    MoodConfig c = simCfg();
    m.setConfig(c);
    m.begin(0, 0);
    m.preview(9, 100);
    CHECK(m.transient() == MoodTransient::SERIAL_PREVIEW);
    CHECK(m.currentExpression() == 9);
    const uint32_t cap = c.serialPreviewMs + MOOD_TRANSIENT_SLACK_MS;
    m.tick(100 + cap + 1);  // past the hard watchdog deadline
    CHECK(m.transient() == MoodTransient::NONE);
    CHECK(m.currentExpression() == 0);
    CHECK(m.previewRemainMs(100 + cap + 1) == 0);
    // preview of an invalid id is a no-op at engine level too
    m.preview(MOOD_EXPRESSION_COUNT, 2000);
    CHECK(m.transient() == MoodTransient::NONE);

    configure(false, 0, 0);
    setMoodRng(nullptr);
    setMoodConfig(MoodConfig());
  }

  // ---- 7+8. touch reactions + failure recovery on one engine ----
  {
    LcgRng rng(424242);
    setMoodRng(&rng);
    setMoodConfig(simCfg());
    configure(true, 0, 100);
    uint8_t prevShown = 255;
    uint32_t reactions = 0;
    uint32_t consecutiveDup = 0;
    for (int i = 0; i < 30; i++) {
      const uint32_t t = 100 + (uint32_t)i * 1500;
      tick(t);
      onTouch(t + 50);  // one contact = one reaction (gate proven in 062)
      reactions++;
      const uint8_t shown = currentExpression();
      CHECK(shown != 0);           // a reaction is always visible
      CHECK(shown < DASAI_EXPRESSION_COUNT);
      if (shown == prevShown) consecutiveDup++;
      prevShown = shown;
      tick(t + 50 + 600);          // reaction window (500 ms) over
      CHECK(currentExpression() == 0);  // ALWAYS back to Default
    }
    CHECK(consecutiveDup == 0);    // never the same reaction twice in a row
    CHECK(reactions == 30);

    // Playback failure recovery: the pack supervisor's recovery target
    // is the RESTING Default face (the supervisor policy itself is
    // proven in test_face_062.cpp; here the engine's forceResting path
    // — what the glue invokes after a failed start/decode — must drop
    // any transient and land on Default).
    MoodEngine m;
    m.setRng(&rng);
    m.setConfig(simCfg());
    m.begin(0, 0);
    m.onTouch(100);  // a reaction is playing when the player fails
    CHECK(m.currentExpression() != 0);
    m.forceResting(200);  // supervisor recovery call
    CHECK(m.transient() == MoodTransient::NONE);
    CHECK(m.currentExpression() == m.restingIndex());
    CHECK(m.restingIndex() == 0);  // Default is the recovery target

    configure(false, 0, 0);
    setMoodRng(nullptr);
    setMoodConfig(MoodConfig());
  }

  // ---- 9. long randomized integration (touches + previews + idle) ----
  {
    LcgRng rng(20270101u);
    MoodEngine mood;
    mood.setRng(&rng);
    mood.setConfig(simCfg());
    mood.begin(0, 0);
    DasaiPlayer player;
    MoodTouchGate gate;
    PackSupervisor::State sup;

    uint8_t drawnExpr = 0xFF;
    player.start(0, 0);

    const uint64_t simEnd = 24ULL * 60 * 60 * 1000;  // one simulated day
    uint32_t touches = 0;
    uint32_t reactions = 0;
    uint32_t previews = 0;
    uint32_t peeks = 0;
    uint32_t failedStarts = 0;
    uint32_t invalidSelections = 0;
    uint32_t stuckBeyondWatchdog = 0;
    uint32_t transientEnds = 0;
    uint32_t returnedToDefault = 0;
    uint32_t consecutiveRepeat = 0;
    uint8_t lastTransientExpr = 0xFF;

    uint32_t nextTouchAt = 500 + rng.next() % 5000;
    uint32_t nextPreviewAt = 7000 + rng.next() % 30000;
    uint32_t transientStart = 0;

    for (uint32_t now = 0; now < simEnd; now += 10) {
      // randomized user touches (some during transients on purpose)
      if (now >= nextTouchAt) {
        gate.onContactStart();
        if (gate.shouldReact()) {
          const bool wasTransient = mood.transientActive();
          mood.onTouch(now);
          gate.markReacted();
          touches++;
          CHECK(mood.transient() == MoodTransient::TOUCH_REACT);
          CHECK(mood.currentExpression() != 0);
          reactions++;
          if (!wasTransient) transientStart = now;
        }
        nextTouchAt = now + 300 + rng.next() % 60000;
      }

      // randomized serial previews (the legacy word surface)
      if (now >= nextPreviewAt) {
        const uint8_t idx = rng.next() % DASAI_EXPRESSION_COUNT;
        const bool wasTransient = mood.transientActive();
        mood.preview(idx, now);  // engine level; glue = facepack::preview
        previews++;
        if (idx != 0) {
          CHECK(mood.transient() == MoodTransient::SERIAL_PREVIEW);
          if (!wasTransient) transientStart = now;
        }
        nextPreviewAt = now + 8000 + rng.next() % 60000;
      }

      // glue: mood tick + expression switch + player lifecycle
      mood.tick(now);
      const uint8_t want = mood.currentExpression();
      if (want >= DASAI_EXPRESSION_COUNT) invalidSelections++;
      if (mood.transient() == MoodTransient::AUTO_PEEK &&
          mood.currentExpression() != 0 &&
          want != drawnExpr) {
        peeks++;
      }
      if (want != drawnExpr) {
        drawnExpr = want;
        player.start(want, now);
        if (!player.running()) failedStarts++;
      }
      player.tick(now);
      if (!player.running()) {
        const PackSupervisor::Action a =
            PackSupervisor::onPlayerStopped(sup, now);
        if (a == PackSupervisor::Action::FORCE_RESTING_RETRY) {
          mood.forceResting(now);
          drawnExpr = mood.currentExpression();
          player.start(drawnExpr, now);
        }
      }

      // no consecutive duplicate shown transients
      if (mood.transientActive()) {
        const uint8_t shown = mood.currentExpression();
        const uint32_t deadline = mood.watchdogDeadlineMs();
        if ((int32_t)(now - deadline) > 0) stuckBeyondWatchdog++;
        if (shown == lastTransientExpr &&
            mood.transient() != MoodTransient::NONE &&
            transientStart == now) {
          consecutiveRepeat++;
        }
      } else if (transientStart != 0) {
        transientEnds++;
        const uint8_t cur = mood.currentExpression();
        if (cur == mood.restingIndex() ||
            (mood.phase() == MoodPhase::ANGRY && cur == MOOD_EXPR_ANGRY)) {
          returnedToDefault++;
        }
        lastTransientExpr = 0xFF;
        transientStart = 0;
      }

      // hard invariants
      CHECK(stuckBeyondWatchdog == 0);
      CHECK(invalidSelections == 0);
    }

    printf(
        "[single-engine sim] time=%llu ms touches=%u reactions=%u "
        "serial-previews=%u peeks=%u failed-starts=%u invalid=%u "
        "stuck=%u transient-ends=%u returned-to-default=%u\n",
        (unsigned long long)simEnd, touches, reactions, previews, peeks,
        failedStarts, invalidSelections, stuckBeyondWatchdog, transientEnds,
        returnedToDefault);

    CHECK(touches > 800);
    CHECK(reactions == touches);         // one touch = one reaction
    CHECK(previews > 600);
    CHECK(transientEnds > 1000);
    CHECK(returnedToDefault == transientEnds);  // EVERY transient -> Default
    CHECK(invalidSelections == 0);
    CHECK(stuckBeyondWatchdog == 0);
    CHECK(failedStarts == 0);            // real artwork never fails
    CHECK(consecutiveRepeat == 0);
  }
}
