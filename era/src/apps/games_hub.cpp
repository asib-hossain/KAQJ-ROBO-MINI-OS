// ============================================================
// games_hub.cpp — games hub application
// ============================================================
#include "apps/games_hub.h"

#include <stdio.h>
#include <string.h>

#include "os_core/os_constants.h"
#include "ui/list_view.h"

namespace os {

void GamesHubApp::begin() {
  screen_ = Screen::SELECT;
  selIdx_ = 0;
  exitRequested_ = false;
  pendingJumpTap_ = false;
  lastTick_ = 0;
  tiltHave_ = false;
}

void GamesHubApp::beep(uint32_t hz, uint32_t ms, uint32_t now) {
  if (!gameSounds_) return;  // Game sfx off: the hub stays fully silent
  if (audio_ != nullptr && audio_->present()) {
    audio_->startTone(hz, ms, now);
  }
}

void GamesHubApp::backToSelect(uint32_t now) {
  (void)now;
  screen_ = Screen::SELECT;
  if (audio_ != nullptr) audio_->silence();  // cut a sounding cue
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
    case GamesHubApp::IDX_GYRO:
      screen_ = Screen::GYRO;
      gyro_.reset();
      lastTick_ = 0;
      break;
    default:
      return;  // unreachable (selIdx_ < GAME_COUNT) — no accidental open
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
      // LONG_HOLD exits from the result screen (round no longer
      // active) — the same exit route as before the result-window
      // update.
      if (ev == hal::InputEvent::LONG_HOLD && !after.roundActive) {
        backToSelect(now);
        break;
      }
      // Owner update — result display duration: hold the final
      // reaction time / result on screen for RESULT_DISPLAY_MS (named
      // constant in the pure logic), then return to the hub select
      // screen automatically. Timestamp-driven: no delay(), no
      // blocking; a TAP after the logic's input guard restarts early.
      if (after.finished &&
          (int32_t)(now - reaction_.finishedAt()) >=
              (int32_t)ReactionLogic::RESULT_DISPLAY_MS) {
        backToSelect(now);
      }
      break;
    }

    case Screen::GYRO: {
      // Gyro Game (owner update): TAP = start / pause / resume /
      // restart; LONG_HOLD = the same in-game exit route as Jump.
      // Steering arrives through feedTilt (the shell pushes the gyro
      // driver's last accepted raw accel frame once per loop — a
      // read-only copy, no new I2C traffic). This screen never
      // receives gyro UP/DOWN events (acceptsGyroNav() is false
      // in-game), so tilt navigation cannot interfere with gameplay.
      if (ev == hal::InputEvent::LONG_HOLD) {
        backToSelect(now);
        break;
      }
      const GyroGameState before = gyro_.state();
      if (ev == hal::InputEvent::TAP) {
        gyro_.onTap(now);
      }
      if (gyro_.state().running && tiltHave_) {
        gyro_.tick(now, tiltAx_, tiltAy_, tiltAz_);
      }
      const GyroGameState& after = gyro_.state();
      if (after.score > before.score) {
        beep(1568, 60, now);  // collect: short high blip
      } else if (after.gameOver && !before.gameOver) {
        beep(220, 260, now);  // game over: low buzz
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
        rows[i].label = GAME_NAMES[i];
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

    case Screen::GYRO: {
      const GyroGameState& s = gyro_.state();
      if (!s.started) {
        // Title / ready screen: touch starts the game.
        gfx.setCursor(28, 4);
        gfx.print("Gyro Game");
        gfx.setCursor(2, 18);
        gfx.print("tilt: steer the box");
        gfx.setCursor(2, 30);
        gfx.print("catch dots");
        gfx.setCursor(2, 40);
        gfx.print("dodge blocks");
        gfx.setCursor(16, h - 8);
        gfx.print("tap to start");
      } else if (s.gameOver) {
        snprintf(line, sizeof(line), "GAME OVER  score %u",
                 (unsigned)s.score);
        gfx.setCursor(4, 14);
        gfx.print(line);
        snprintf(line, sizeof(line), "level %u", (unsigned)s.level);
        gfx.setCursor(36, 30);
        gfx.print(line);
        gfx.setCursor(4, h - 8);
        gfx.print("tap: again  hold: exit");
      } else if (s.paused) {
        gfx.setCursor(34, 16);
        gfx.print("PAUSED");
        gfx.setCursor(16, 32);
        gfx.print("tap to resume");
        gfx.setCursor(4, h - 8);
        gfx.print("hold: exit");
      } else {
        // HUD: score + level (game progress) above the playfield line.
        snprintf(line, sizeof(line), "score %u  Lv %u", (unsigned)s.score,
                 (unsigned)s.level);
        gfx.setCursor(2, 0);
        gfx.print(line);
        gfx.drawFastHLine(0, GyroGameLogic::HUD_H, GyroGameLogic::WIDTH, 1);
        const GyroEntity* es = gyro_.entities();
        for (uint8_t i = 0; i < GyroGameLogic::MAX_ENTITIES; i++) {
          if (!es[i].active) continue;
          const int ex = (int)es[i].x;
          const int ey = es[i].y;
          if (es[i].item) {
            // Items: round dots.
            gfx.fillCircle(ex + GyroGameLogic::ENTITY_SIZE / 2,
                           ey + GyroGameLogic::ENTITY_SIZE / 2, 2, 1);
          } else {
            // Obstacles: solid blocks.
            gfx.fillRect(ex, ey, GyroGameLogic::ENTITY_SIZE,
                         GyroGameLogic::ENTITY_SIZE, 1);
          }
        }
        // Player: hollow box with a core dot (distinct from obstacles).
        gfx.drawRect(s.playerX, s.playerY, GyroGameLogic::PLAYER_SIZE,
                     GyroGameLogic::PLAYER_SIZE, 1);
        gfx.fillRect(s.playerX + 2, s.playerY + 2, 2, 2, 1);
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
