// ============================================================
// game_logic.cpp — "Jump" mini game logic
// ============================================================
#include "apps/game_logic.h"

#include <math.h>

namespace os {

void GameLogic::reset() {
  state_.running = true;
  state_.started = false;
  state_.jumperY = 0;
  state_.velocity = 0;
  state_.score = 0;
  state_.obstacleX = -1;
  state_.obstaclePassed = false;
  state_.obstaclesSpawned = 0;
  lcg_ = 1;
}

void GameLogic::spawnObstacle() {
  // LCG for deterministic spacing (host-testable).
  lcg_ = (uint32_t)((lcg_ * 1103515245u + 12345u) & 0x7FFFFFFFu);
  const uint16_t gap = 70 + (lcg_ % 60);  // px travel before next obstacle
  state_.obstacleX = (float)(WIDTH + gap);
  state_.obstaclesSpawned++;
  state_.obstaclePassed = false;
}

void GameLogic::tick(uint32_t dtMs, bool flap, uint32_t now) {
  (void)now;
  if (!state_.running) return;

  const float dt = dtMs / 1000.0f;
  if (dt <= 0) return;

  // First input starts the run (and jumps).
  if (!state_.started) {
    if (!flap) return;
    state_.started = true;
    state_.obstacleX = (float)(WIDTH + 40);
    state_.obstaclesSpawned = 1;
    state_.obstaclePassed = false;
  }

  // Jump impulse only from the ground.
  if (flap && state_.jumperY <= 0.0f) {
    state_.velocity = JUMP_V;
  }

  // Physics.
  state_.velocity -= GRAVITY * dt;
  state_.jumperY += state_.velocity * dt;
  if (state_.jumperY < 0) {
    state_.jumperY = 0;
    state_.velocity = 0;
  }

  // Obstacle motion (only while started).
  if (state_.started) {
    state_.obstacleX -= 60.0f * dt;  // scroll speed px/s

    const float jumperLeft = 20.0f;
    const float jumperRight = jumperLeft + JUMPER_SIZE;
    const float obsRight = state_.obstacleX + OBSTACLE_W;

    // Collision (jumper occupies ground level when jumperY < obstacle height).
    if (obsRight >= jumperLeft && state_.obstacleX <= jumperRight &&
        state_.jumperY < (float)OBSTACLE_H) {
      state_.running = false;
      return;
    }

    // Cleared.
    if (!state_.obstaclePassed && obsRight < jumperLeft) {
      state_.obstaclePassed = true;
      state_.score++;
    }

    // Respawn off-screen left.
    if (state_.obstacleX < -OBSTACLE_W) {
      spawnObstacle();
    }
  }
}

}  // namespace os
