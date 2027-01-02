// ============================================================
// games_hub.h — games hub application
//
// Three games, listed in the owner-specified order (Games Hub
// update task — exactly these three):
//   0 Jump   1 Reaction Test   2 Gyro Game
// (Tap Challenge and Memory Sequence were removed: their menu
// entries, screens and routing are gone; the now-unused pure logic
// modules were deleted with them.)
//
// Gesture language inside the hub (pattern mode, APP screen):
//   SELECT screen: TAP = next game, gyro UP/DOWN = previous/next game
//                  (0.7.0 gyro list navigation — the hub select list
//                  is gyro-navigable; in-game screens NEVER receive
//                  gyro events), MEDIUM_HOLD = open selected,
//                  LONG_HOLD = back to the menu (exit)
//   In-game:       LONG_HOLD = back to SELECT.
//   Gyro Game:     TAP = start / pause / resume / restart. Steering
//                  is the gyro roll (left/right) + pitch
//                  (forward/backward), fed read-only by the shell
//                  from the driver's last accepted sample
//                  (feedTilt) — no new I2C traffic, no synthetic
//                  navigation events.
//   Result screens: TAP = replay / restart (Reaction Test after its
//                  input guard); the Reaction Test result auto-returns
//                  to SELECT after ReactionLogic::RESULT_DISPLAY_MS.
//
// 0.3.1 navigation contract (owner-reported regression, unchanged):
//   - The shell GestureGate guarantees a menu gesture only ENTERS the
//     hub: the release of the entering press can never leak in as a
//     hub command, so no game auto-launches on entry.
//   - Only an explicit MEDIUM_HOLD on the SELECT screen launches the
//     highlighted game.
//   - Returning from a game goes back to the hub SELECT screen, not
//     to the home screen (LONG_HOLD inside a game).
//   - Jump taps are LATCHED: a TAP classified between two 33 ms game
//     ticks is queued and consumed by the next tick instead of being
//     dropped (this is why Jump previously missed most jumps).
//   - Navigation inside the hub is silent; launching a game and the
//     in-game feedback cues are gated by the Game sfx setting.
//
// All logic modules are pure and host-tested; this class only routes
// events, plays short non-blocking feedback tones and draws.
// ============================================================
#pragma once

#include <Adafruit_GFX.h>

#include "apps/app.h"
#include "apps/game_logic.h"
#include "apps/gyro_game_logic.h"
#include "apps/reaction_logic.h"
#include "hal/audio_hal.h"

namespace os {

class GamesHubApp : public App {
 public:
  GamesHubApp() = default;
  const char* id() const override { return "games"; }
  const char* title() const override { return "Games"; }
  void begin() override;
  void update(uint32_t now, hal::InputEvent ev) override;
  void draw(Adafruit_GFX& gfx) override;

  // The hub consumes the full gesture language (no shell pre-emption).
  bool consumesAllGestures() const override { return true; }
  bool exitRequested() const override { return exitRequested_; }

  // 0.7.0 gyro list navigation: ONLY the SELECT screen is a
  // selectable list. In-game screens report false, so the shell never
  // delivers a tilt while a game is running (the Gyro Game receives
  // its tilt data through the read-only feedTilt channel instead) and
  // a tilt can never leak anywhere else — active gameplay can never
  // navigate the menu or the select list.
  bool acceptsGyroNav() const override { return screen_ == Screen::SELECT; }

  // Wired by the shell after the audio HAL is created (may be nullptr).
  void bindAudio(hal::AudioOutput* audio) { audio_ = audio; }

  // Game feedback sounds setting (Settings -> Game sfx). Navigation is
  // always silent; game cues play only while this is on.
  void setGameSounds(bool on) { gameSounds_ = on; }

  // Gyro Game sensor feed: the shell calls this once per loop with the
  // gyro driver's last accepted raw accel frame (a pure copy — no new
  // I2C traffic, no additional sensor polling). The hub consumes it
  // only while the Gyro Game screen is running.
  void feedTilt(int16_t ax, int16_t ay, int16_t az) {
    tiltAx_ = ax;
    tiltAy_ = ay;
    tiltAz_ = az;
    tiltHave_ = true;
  }

  // Test / introspection.
  uint8_t selectedGame() const { return selIdx_; }
  bool inSelect() const { return screen_ == Screen::SELECT; }
  bool inGame() const { return screen_ != Screen::SELECT; }
  const GameState& jumpState() const { return jump_.state(); }
  const GyroGameState& gyroState() const { return gyro_.state(); }
  // Fixed entity pool read access (renderer uses it internally; tests
  // use it for deterministic scenario construction).
  const GyroEntity* gyroEntities() const { return gyro_.entities(); }

  static constexpr uint8_t GAME_COUNT = 3;
  // List order (owner-specified): Jump, Reaction Test, Gyro Game.
  static constexpr uint8_t IDX_JUMP = 0;
  static constexpr uint8_t IDX_REACTION = 1;
  static constexpr uint8_t IDX_GYRO = 2;
  // Exactly the three intended entries (host tests assert the names).
  static constexpr const char* GAME_NAMES[GAME_COUNT] = {
      "Jump", "Reaction Test", "Gyro Game"};

 private:
  enum class Screen : uint8_t { SELECT, REACTION, GYRO, JUMP };

  void beep(uint32_t hz, uint32_t ms, uint32_t now);
  void openGame(uint32_t now);
  void backToSelect(uint32_t now);

  Screen screen_ = Screen::SELECT;
  uint8_t selIdx_ = 0;
  bool exitRequested_ = false;
  bool gameSounds_ = true;
  bool pendingJumpTap_ = false;  // TAP latched between 33 ms game ticks
  ReactionLogic reaction_;
  GyroGameLogic gyro_;
  GameLogic jump_;
  uint32_t lastTick_ = 0;
  int16_t tiltAx_ = 0, tiltAy_ = 0, tiltAz_ = 0;
  bool tiltHave_ = false;  // true after the first shell feed
  hal::AudioOutput* audio_ = nullptr;
};

}  // namespace os
