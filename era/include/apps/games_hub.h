// ============================================================
// games_hub.h — touch-only games hub application
//
// Four games playable with the single TTP223 sensor only, listed in
// the owner-specified order:
//   0 Jump            1 Reaction Test
//   2 Tap Challenge   3 Memory Sequence
//
// Gesture language inside the hub (pattern mode, APP screen):
//   SELECT screen: TAP = next game, gyro UP/DOWN = previous/next game
//                  (0.7.0 gyro list navigation — the hub select list
//                  is gyro-navigable; in-game screens NEVER receive
//                  gyro events), MEDIUM_HOLD = open selected,
//                  LONG_HOLD = back to the menu (exit)
//   In-game:       game inputs are TAP / MEDIUM_HOLD / LONG_HOLD /
//                  PRESS (game-specific); LONG_HOLD = back to SELECT
//                  EXCEPT Memory, where LONG_HOLD is symbol C and
//                  exit happens from the result screen.
//   Result screens: TAP = replay / restart.
//
// 0.3.1 navigation contract (owner-reported regression):
//   - The shell GestureGate guarantees a menu gesture only ENTERS the
//     hub: the release of the entering press can never leak in as a
//     hub command, so no game auto-launches on entry.
//   - Only an explicit MEDIUM_HOLD on the SELECT screen launches the
//     highlighted game.
//   - Returning from a game goes back to the hub SELECT screen, not
//     to the home screen (LONG_HOLD inside a game, where the game
//     does not consume it).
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
#include "apps/memory_logic.h"
#include "apps/reaction_logic.h"
#include "apps/tap_logic.h"
#include "hal/audio_hal.h"
#include "hal/tune.h"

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
  // delivers a tilt while a game is running (game inputs stay
  // touch-only) and a tilt can never leak anywhere else.
  bool acceptsGyroNav() const override { return screen_ == Screen::SELECT; }

  // Wired by the shell after the audio HAL is created (may be nullptr).
  void bindAudio(hal::AudioOutput* audio) { audio_ = audio; }

  // Game feedback sounds setting (Settings -> Game sfx). Navigation is
  // always silent; game cues play only while this is on.
  void setGameSounds(bool on) { gameSounds_ = on; }

  // Test / introspection.
  uint8_t selectedGame() const { return selIdx_; }
  bool inSelect() const { return screen_ == Screen::SELECT; }
  bool inGame() const { return screen_ != Screen::SELECT; }
  const GameState& jumpState() const { return jump_.state(); }

  static constexpr uint8_t GAME_COUNT = 4;
  // List order (owner-specified): Jump, Reaction, Tap, Memory.
  static constexpr uint8_t IDX_JUMP = 0;
  static constexpr uint8_t IDX_REACTION = 1;
  static constexpr uint8_t IDX_TAPCH = 2;
  static constexpr uint8_t IDX_MEMORY = 3;

 private:
  enum class Screen : uint8_t { SELECT, REACTION, TAPCH, MEMORY, JUMP };

  void beep(uint32_t hz, uint32_t ms, uint32_t now);
  void tickTune(uint32_t now);
  void openGame(uint32_t now);
  void backToSelect(uint32_t now);

  Screen screen_ = Screen::SELECT;
  uint8_t selIdx_ = 0;
  bool exitRequested_ = false;
  bool gameSounds_ = true;
  bool pendingJumpTap_ = false;  // TAP latched between 33 ms game ticks
  ReactionLogic reaction_;
  TapLogic tap_;
  MemoryLogic memory_;
  GameLogic jump_;
  uint32_t lastTick_ = 0;
  hal::TuneSequencer tune_;
  hal::AudioOutput* audio_ = nullptr;
};

}  // namespace os
