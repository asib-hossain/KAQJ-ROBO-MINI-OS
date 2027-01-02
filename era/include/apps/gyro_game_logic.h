// ============================================================
// gyro_game_logic.h — "Gyro Game" logic (pure, host-testable)
//
// Owner update (Games Hub task): a simple tilt-controlled game on
// the existing MPU6050. The player steers a small box with the
// robot's tilt, collects dots (+1 score) and dodges blocks
// (collision = game over), exactly like Jump's one-hit rule.
//
// CONTROLS (documented mapping, HARDWARE-PENDING sign confirmation
// — the same one-line hardware fix pattern as EyeFollowTune::invert):
//   roll  = atan2(ax, az): lean LEFT/RIGHT steers the player
//          horizontally (roll > 0 = right on screen).
//   pitch = atan2(ay, az): tilt FORWARD/BACKWARD steers vertically
//          (pitch > 0 = top edge away = player moves UP — the
//          "push the joystick forward" metaphor).
//   Both axes share a small deadband around neutral and a linear
//   speed map capped at MAX_SPEED_PXS, integrated per 33 ms tick —
//   smooth movement, never sudden jumps.
//
// SEPARATION FROM GYRO NAVIGATION (architecture requirement):
//   - this module is PURE and emits NOTHING: tick()/onTap() return
//     void; the only output is the game state. It cannot produce a
//     navigation event, and the shell routes tilts into games only
//     through App::acceptsGyroNav() — the hub reports false on every
//     in-game screen, so an active Gyro Game can never navigate the
//     menu or the hub select list;
//   - the tilt data is the RAW accel frame the gyro driver ALREADY
//     read for navigation (read-only lastSample() copy, pushed into
//     the hub by the shell once per loop). No second I2C driver, no
//     additional sensor polling, no synthetic gyro navigation events;
//   - nothing here touches the tilt engine, thresholds, calibration,
//     wake policy or Dizzy detection.
//
// Gameplay: entities spawn at the right edge and drift left; items
// are collected on contact (+1 score, level up every SCORES_PER_LEVEL
// raises the drift speed — the visible game progress), obstacles end
// the run. TAP = start / pause / resume / restart; LONG_HOLD exits
// (hub-level, same route as Jump). Deterministic LCG so host tests
// are repeatable. Fixed entity pool — no dynamic allocation.
// ============================================================
#pragma once

#include <stdint.h>

namespace os {

struct GyroGameState {
  bool started;    // false = title screen (before the first TAP)
  bool running;    // gameplay active (started, not paused, not over)
  bool paused;
  bool gameOver;
  uint8_t playerX;  // player box top-left (px)
  uint8_t playerY;
  uint16_t score;
  uint8_t level;    // speed tier: 1 + score / SCORES_PER_LEVEL (capped)
};

struct GyroEntity {
  float x;         // left edge px (float: sub-pixel drift accumulation)
  uint8_t y;       // top edge px
  bool item;       // true = collectible (+1 score), false = obstacle
  bool active;
};

class GyroGameLogic {
 public:
  // Geometry (128x64 monochrome, HUD strip reserved on top).
  static constexpr uint8_t WIDTH = 128;
  static constexpr uint8_t HEIGHT = 64;
  static constexpr uint8_t PLAYER_SIZE = 6;
  static constexpr uint8_t ENTITY_SIZE = 5;
  static constexpr uint8_t HUD_H = 9;
  static constexpr uint8_t FIELD_TOP = HUD_H + 1;  // playfield upper bound
  static constexpr uint8_t FIELD_BOTTOM = HEIGHT;  // exclusive lower bound

  // Tilt mapping (same accel-angle family as the nav engine and the
  // Phase 1A eye-follow mapper: atan2 pair in degrees).
  static constexpr float EMA_ALPHA = 0.35f;    // tilt smoothing
  static constexpr float DEADBAND_DEG = 6.0f;  // neutral zone (no motion)
  static constexpr float FULL_TILT_DEG = 40.0f;  // full-speed deflection
  static constexpr float MAX_SPEED_PXS = 90.0f;  // px/s at full deflection

  // HARDWARE-PENDING sign corrections (one-line flips; see header).
  static constexpr bool INVERT_X = false;
  static constexpr bool INVERT_Y = false;

  // Gameplay tuning.
  static constexpr uint32_t TICK_MS = 33;          // ~30 Hz game tick
  static constexpr uint32_t MAX_TICK_DT_MS = 100;  // dt cap (stall safety)
  static constexpr uint8_t MAX_ENTITIES = 6;       // fixed pool, no heap
  static constexpr uint32_t ITEM_SPAWN_MS = 2200;
  static constexpr uint32_t OBSTACLE_SPAWN_MS = 1600;
  static constexpr float BASE_SPEED_PXS = 34.0f;   // entity drift, level 1
  static constexpr float LEVEL_SPEED_STEP = 10.0f; // drift per extra level
  static constexpr uint16_t SCORES_PER_LEVEL = 5;
  static constexpr uint8_t MAX_LEVEL = 8;

  const GyroGameState& state() const { return s_; }

  // Active-entity read access for the renderer and host tests (fixed
  // pool; entries with active == false are unused slots).
  const GyroEntity* entities() const { return ents_; }

  void reset();  // fresh title state (the hub calls this on open)

  // Touch actions (the hub routes TAP here). Title: start. Running:
  // pause. Paused: resume (no dt burst on the first tick after
  // resuming). Game over: restart a fresh run.
  void onTap(uint32_t now);

  // One game tick with the latest accepted raw accel frame (the same
  // sample the driver already read — read-only feed). Emits nothing:
  // no events, no navigation, state changes only. Internally
  // cadence-limited to TICK_MS and dt-capped for stall safety.
  void tick(uint32_t now, int16_t ax, int16_t ay, int16_t az);

  // Pure geometry helpers (public for host tests). atan2(0, 0) is
  // avoided (returns 0) — same convention as EyeFollow::rollDegFromAccel.
  static float rollDegFromAccel(int16_t ax, int16_t az);
  static float pitchDegFromAccel(int16_t ay, int16_t az);

 private:
  void startRun(uint32_t now);
  float speedFor(float deg) const;      // deadband + linear map (>= 0)
  float speedSigned(float deg) const;   // same map, sign preserved
  void spawn(bool item);
  bool hitsPlayer(const GyroEntity& e) const;

  GyroGameState s_{};
  GyroEntity ents_[MAX_ENTITIES];
  float rollEma_ = 0.0f;
  float pitchEma_ = 0.0f;
  bool seeded_ = false;       // tilt filters seeded by the first frame
  bool haveTick_ = false;     // first tick seeds the clock (dt = 0)
  uint32_t lastTickMs_ = 0;
  uint32_t nextItemAt_ = 0;
  uint32_t nextObstAt_ = 0;
  uint32_t lcg_ = 1;
};

}  // namespace os
