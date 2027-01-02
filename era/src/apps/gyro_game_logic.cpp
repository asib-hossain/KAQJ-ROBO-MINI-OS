// ============================================================
// gyro_game_logic.cpp — "Gyro Game" logic
//
// Implementation notes:
//   - the tilt angles use the SAME conversion family as the nav
//     engine and the Phase 1A eye-follow mapper (atan2f of the accel
//     pair, degrees), so host and firmware see identical geometry;
//     the axes are fed by the shell's wiring (roll = ax/az, pitch =
//     ay/az on the default mount), never by this module reading
//     navigation state;
//   - the tick is cadence-limited (one integration per TICK_MS) and
//     dt-capped (a host test jumping the clock, or a stalled loop,
//     can never teleport the player or the entities);
//   - entity drift accumulates in float and renders from the rounded
//     position, so slow speeds still move smoothly at 33 ms ticks;
//   - wrap-safe timestamps: the same (int32_t)(now - then) >= 0
//     comparison convention the rest of the firmware uses.
// ============================================================
#include "apps/gyro_game_logic.h"

#include <math.h>

namespace os {

namespace {
constexpr float kDegPerRad = 180.0f / 3.14159265358979323846f;
}

float GyroGameLogic::rollDegFromAccel(int16_t ax, int16_t az) {
  if (ax == 0 && az == 0) return 0.0f;  // degenerate frame (never atan2(0,0))
  return atan2f((float)ax, (float)az) * kDegPerRad;
}

float GyroGameLogic::pitchDegFromAccel(int16_t ay, int16_t az) {
  if (ay == 0 && az == 0) return 0.0f;
  return atan2f((float)ay, (float)az) * kDegPerRad;
}

void GyroGameLogic::reset() {
  s_ = GyroGameState{};
  for (uint8_t i = 0; i < MAX_ENTITIES; i++) {
    ents_[i] = GyroEntity{};  // fully zeroed: deterministic inactive slots
  }
  rollEma_ = 0.0f;
  pitchEma_ = 0.0f;
  seeded_ = false;
  haveTick_ = false;
  lastTickMs_ = 0;
  nextItemAt_ = 0;
  nextObstAt_ = 0;
  lcg_ = 1;
}

void GyroGameLogic::startRun(uint32_t now) {
  s_.started = true;
  s_.running = true;
  s_.paused = false;
  s_.gameOver = false;
  s_.score = 0;
  s_.level = 1;
  s_.playerX = 8;
  s_.playerY = (uint8_t)(FIELD_TOP +
                         (FIELD_BOTTOM - FIELD_TOP - PLAYER_SIZE) / 2);
  for (uint8_t i = 0; i < MAX_ENTITIES; i++) {
    ents_[i] = GyroEntity{};  // fresh run: empty, fully zeroed playfield
  }
  nextItemAt_ = now + ITEM_SPAWN_MS;
  nextObstAt_ = now + OBSTACLE_SPAWN_MS;
  haveTick_ = false;  // no dt burst on the first tick of the run
  seeded_ = false;    // re-seed the tilt filters (neutral start)
  lcg_ = 1;           // deterministic run (host-testable)
}

void GyroGameLogic::onTap(uint32_t now) {
  if (s_.gameOver || !s_.started) {
    startRun(now);  // title -> start; game over -> play again
    return;
  }
  if (s_.running) {
    s_.running = false;
    s_.paused = true;
    return;
  }
  if (s_.paused) {
    s_.paused = false;
    s_.running = true;
    haveTick_ = false;  // re-seed the clock: no dt burst after a pause
  }
}

float GyroGameLogic::speedFor(float deg) const {
  const float a = fabsf(deg);
  if (a <= DEADBAND_DEG) return 0.0f;  // neutral: no unwanted movement
  float frac = (a - DEADBAND_DEG) / (FULL_TILT_DEG - DEADBAND_DEG);
  if (frac > 1.0f) frac = 1.0f;
  return frac * MAX_SPEED_PXS;
}

float GyroGameLogic::speedSigned(float deg) const {
  // Deadband + linear magnitude map, with the tilt's SIGN preserved
  // (speedFor alone is a magnitude — the steering direction comes
  // from the sign of the filtered angle).
  const float s = speedFor(deg);
  return (deg < 0.0f) ? -s : s;
}

void GyroGameLogic::spawn(bool item) {
  for (uint8_t i = 0; i < MAX_ENTITIES; i++) {
    if (ents_[i].active) continue;
    // Deterministic LCG (same family as GameLogic's obstacle spacing).
    lcg_ = (uint32_t)((lcg_ * 1103515245u + 12345u) & 0x7FFFFFFFu);
    const uint8_t span = FIELD_BOTTOM - FIELD_TOP - ENTITY_SIZE;
    ents_[i].x = (float)(WIDTH + 2);
    ents_[i].y = (uint8_t)(FIELD_TOP + (lcg_ % span));
    ents_[i].item = item;
    ents_[i].active = true;
    return;
  }
  // Pool full: skip the spawn (next window retries) — never allocate.
}

bool GyroGameLogic::hitsPlayer(const GyroEntity& e) const {
  return e.x < (float)(s_.playerX + PLAYER_SIZE) &&
         e.x + (float)ENTITY_SIZE > (float)s_.playerX &&
         e.y < (uint8_t)(s_.playerY + PLAYER_SIZE) &&
         (uint8_t)(e.y + ENTITY_SIZE) > s_.playerY;
}

void GyroGameLogic::tick(uint32_t now, int16_t ax, int16_t ay, int16_t az) {
  if (!s_.running) return;

  // Tilt smoothing (EMA on both steering axes; the first frame seeds
  // the filters so a tilted start does not ramp in).
  const float roll = rollDegFromAccel(ax, az);
  const float pitch = pitchDegFromAccel(ay, az);
  if (!seeded_) {
    rollEma_ = roll;
    pitchEma_ = pitch;
    seeded_ = true;
  } else {
    rollEma_ += EMA_ALPHA * (roll - rollEma_);
    pitchEma_ += EMA_ALPHA * (pitch - pitchEma_);
  }

  if (!haveTick_) {
    lastTickMs_ = now;
    haveTick_ = true;
    return;  // seeding tick: no integration yet
  }
  uint32_t dtMs = now - lastTickMs_;
  if (dtMs < TICK_MS) return;  // internal ~30 Hz cadence
  if (dtMs > MAX_TICK_DT_MS) dtMs = MAX_TICK_DT_MS;
  lastTickMs_ = now;
  const float dt = (float)dtMs / 1000.0f;

  // Player movement: deadband + linear tilt map, integrated smoothly,
  // hard-clamped to the playfield (movement is bounded by the game
  // area no matter how far the robot is tilted).
  const float r = INVERT_X ? -rollEma_ : rollEma_;
  const float p = INVERT_Y ? -pitchEma_ : pitchEma_;
  const float vx = speedSigned(r);   // roll > 0 = lean right = +x
  const float vy = -speedSigned(p);  // pitch > 0 = top away = -y (up)
  float nx = (float)s_.playerX + vx * dt;
  float ny = (float)s_.playerY + vy * dt;
  if (nx < 0.0f) nx = 0.0f;
  if (nx > (float)(WIDTH - PLAYER_SIZE)) nx = (float)(WIDTH - PLAYER_SIZE);
  if (ny < (float)FIELD_TOP) ny = (float)FIELD_TOP;
  if (ny > (float)(FIELD_BOTTOM - PLAYER_SIZE)) {
    ny = (float)(FIELD_BOTTOM - PLAYER_SIZE);
  }
  s_.playerX = (uint8_t)(nx + 0.5f);
  s_.playerY = (uint8_t)(ny + 0.5f);

  // Entity spawning (fixed cadence, deterministic pool placement).
  if ((int32_t)(now - nextItemAt_) >= 0) {
    spawn(true);
    nextItemAt_ = now + ITEM_SPAWN_MS;
  }
  if ((int32_t)(now - nextObstAt_) >= 0) {
    spawn(false);
    nextObstAt_ = now + OBSTACLE_SPAWN_MS;
  }

  // Entity drift + collisions (collect items, dodge blocks).
  const float drift =
      (BASE_SPEED_PXS + (float)(s_.level - 1) * LEVEL_SPEED_STEP) * dt;
  for (uint8_t i = 0; i < MAX_ENTITIES; i++) {
    GyroEntity& e = ents_[i];
    if (!e.active) continue;
    e.x -= drift;
    if (e.x < -(float)ENTITY_SIZE) {
      e.active = false;  // drifted off the left edge
      continue;
    }
    if (hitsPlayer(e)) {
      e.active = false;
      if (e.item) {
        s_.score++;
        const uint16_t lvl = 1 + s_.score / SCORES_PER_LEVEL;
        s_.level = lvl > MAX_LEVEL ? MAX_LEVEL : (uint8_t)lvl;
      } else {
        s_.running = false;
        s_.gameOver = true;  // one-hit rule, same as Jump
        return;
      }
    }
  }
}

}  // namespace os
