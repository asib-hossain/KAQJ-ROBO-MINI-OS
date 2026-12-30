// ============================================================
// game_logic.h — "Jump" mini game logic (pure, host-testable)
//
// One-button arcade: the robot block jumps, obstacles scroll in,
// score increments per cleared obstacle, collision = game over.
// Deterministic (LCG obstacle spacing) so host tests are repeatable.
// The renderer (game_app) draws the logic state via GFX.
// ============================================================
#pragma once

#include <stdint.h>

namespace os {

struct GameState {
  bool running;      // false = game over (or before first input)
  bool started;
  float jumperY;     // pixels above ground (0 = on ground)
  float velocity;    // px/s (positive = up)
  uint16_t score;
  float obstacleX;   // obstacle left edge in px from screen left
  bool obstaclePassed;
  uint16_t obstaclesSpawned;
};

class GameLogic {
 public:
  static constexpr uint8_t WIDTH = 128;
  static constexpr uint8_t HEIGHT = 64;
  static constexpr uint8_t GROUND_Y = 52;      // jumper baseline (bottom px)
  static constexpr uint8_t JUMPER_SIZE = 10;
  static constexpr uint8_t OBSTACLE_W = 8;
  static constexpr uint8_t OBSTACLE_H = 12;
  static constexpr float GRAVITY = 480.0f;     // px/s^2
  static constexpr float JUMP_V = 160.0f;      // px/s impulse

  GameState& state() { return state_; }
  const GameState& state() const { return state_; }

  void reset();

  // Advance by dtMs with the current input (flap = jump request).
  void tick(uint32_t dtMs, bool flap, uint32_t now);

 private:
  void spawnObstacle();
  GameState state_{};
  uint32_t lcg_ = 1;
};

}  // namespace os
