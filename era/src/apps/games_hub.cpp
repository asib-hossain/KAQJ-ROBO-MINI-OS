// ============================================================
// games_hub.cpp — touch-only games hub application
// ============================================================
#include "apps/games_hub.h"

#include <stdio.h>
#include <string.h>

#include "os_core/os_constants.h"
#include "ui/list_view.h"

namespace os {

namespace {

// Distinct symbol tones for the memory game (A < B < C).
constexpr uint32_t MEM_TONE_A = 784;   // G5
constexpr uint32_t MEM_TONE_B = 988;   // B5
constexpr uint32_t MEM_TONE_C = 1319;  // E6

// Short non-blocking feedback melodies.
const hal::TuneNote kStartNotes[] = {
    {1175, 90}, {0, 40}, {1568, 140},
};
constexpr uint8_t kStartCount =
    sizeof(kStartNotes) / sizeof(kStartNotes[0]);

const hal::TuneNote kFinishNotes[] = {
    {784, 120}, {0, 40}, {988, 120}, {0, 40}, {1319, 200},
};
constexpr uint8_t kFinishCount =
    sizeof(kFinishNotes) / sizeof(kFinishNotes[0]);

const char* const kGameNames[GamesHubApp::GAME_COUNT] = {
    "Jump", "Reaction Test", "Tap Challenge", "Memory Sequence",
};

}  // namespace

void GamesHubApp::begin() {
  screen_ = Screen::SELECT;
  selIdx_ = 0;
  exitRequested_ = false;
  pendingJumpTap_ = false;
  lastTick_ = 0;
  tune_.stop();
}

void GamesHubApp::beep(uint32_t hz, uint32_t ms, uint32_t now) {
  if (!gameSounds_) return;  // Game sfx off: the hub stays fully silent
  if (audio_ != nullptr && audio_->present()) {
    audio_->startTone(hz, ms, now);
  }
}

void GamesHubApp::tickTune(uint32_t now) {
  if (audio_ != nullptr) tune_.tick(now, *audio_);
}

void GamesHubApp::backToSelect(uint32_t now) {
  (void)now;
  screen_ = Screen::SELECT;
  tune_.stop();
  if (audio_ != nullptr) audio_->silence();  // cut a sounding melody note
}

void GamesHubApp::openGame(uint32_t now) {
  switch (selIdx_) {
    case GamesHubApp::IDX_JUMP:
      screen_ = Screen::JUMP;
      jump_.reset();
      lastTick_ = 0;
      pendingJumpTap_ = false;  // the opening gesture is not a jump
      break;
    case GamesHubApp::IDX_REACTION:
      screen_ = Screen::REACTION;
      reaction_.reset(now);
      break;
    case GamesHubApp::IDX_TAPCH:
      screen_ = Screen::TAPCH;
      tap_.reset(now);
      break;
    case GamesHubApp::IDX_MEMORY:
      screen_ = Screen::MEMORY;
      memory_.reset(now);
      break;
  }
  // Launching a game is a meaningful selection: short confirm tone
  // (gated by the Game sfx setting).
  beep(os::AUDIO_SELECT_BEEP_HZ, os::AUDIO_SELECT_BEEP_MS, now);
}

void GamesHubApp::update(uint32_t now, hal::InputEvent ev) {
  switch (screen_) {
    case Screen::SELECT:
      if (ev == hal::InputEvent::TAP) {
        // Navigation only: selection moves, NO sound (silent nav).
        selIdx_ = (uint8_t)((selIdx_ + 1) % GAME_COUNT);
      } else if (ev == hal::InputEvent::DOWN) {
        // 0.7.0 gyro list navigation: tilt down = next game (same
        // step as TAP, silent).
        selIdx_ = (uint8_t)((selIdx_ + 1) % GAME_COUNT);
      } else if (ev == hal::InputEvent::UP) {
        // Tilt up = previous game (wraps; silent).
        selIdx_ =
            (uint8_t)((selIdx_ + GAME_COUNT - 1) % GAME_COUNT);
      } else if (ev == hal::InputEvent::MEDIUM_HOLD) {
        // The ONLY way a game launches: explicit selection of the
        // highlighted entry. Entering the hub can never land here —
        // the shell GestureGate swallows the entering press's release.
        openGame(now);
      } else if (ev == hal::InputEvent::LONG_HOLD) {
        exitRequested_ = true;  // shell returns to the menu
      }
      break;

    case Screen::REACTION: {
      const ReactionState before = reaction_.state();
      reaction_.update(now, ev);
      const ReactionState& after = reaction_.state();
      if (after.goShown && !before.goShown) {
        beep(1500, 60, now);  // GO signal cue
      } else if (after.finished && !before.finished) {
        if (after.falseStart) {
          beep(300, 220, now);  // false start: low buzz
        } else {
          beep(1319, 90, now);  // clean catch: high blip
        }
      }
      if (ev == hal::InputEvent::LONG_HOLD && !after.roundActive) {
        backToSelect(now);
      }
      break;
    }

    case Screen::TAPCH: {
      const TapState before = tap_.state();
      tap_.update(now, ev);
      const TapState& after = tap_.state();
      if (after.running && !before.running) {
        if (gameSounds_ && audio_ != nullptr && audio_->present()) {
          tune_.play(kStartNotes, kStartCount);
        }
      } else if (after.finished && !before.finished) {
        if (gameSounds_ && audio_ != nullptr && audio_->present()) {
          tune_.play(kFinishNotes, kFinishCount);
        }
      }
      if (ev == hal::InputEvent::LONG_HOLD && !after.running) {
        backToSelect(now);
      }
      break;
    }

    case Screen::MEMORY: {
      const uint8_t prevShowIdx = memory_.state().showIndex;
      const bool prevShowing = memory_.state().showing;
      const bool prevFinished = memory_.state().finished;
      const uint8_t prevInputIdx = memory_.state().inputIndex;
      memory_.update(now, ev);
      const MemoryState& st = memory_.state();

      // Playback: tone for every symbol shown.
      if (st.showing) {
        if (!prevShowing || st.showIndex != prevShowIdx) {
          const MemSymbol sym = memory_.currentSymbol();
          const uint32_t hz = sym == MemSymbol::A   ? MEM_TONE_A
                              : sym == MemSymbol::B ? MEM_TONE_B
                                                    : MEM_TONE_C;
          beep(hz, 120, now);
        }
      } else if (st.inputPhase && st.inputIndex > prevInputIdx) {
        beep(1568, 70, now);  // correct: short high blip
      } else if (st.finished && !prevFinished) {
        beep(220, 260, now);  // wrong: low buzz
      }
      // LONG_HOLD is symbol C during the input phase — the exit route
      // from inside an active round is finishing (or losing) first.
      if (ev == hal::InputEvent::LONG_HOLD && !st.inputPhase) {
        backToSelect(now);
      }
      break;
    }

    case Screen::JUMP: {
      // Latch taps: the release-classified TAP may land on a loop
      // iteration that is not a 33 ms game tick; without the latch the
      // jump request was dropped (owner-reported "Jump does not open
      // correctly"). The latched flag is consumed by the next tick.
      if (ev == hal::InputEvent::TAP) pendingJumpTap_ = true;
      if (lastTick_ == 0) lastTick_ = now;
      const uint32_t dt = now - lastTick_;
      if (dt >= os::FRAME_MS) {
        lastTick_ = now;
        jump_.tick(dt, pendingJumpTap_, now);
        pendingJumpTap_ = false;
      }
      if (ev == hal::InputEvent::LONG_HOLD) backToSelect(now);
      break;
    }
  }

  tickTune(now);
}

void GamesHubApp::draw(Adafruit_GFX& gfx) {
  gfx.fillScreen(0);
  gfx.setTextWrap(false);
  gfx.setTextColor(1);
  gfx.setTextSize(1);
  const int w = gfx.width();
  const int h = gfx.height();
  char line[24];

  switch (screen_) {
    case Screen::SELECT: {
      ui::ListViewRow rows[GAME_COUNT];
      for (uint8_t i = 0; i < GAME_COUNT; i++) {
        rows[i].label = kGameNames[i];
        rows[i].value = nullptr;
      }
      ui::drawListView(gfx, (uint8_t)w, (uint8_t)h, "Games", rows,
                       GAME_COUNT, selIdx_, "tap next - hold open");
      break;
    }

    case Screen::REACTION: {
      const ReactionState& s = reaction_.state();
      if (s.roundActive && s.waiting) {
        gfx.setCursor(24, 8);
        gfx.print("Reaction Test");
        gfx.setCursor(16, 24);
        gfx.print("wait for GO...");
        gfx.fillCircle(64, 40, 2, 1);
        gfx.setCursor(4, h - 8);
        gfx.print("wait - touch = false");
      } else if (s.roundActive && s.goShown) {
        gfx.fillRect(0, 10, (uint16_t)w, 44, 1);
        gfx.setTextColor(0, 1);
        gfx.setTextSize(3);
        gfx.setCursor(38, 22);
        gfx.print("GO!");
        gfx.setTextSize(1);
        gfx.setTextColor(1);
        gfx.setCursor(4, h - 8);
        gfx.print("touch now!");
      } else if (s.finished && s.falseStart) {
        gfx.setCursor(8, 14);
        gfx.print("FALSE START");
        gfx.setCursor(12, 28);
        gfx.print("too early!");
        gfx.setCursor(4, h - 8);
        gfx.print("tap: again  hold: exit");
      } else if (s.finished) {
        snprintf(line, sizeof(line), "%u ms", (unsigned)s.reactionMs);
        gfx.setTextSize(2);
        int16_t x1, y1;
        uint16_t tw, th;
        gfx.getTextBounds(line, 0, 0, &x1, &y1, &tw, &th);
        gfx.setCursor((w - tw) / 2, 14);
        gfx.print(line);
        gfx.setTextSize(1);
        gfx.setCursor(20, 40);
        gfx.print("reaction time");
        gfx.setCursor(4, h - 8);
        gfx.print("tap: again  hold: exit");
      }
      break;
    }

    case Screen::TAPCH: {
      const TapState& s = tap_.state();
      if (s.ready) {
        gfx.setCursor(8, 8);
        gfx.print("Tap Challenge");
        gfx.setCursor(20, 24);
        gfx.print("10s tap sprint");
        gfx.setCursor(16, 40);
        gfx.print("tap to start");
        gfx.setCursor(4, h - 8);
        gfx.print("tap fast - holds count 0");
      } else if (s.running) {
        snprintf(line, sizeof(line), "taps: %u", (unsigned)s.taps);
        gfx.setTextSize(2);
        gfx.setCursor(20, 12);
        gfx.print(line);
        gfx.setTextSize(1);
        // Remaining-time bar.
        const int bw = w - 16;
        gfx.drawRect(8, 38, bw, 5, 1);
        const int fill =
            (int)((uint64_t)bw * s.remainingMs / TapLogic::DURATION_MS);
        if (fill > 0) gfx.fillRect(8, 38, fill, 5, 1);
        gfx.setCursor(4, h - 8);
        gfx.print("tap tap tap!");
      } else if (s.finished) {
        snprintf(line, sizeof(line), "score: %u", (unsigned)s.taps);
        gfx.setTextSize(2);
        int16_t x1, y1;
        uint16_t tw, th;
        gfx.getTextBounds(line, 0, 0, &x1, &y1, &tw, &th);
        gfx.setCursor((w - tw) / 2, 14);
        gfx.print(line);
        gfx.setTextSize(1);
        gfx.setCursor(16, 40);
        gfx.print("time is up!");
        gfx.setCursor(4, h - 8);
        gfx.print("tap: replay  hold: exit");
      }
      break;
    }

    case Screen::MEMORY: {
      const MemoryState& s = memory_.state();
      // Header: level + progress dots.
      snprintf(line, sizeof(line), "L%u  %u/%u", (unsigned)s.level,
               (unsigned)s.inputIndex, (unsigned)s.seqLen);
      gfx.setCursor(2, 2);
      gfx.print(line);

      if (s.showing) {
        const MemSymbol sym = memory_.currentSymbol();
        // Symbol shapes: A = circle, B = square, C = diamond.
        const int cx = w / 2;
        const int cy = 34;
        if (sym == MemSymbol::A) {
          gfx.fillCircle(cx, cy, 10, 1);
        } else if (sym == MemSymbol::B) {
          gfx.fillRect(cx - 10, cy - 10, 20, 20, 1);
        } else {
          gfx.fillTriangle(cx, cy - 11, cx - 11, cy + 9, cx + 11, cy + 9, 1);
        }
        gfx.setCursor(4, h - 8);
        gfx.print("watch!");
      } else if (s.inputPhase) {
        gfx.setCursor(30, 20);
        gfx.print("repeat it!");
        gfx.setCursor(4, h - 8);
        gfx.print("A=tap B=hold C=long");
      } else if (s.finished) {
        gfx.setCursor(28, 12);
        gfx.print("WRONG!");
        snprintf(line, sizeof(line), "missed: %c",
                 s.missed == MemSymbol::A ? 'A'
                 : s.missed == MemSymbol::B ? 'B'
                                            : 'C');
        gfx.setCursor(28, 26);
        gfx.print(line);
        snprintf(line, sizeof(line), "score: %u", (unsigned)s.score);
        gfx.setCursor(28, 38);
        gfx.print(line);
        gfx.setCursor(4, h - 8);
        gfx.print("tap: again  hold: exit");
      }
      break;
    }

    case Screen::JUMP: {
      const GameState& s = jump_.state();
      gfx.drawFastHLine(0, GameLogic::GROUND_Y + GameLogic::JUMPER_SIZE,
                        GameLogic::WIDTH, 1);
      const int jy =
          GameLogic::GROUND_Y - (int)s.jumperY - GameLogic::JUMPER_SIZE;
      gfx.fillRect(20, jy, GameLogic::JUMPER_SIZE, GameLogic::JUMPER_SIZE, 1);
      if (s.started && s.obstacleX > -GameLogic::OBSTACLE_W &&
          s.obstacleX < GameLogic::WIDTH) {
        gfx.fillRect((int)s.obstacleX,
                     GameLogic::GROUND_Y + GameLogic::JUMPER_SIZE -
                         GameLogic::OBSTACLE_H,
                     GameLogic::OBSTACLE_W, GameLogic::OBSTACLE_H, 1);
      }
      if (!s.running && s.started) {
        snprintf(line, sizeof(line), "GAME OVER  score %u",
                 (unsigned)s.score);
        gfx.setCursor(8, 2);
        gfx.print(line);
        gfx.setCursor(4, h - 8);
        gfx.print("tap: again  hold: exit");
      } else if (!s.started) {
        gfx.setCursor(20, 2);
        gfx.print("Tap to jump!");
      } else {
        snprintf(line, sizeof(line), "score %u", (unsigned)s.score);
        gfx.setCursor(4, 2);
        gfx.print(line);
      }
      break;
    }
  }
}

}  // namespace os
