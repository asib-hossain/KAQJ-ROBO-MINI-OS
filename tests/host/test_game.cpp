// ============================================================
// test_game.cpp — "Jump" mini game logic (deterministic physics)
// ============================================================
#include "apps/game_logic.h"

#include "test_main.h"

using os::GameLogic;
using os::GameState;

void run_game_tests() {
  // ---- reset state ----
  GameLogic g;
  g.reset();
  CHECK(g.state().running);
  CHECK(!g.state().started);
  CHECK(g.state().score == 0);

  // ---- idle ticks do not start the run ----
  for (int i = 0; i < 10; i++) g.tick(33, false, i * 33);
  CHECK(!g.state().started);
  CHECK(g.state().running);

  // ---- first flap starts the run and jumps ----
  g.tick(33, true, 330);
  CHECK(g.state().started);
  CHECK(g.state().jumperY > 0);

  // ---- idling on the ground: run never starts, no game over ----
  GameLogic g2;
  g2.reset();
  for (int i = 0; i < 100; i++) g2.tick(33, false, i * 33);
  CHECK(!g2.state().started);
  CHECK(g2.state().running);

  // ---- idling after start: grounded jumper hits the obstacle ----
  GameLogic g3;
  g3.reset();
  g3.state().started = true;
  g3.state().obstacleX = 168;  // default first obstacle position
  g3.state().obstaclesSpawned = 1;
  g3.state().jumperY = 0;
  g3.state().velocity = 0;
  for (int i = 0; i < 100; i++) g3.tick(33, false, i * 33);
  CHECK(!g3.state().running);  // hit while standing still

  // ---- collision detection (obstacle overlaps grounded jumper) ----
  GameLogic g4;
  g4.reset();
  g4.state().started = true;
  g4.state().obstacleX = 25;
  g4.state().obstaclesSpawned = 1;
  g4.state().obstaclePassed = false;
  g4.state().jumperY = 0;
  g4.state().velocity = 0;
  g4.tick(33, false, 0);
  CHECK(!g4.state().running);

  // ---- scoring: obstacle clears a grounded jumper (already past) ----
  GameLogic g5;
  g5.reset();
  g5.state().started = true;
  g5.state().obstacleX = 10;   // obsRight = 18 < jumper left edge (20)
  g5.state().obstaclesSpawned = 1;
  g5.state().obstaclePassed = false;
  g5.state().jumperY = 0;
  g5.state().velocity = 0;
  g5.tick(33, false, 0);
  CHECK(g5.state().running);
  CHECK(g5.state().score == 1);

  // ---- jump clears an incoming obstacle (verified arc geometry) ----
  GameLogic g6;
  g6.reset();
  g6.tick(33, true, 0);        // start + jump
  g6.state().obstacleX = 35;   // incoming obstacle
  bool stillRunning = true;
  for (int i = 1; i < 200; i++) {
    g6.tick(33, true, i * 33);  // keep flapping (re-jumps only on ground)
    if (!g6.state().running) {
      stillRunning = false;
      break;
    }
  }
  CHECK(stillRunning);
  CHECK(g6.state().score >= 1);

  // ---- respawn places the next obstacle off-screen ----
  GameLogic g7;
  g7.reset();
  g7.state().started = true;
  g7.state().obstacleX = -10;   // fully scrolled out
  g7.state().obstaclesSpawned = 1;
  g7.state().obstaclePassed = true;
  g7.state().jumperY = 0;
  g7.state().velocity = 0;
  g7.tick(33, false, 0);
  CHECK(g7.state().obstaclesSpawned == 2);
  CHECK(g7.state().obstacleX > GameLogic::WIDTH);
}
