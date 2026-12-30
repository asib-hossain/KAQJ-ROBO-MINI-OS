// ============================================================
// game_app.cpp — "Jump" game application
//
// Single-touch controls: TAP = jump. HOLD exits to the menu (handled by
// the OS shell). Brand-neutral: title/score text contains no identity.
// ============================================================
#include "apps/game_app.h"

#include <stdio.h>

namespace os {

void GameApp::begin() {
  logic_.reset();
  lastTick_ = 0;
  overSince_ = 0;
}

void GameApp::update(uint32_t now, hal::InputEvent ev) {
  if (lastTick_ == 0) lastTick_ = now;
  const uint32_t dt = now - lastTick_;
  if (dt < 33) return;  // ~30 fps
  lastTick_ = now;

  const bool flap = (ev == hal::InputEvent::TAP);
  logic_.tick(dt, flap, now);
  if (!logic_.state().running && overSince_ == 0) {
    overSince_ = now;  // shell returns to menu; timestamp kept for tests
  }
}

void GameApp::draw(Adafruit_GFX& gfx) {
  const GameState& s = logic_.state();

  gfx.fillScreen(0);
  gfx.setTextWrap(false);
  gfx.setTextColor(1);

  // Ground line.
  gfx.drawFastHLine(0, GameLogic::GROUND_Y + GameLogic::JUMPER_SIZE,
                    GameLogic::WIDTH, 1);

  // Jumper (rounded block).
  const int jy =
      GameLogic::GROUND_Y - (int)s.jumperY - GameLogic::JUMPER_SIZE;
  gfx.fillRect(20, jy, GameLogic::JUMPER_SIZE, GameLogic::JUMPER_SIZE, 1);

  // Obstacle.
  if (s.started && s.obstacleX > -GameLogic::OBSTACLE_W &&
      s.obstacleX < GameLogic::WIDTH) {
    gfx.fillRect((int)s.obstacleX,
                 GameLogic::GROUND_Y + GameLogic::JUMPER_SIZE -
                     GameLogic::OBSTACLE_H,
                 GameLogic::OBSTACLE_W, GameLogic::OBSTACLE_H, 1);
  }

  // Score / status.
  gfx.setTextSize(1);
  char line[24];
  if (!s.running && s.started) {
    snprintf(line, sizeof(line), "GAME OVER  score %u", (unsigned)s.score);
    gfx.setCursor(8, 2);
    gfx.print(line);
  } else if (!s.started) {
    gfx.setCursor(20, 2);
    gfx.print("Tap to jump!");
  } else {
    snprintf(line, sizeof(line), "score %u", (unsigned)s.score);
    gfx.setCursor(4, 2);
    gfx.print(line);
  }
}

}  // namespace os
