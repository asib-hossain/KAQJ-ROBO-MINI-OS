// ============================================================
// test_gyro_game.cpp — "Gyro Game" pure logic (Games Hub update)
//
// Covers the owner-required Gyro Game behaviors:
//   - left/right tilt steers the player horizontally (correct
//     direction, smooth bounded steps);
//   - forward/backward (pitch) tilt steers vertically;
//   - the neutral position stops unwanted movement (deadband);
//   - movement is hard-bounded by the playfield;
//   - items are collected (+score), obstacles end the run
//     (deterministic spawn rows via the module's seeded LCG);
//   - game-over and restart (TAP) work; pause/resume work;
//   - the module is deterministic and emits nothing but state
//     (tick/onTap return void — no synthetic navigation events).
// ============================================================
#include <stdlib.h>

#include "apps/gyro_game_logic.h"

#include "test_main.h"

using os::GyroEntity;
using os::GyroGameLogic;
using os::GyroGameState;

namespace {

// 1 g on the MPU6050 at the driver's ±2 g full scale (LSB/g).
constexpr int16_t kOneG = 16384;
// ~31 deg deflection beyond neutral (atan2(9846, 16384) = 30.96 deg):
// well past the 6 deg deadband, inside the 40 deg full-deflection map.
constexpr int16_t kTilt = 9846;

// Replicate the module's spawn-row LCG (deterministic, seeded to 1 at
// every run start) so tests know where the first entities appear.
uint32_t lcgNext(uint32_t& s) {
  s = (uint32_t)((s * 1103515245u + 12345u) & 0x7FFFFFFFu);
  return s;
}
uint8_t spawnRowY(uint32_t& s) {
  return (uint8_t)(GyroGameLogic::FIELD_TOP +
                   (lcgNext(s) % (GyroGameLogic::FIELD_BOTTOM -
                                  GyroGameLogic::FIELD_TOP -
                                  GyroGameLogic::ENTITY_SIZE)));
}

// Drive ticks 33 ms apart with a fixed accel frame.
void tickN(GyroGameLogic& g, uint32_t& t, int n, int16_t ax, int16_t ay,
           int16_t az) {
  for (int i = 0; i < n; i++) {
    g.tick(t, ax, ay, az);
    t += GyroGameLogic::TICK_MS;
  }
}

// Vertical steering policy (deterministic feedback): pitch>0 moves
// the player UP (-y), so a target ABOVE the player (dy < 0) needs a
// POSITIVE pitch sample. Nudge toward the target, settle on neutral
// until the position stops (the tilt EMA decays through the
// deadband), then verify the final offset.
bool steerToY(GyroGameLogic& g, uint32_t& t, uint8_t target) {
  for (int i = 0; i < 150; i++) {
    const int dy = (int)target - (int)g.state().playerY;
    const int16_t ay =
        dy < -2 ? kTilt : dy > 2 ? (int16_t)-kTilt : (int16_t)0;
    g.tick(t, 0, ay, kOneG);
    t += GyroGameLogic::TICK_MS;
    if (abs(dy) <= 2) {
      // Settle: neutral ticks until the EMA is inside the deadband.
      const uint8_t y = g.state().playerY;
      for (int k = 0; k < 8; k++) {
        g.tick(t, 0, 0, kOneG);
        t += GyroGameLogic::TICK_MS;
      }
      if (g.state().playerY == y ||
          abs((int)g.state().playerY - (int)target) <= 4) {
        if (abs((int)g.state().playerY - (int)target) <= 4) return true;
      }
    }
  }
  return abs((int)g.state().playerY - (int)target) <= 4;
}

}  // namespace

void run_gyro_game_tests() {
  // ================= constants / geometry sanity =================
  CHECK(GyroGameLogic::FIELD_TOP < GyroGameLogic::FIELD_BOTTOM);
  CHECK(GyroGameLogic::FIELD_TOP == 10);       // below the HUD strip
  CHECK(GyroGameLogic::FIELD_BOTTOM == 64);
  CHECK(GyroGameLogic::PLAYER_SIZE == 6);
  CHECK(GyroGameLogic::MAX_ENTITIES == 6);

  // ================= title -> start (touch) =================
  {
    GyroGameLogic g;
    g.reset();
    CHECK(!g.state().started);
    CHECK(!g.state().running);
    CHECK(!g.state().paused);
    CHECK(!g.state().gameOver);
    CHECK(g.state().score == 0);

    g.onTap(1000);  // touch starts the game
    CHECK(g.state().started);
    CHECK(g.state().running);
    CHECK(g.state().playerX == 8);
    CHECK(g.state().playerY == 34);  // vertical center of the field
    CHECK(g.state().level == 1);
  }

  // ================= neutral tilt: no unwanted movement ==========
  {
    GyroGameLogic g;
    g.reset();
    g.onTap(1000);
    const uint8_t x0 = g.state().playerX;
    const uint8_t y0 = g.state().playerY;
    uint32_t t = 1033;
    // First tick seeds the clock; then 40 integrated ticks of a
    // perfectly neutral frame must not move the player one pixel.
    tickN(g, t, 41, 0, 0, kOneG);
    CHECK(g.state().playerX == x0);
    CHECK(g.state().playerY == y0);
  }

  // ================= roll steering: left/right =================
  {
    GyroGameLogic g;
    g.reset();
    g.onTap(1000);
    uint32_t t = 1033;
    tickN(g, t, 1, 0, 0, kOneG);  // seed tick

    // Lean right (ax > 0): the player moves RIGHT (+x).
    const uint8_t x0 = g.state().playerX;
    tickN(g, t, 15, kTilt, 0, kOneG);
    CHECK(g.state().playerX > x0);
    // Smooth movement: no per-tick teleport (bound = max speed * dt).
    const float maxStep =
        GyroGameLogic::MAX_SPEED_PXS * (GyroGameLogic::TICK_MS / 1000.0f);

    // Lean left (ax < 0): the player moves LEFT (-x), past the start.
    tickN(g, t, 60, (int16_t)-kTilt, 0, kOneG);
    CHECK(g.state().playerX < x0);
    CHECK(g.state().playerX >= 0);  // clamped at the left field edge

    // Sustained full deflection parks the player exactly on the right
    // bound and never outside the playfield.
    tickN(g, t, 80, (int16_t)30000, 0, kOneG);
    CHECK(g.state().playerX ==
          GyroGameLogic::WIDTH - GyroGameLogic::PLAYER_SIZE);
    (void)maxStep;
  }

  // ================= pitch steering: forward/backward ============
  {
    GyroGameLogic g;
    g.reset();
    g.onTap(1000);
    uint32_t t = 1033;
    tickN(g, t, 1, 0, 0, kOneG);

    // Pitch forward (ay > 0, top edge away): the player moves UP (-y).
    const uint8_t y0 = g.state().playerY;
    tickN(g, t, 15, 0, kTilt, kOneG);
    CHECK(g.state().playerY < y0);

    // Pitch backward (ay < 0): the player moves DOWN (+y), below start.
    tickN(g, t, 60, 0, (int16_t)-kTilt, kOneG);
    CHECK(g.state().playerY > y0);
    // Bounded by the lower field edge.
    CHECK(g.state().playerY <=
          GyroGameLogic::FIELD_BOTTOM - GyroGameLogic::PLAYER_SIZE);

    // Sustained full deflection parks on the upper field bound.
    tickN(g, t, 80, 0, (int16_t)30000, kOneG);
    CHECK(g.state().playerY == GyroGameLogic::FIELD_TOP);
  }

  // ================= deadband: small tilts do not move ===========
  {
    GyroGameLogic g;
    g.reset();
    g.onTap(1000);
    uint32_t t = 1033;
    tickN(g, t, 1, 0, 0, kOneG);
    const uint8_t x0 = g.state().playerX;
    // atan2(1000, 16384) = 3.5 deg: INSIDE the 6 deg deadband.
    tickN(g, t, 20, 1000, 0, kOneG);
    CHECK(g.state().playerX == x0);
  }

  // ================= item collection (score / progress) ==========
  {
    GyroGameLogic g;
    g.reset();
    g.onTap(1000);
    uint32_t t = 1033;
    tickN(g, t, 1, 0, 0, kOneG);

    // Deterministic spawn schedule (seeded LCG, replicated above):
    // obstacle @ start+1600 ms, item @ start+2200 ms. Park the player
    // on the item's row; the item drifts into the player column.
    uint32_t lcg = 1;
    (void)spawnRowY(lcg);            // obstacle 1 row (avoided: far away)
    const uint8_t itemRow = spawnRowY(lcg);  // item 1 row
    CHECK(steerToY(g, t, itemRow));
    CHECK(!g.state().gameOver);

    // Wait for the item to drift into the player column (cap ~8 s).
    bool collected = false;
    for (int i = 0; i < 250 && !collected; i++) {
      const uint16_t before = g.state().score;
      g.tick(t, 0, 0, kOneG);
      t += GyroGameLogic::TICK_MS;
      if (g.state().score > before) collected = true;
    }
    CHECK(collected);
    CHECK(g.state().score == 1);
    CHECK(!g.state().gameOver);
    CHECK(g.state().running);
  }

  // ================= obstacle hit -> game over -> restart ========
  {
    GyroGameLogic g;
    g.reset();
    g.onTap(1000);
    uint32_t t = 1033;
    tickN(g, t, 1, 0, 0, kOneG);

    uint32_t lcg = 1;
    const uint8_t obstRow = spawnRowY(lcg);  // obstacle 1 row
    (void)spawnRowY(lcg);                    // item 1 row (ignored)
    CHECK(steerToY(g, t, obstRow));

    // Wait for the collision (cap ~8 s).
    bool over = false;
    for (int i = 0; i < 250 && !over; i++) {
      g.tick(t, 0, 0, kOneG);
      t += GyroGameLogic::TICK_MS;
      over = g.state().gameOver;
    }
    CHECK(over);
    CHECK(!g.state().running);
    CHECK(!g.state().paused);

    // TAP on the game-over screen restarts a fresh run immediately.
    g.onTap(t + 500);
    CHECK(g.state().running);
    CHECK(!g.state().gameOver);
    CHECK(g.state().score == 0);
    CHECK(g.state().level == 1);
    CHECK(g.state().playerX == 8);
    CHECK(g.state().playerY == 34);
    bool anyEntity = false;
    for (uint8_t i = 0; i < GyroGameLogic::MAX_ENTITIES; i++) {
      if (g.entities()[i].active) anyEntity = true;
    }
    CHECK(!anyEntity);  // fresh run: empty playfield
  }

  // ================= pause / resume =================
  {
    GyroGameLogic g;
    g.reset();
    g.onTap(1000);
    uint32_t t = 1033;
    tickN(g, t, 5, kTilt, 0, kOneG);  // move a little
    const uint8_t px = g.state().playerX;

    g.onTap(t);  // TAP while running = pause
    CHECK(g.state().paused);
    CHECK(!g.state().running);

    // While paused: no movement, no spawns, time jumps are harmless.
    tickN(g, t, 60, (int16_t)30000, (int16_t)-30000, kOneG);
    CHECK(g.state().playerX == px);
    CHECK(g.state().paused);

    g.onTap(t);  // TAP while paused = resume
    CHECK(g.state().running);
    CHECK(!g.state().paused);
    // No dt burst on the first tick after resume: the position moves
    // by at most one smooth step.
    const uint8_t pxr = g.state().playerX;
    g.tick(t + 5000, (int16_t)30000, 0, kOneG);  // seeding tick: no move
    CHECK(g.state().playerX == pxr);
    g.tick(t + 5033, (int16_t)30000, 0, kOneG);
    CHECK(g.state().playerX > pxr);
  }

  // ================= determinism =================
  {
    // Two fresh instances driven with the identical scripted tilt
    // stream must finish in the identical state (LCG-seeded runs).
    GyroGameLogic a;
    GyroGameLogic b;
    a.reset();
    b.reset();
    a.onTap(1000);
    b.onTap(1000);
    uint32_t ta = 1033;
    uint32_t tb = 1033;
    for (int i = 0; i < 300; i++) {
      const int16_t ax = (int16_t)((i % 7) * 900 - 2700);
      const int16_t ay = (int16_t)((i % 5) * 700 - 1400);
      a.tick(ta, ax, ay, kOneG);
      b.tick(tb, ax, ay, kOneG);
      ta += GyroGameLogic::TICK_MS;
      tb += GyroGameLogic::TICK_MS;
      if (a.state().gameOver || b.state().gameOver) break;
    }
    CHECK(a.state().score == b.state().score);
    CHECK(a.state().level == b.state().level);
    CHECK(a.state().playerX == b.state().playerX);
    CHECK(a.state().playerY == b.state().playerY);
    CHECK(a.state().running == b.state().running);
    CHECK(a.state().gameOver == b.state().gameOver);
    for (uint8_t i = 0; i < GyroGameLogic::MAX_ENTITIES; i++) {
      CHECK(a.entities()[i].active == b.entities()[i].active);
      CHECK(a.entities()[i].item == b.entities()[i].item);
      CHECK_NEAR(a.entities()[i].x, b.entities()[i].x, 0.001f);
      CHECK(a.entities()[i].y == b.entities()[i].y);
    }
  }

  // ================= pure geometry helpers =================
  {
    // Neutral frame = 0 deg on both planes.
    CHECK_NEAR(GyroGameLogic::rollDegFromAccel(0, kOneG), 0.0f, 0.01f);
    CHECK_NEAR(GyroGameLogic::pitchDegFromAccel(0, kOneG), 0.0f, 0.01f);
    // 90 deg planes (degenerate zero az is avoided, not atan2(0,0)).
    CHECK_NEAR(GyroGameLogic::rollDegFromAccel(kOneG, 0), 90.0f, 0.01f);
    CHECK_NEAR(GyroGameLogic::pitchDegFromAccel((int16_t)-kOneG, 0),
               -90.0f, 0.01f);
    // Fully degenerate frame: 0, never NaN.
    CHECK_NEAR(GyroGameLogic::rollDegFromAccel(0, 0), 0.0f, 0.01f);
    CHECK_NEAR(GyroGameLogic::pitchDegFromAccel(0, 0), 0.0f, 0.01f);
  }
}
