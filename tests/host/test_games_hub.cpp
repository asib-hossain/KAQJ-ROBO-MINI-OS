// ============================================================
// test_games_hub.cpp — games hub (Games Hub update task):
//   - exactly the three intended entries (Jump, Reaction Test,
//     Gyro Game); the removed games cannot be selected;
//   - Reaction Test result screen: named-constant display window,
//     auto-return after the timeout, early continue on touch, the
//     anti-double-touch guard (pure logic + hub level);
//   - Gyro Game hub routing: select, start via touch, read-only
//     tilt feed, no navigation while playing, pause, game over,
//     restart, exit route;
//   - Jump regression (entry + tap latch) and the Game sfx gate;
//   - Gesture gate replay of the entering-press leak.
// ============================================================
#include "apps/games_hub.h"
#include "apps/reaction_logic.h"
#include "hal/touch_decoder.h"
#include "os_core/gesture_gate.h"

#include "os_config/hardware_profiles_gen.h"

#include "test_main.h"

#include <string.h>

using hal::InputEvent;
using os::ReactionLogic;

namespace {

// 1 g at the driver's ±2 g full scale; ~31 deg steering deflection.
constexpr int16_t kOneG = 16384;
constexpr int16_t kTilt = 9846;

// Drive the hub's Gyro Game screen: feed one tilt sample and one
// update per 33 ms step.
void gyroTick(os::GamesHubApp& hub, uint32_t& t, int16_t ax, int16_t ay) {
  hub.feedTilt(ax, ay, kOneG);
  hub.update(t, InputEvent::NONE);
  t += 33;
}

// Pursue the nearest obstacle still right of the player: align the
// player's row with the obstacle's row every 33 ms tick (the player
// steers ~3x faster than the entities drift, so the alignment is
// exact by the time the obstacle crosses the player column — collision
// is guaranteed regardless of EMA settle precision). Returns true on
// game over.
bool pursueObstacle(os::GamesHubApp& hub, uint32_t& t, int maxTicks) {
  for (int i = 0; i < maxTicks; i++) {
    int targetY = (int)hub.gyroState().playerY;  // hold if nothing ahead
    int bestDx = 1 << 30;
    for (uint8_t k = 0; k < os::GyroGameLogic::MAX_ENTITIES; k++) {
      const os::GyroEntity& e = hub.gyroEntities()[k];
      if (!e.active || e.item) continue;
      const int dx = (int)e.x - (int)hub.gyroState().playerX;
      if (dx > 0 && dx < bestDx) {
        bestDx = dx;
        targetY = e.y;
      }
    }
    const int dy = targetY - (int)hub.gyroState().playerY;
    const int16_t ay =
        dy < -1 ? kTilt : dy > 1 ? (int16_t)-kTilt : (int16_t)0;
    gyroTick(hub, t, 0, ay);
    if (hub.gyroState().gameOver) return true;
  }
  return hub.gyroState().gameOver;
}

// Drive an open Reaction Test to its result screen (GO caught).
// Returns the hub time cursor; the caller knows reaction finishedAt.
uint32_t driveReactionToResult(os::GamesHubApp& hub, uint32_t t) {
  uint32_t now = t;
  // Waiting phase: any PRESS is a false start, so drive to GO silent.
  while (!hub.inSelect() && now < t + 20000) {
    hub.update(now, InputEvent::NONE);
    now += 10;
  }
  hub.update(now, InputEvent::PRESS);  // catch -> result screen
  return now;
}

}  // namespace

void run_games_hub_tests() {
  // ================= Reaction Test (pure logic) =================
  {
    ReactionLogic r;
    r.reset(1000);
    CHECK(r.state().roundActive);
    CHECK(r.state().waiting);
    CHECK(!r.state().goShown);

    // False start: any contact during the wait phase (instant PRESS).
    r.update(2000, InputEvent::PRESS);
    CHECK(r.state().finished);
    CHECK(r.state().falseStart);
    CHECK(!r.state().roundActive);
    CHECK(r.finishedAt() == 2000);

    // Owner update — anti-double-touch guard: the ending contact's own
    // release TAP arrives right after the result appeared; it must NOT
    // restart the round the instant the result is shown.
    r.update(2100, InputEvent::TAP);  // inside the guard window
    CHECK(r.state().finished);
    CHECK(!r.state().roundActive);

    // TAP after the guard window restarts a clean round (early
    // continue — the user never waits out the full display window).
    r.update(2000 + ReactionLogic::RESULT_GUARD_MS, InputEvent::TAP);
    CHECK(r.state().roundActive);
    CHECK(r.state().waiting);
    CHECK(!r.state().falseStart);

    // Drive to GO with no contact, then catch it.
    uint32_t t = 2700;
    while (r.state().waiting && t < 20000) {
      r.update(t, InputEvent::NONE);
      t += 10;
    }
    CHECK(r.state().goShown);
    const uint32_t goShownAt = t - 10;
    r.update(goShownAt + 123, InputEvent::PRESS);
    CHECK(r.state().finished);
    CHECK(!r.state().falseStart);
    CHECK(r.state().reactionMs == 123);
    CHECK(!r.state().roundActive);
    CHECK(r.finishedAt() == goShownAt + 123);

    // The guard also covers the catch contact's release TAP...
    r.update(goShownAt + 200, InputEvent::TAP);
    CHECK(r.state().finished);
    // ...and a TAP after the guard restarts.
    r.update(goShownAt + 1000, InputEvent::TAP);
    CHECK(r.state().roundActive && r.state().waiting);

    // Named constants (owner requirement: adjustable in one place).
    CHECK(ReactionLogic::RESULT_DISPLAY_MS == 5000);
    CHECK(ReactionLogic::RESULT_GUARD_MS < ReactionLogic::RESULT_DISPLAY_MS);
  }

  // ================= Games Hub: exactly the three entries =========
  {
    CHECK(os::GamesHubApp::GAME_COUNT == 3);
    CHECK(strcmp(os::GamesHubApp::GAME_NAMES[0], "Jump") == 0);
    CHECK(strcmp(os::GamesHubApp::GAME_NAMES[1], "Reaction Test") == 0);
    CHECK(strcmp(os::GamesHubApp::GAME_NAMES[2], "Gyro Game") == 0);

    os::GamesHubApp hub;
    hub.begin();
    CHECK(hub.inSelect());
    CHECK(hub.selectedGame() == os::GamesHubApp::IDX_JUMP);
    CHECK(!hub.exitRequested());
    CHECK(hub.consumesAllGestures());

    // SELECT: TAP cycles EXACTLY the three entries (owner order:
    // Jump -> Reaction Test -> Gyro Game -> wrap), and nothing else.
    hub.update(1000, InputEvent::TAP);
    CHECK(hub.selectedGame() == os::GamesHubApp::IDX_REACTION);
    hub.update(1100, InputEvent::TAP);
    CHECK(hub.selectedGame() == os::GamesHubApp::IDX_GYRO);
    hub.update(1200, InputEvent::TAP);
    CHECK(hub.selectedGame() == os::GamesHubApp::IDX_JUMP);  // wrap: 3 only
    // Gyro UP steps back: Jump -> Gyro Game (wrap backward).
    hub.update(1300, InputEvent::UP);
    CHECK(hub.selectedGame() == os::GamesHubApp::IDX_GYRO);
    hub.update(1400, InputEvent::UP);
    CHECK(hub.selectedGame() == os::GamesHubApp::IDX_REACTION);
    // Gyro DOWN = next game (same step as TAP, silent).
    hub.update(1500, InputEvent::DOWN);
    CHECK(hub.selectedGame() == os::GamesHubApp::IDX_GYRO);

    // Removed games cannot be selected: cycling ten steps from any
    // index only ever visits {0, 1, 2}.
    for (int i = 0; i < 10; i++) {
      hub.update(1600 + (uint32_t)i * 10, InputEvent::TAP);
      CHECK(hub.selectedGame() <= os::GamesHubApp::IDX_GYRO);
    }
    CHECK(hub.selectedGame() == os::GamesHubApp::IDX_JUMP);  // period 3

    // SELECT: LONG_HOLD asks the shell to return to the menu.
    hub.update(2000, InputEvent::LONG_HOLD);
    CHECK(hub.exitRequested());
    hub.begin();  // re-entry resets the flag
    CHECK(!hub.exitRequested());
  }

  // ================= each entry opens; Jump & Reaction accessible ==
  {
    os::GamesHubApp hub;
    hub.begin();

    // Jump (idx 0): explicit MEDIUM_HOLD opens it — selecting a game
    // never starts it accidentally.
    hub.update(3000, InputEvent::MEDIUM_HOLD);
    CHECK(hub.inGame() && !hub.inSelect());
    hub.update(3100, InputEvent::LONG_HOLD);  // in-game exit route
    CHECK(hub.inSelect());
    CHECK(!hub.exitRequested());

    // Reaction Test (idx 1) still accessible.
    hub.update(3200, InputEvent::TAP);
    CHECK(hub.selectedGame() == os::GamesHubApp::IDX_REACTION);
    hub.update(3300, InputEvent::MEDIUM_HOLD);
    CHECK(hub.inGame());
    hub.update(3400, InputEvent::LONG_HOLD);  // round active -> no exit
    CHECK(hub.inGame());
    // Finish the round first: drive to GO, catch it.
    uint32_t t = 3500;
    while (t < 20000) {
      hub.update(t, InputEvent::NONE);
      t += 10;
      if (!hub.inGame()) break;
    }
    CHECK(hub.inGame());  // reaction round live
    hub.update(t, InputEvent::PRESS);  // catch -> result
    hub.update(t + ReactionLogic::RESULT_GUARD_MS + 50, InputEvent::LONG_HOLD);
    CHECK(hub.inSelect());
    CHECK(!hub.exitRequested());  // back to SELECT = the Games hub,
    // NOT the home screen and NOT a menu exit (unchanged contract).

    // Gyro Game (idx 2) can be selected and opened. The selection is
    // still on Reaction Test after the round above (silent navigation
    // never resets it), so ONE TAP reaches Gyro Game.
    hub.update(4000, InputEvent::TAP);
    CHECK(hub.selectedGame() == os::GamesHubApp::IDX_GYRO);
    hub.update(4200, InputEvent::MEDIUM_HOLD);
    CHECK(hub.inGame() && !hub.inSelect());
    CHECK(hub.gyroState().started == false);  // title screen
    hub.update(4300, InputEvent::LONG_HOLD);  // title: exit route works
    CHECK(hub.inSelect());
  }

  // ================= Reaction Test: result display window =========
  {
    // Named-constant window: the hub stays on the result screen for
    // RESULT_DISPLAY_MS, then returns to the select list by itself.
    os::GamesHubApp hub;
    hub.begin();
    hub.update(5000, InputEvent::TAP);          // -> Reaction Test
    hub.update(5100, InputEvent::MEDIUM_HOLD);  // open
    const uint32_t resultAt = driveReactionToResult(hub, 5200);
    CHECK(hub.inGame());

    // Sparse timestamp jumps prove the timer is timestamp-driven and
    // NON-BLOCKING (no per-loop ticking is required to reach the
    // deadline): jump near the end of the window — still visible.
    hub.update(resultAt + ReactionLogic::RESULT_DISPLAY_MS - 200,
               InputEvent::NONE);
    CHECK(hub.inGame());
    // One step past the window: automatic return to the game menu.
    hub.update(resultAt + ReactionLogic::RESULT_DISPLAY_MS + 50,
               InputEvent::NONE);
    CHECK(hub.inSelect());
    CHECK(!hub.exitRequested());

    // Early continue: a TAP after the guard restarts instead of
    // waiting out the window. The auto-return left the selection on
    // Reaction Test (silent navigation never resets it), so the
    // explicit MEDIUM_HOLD reopens exactly that game.
    CHECK(hub.selectedGame() == os::GamesHubApp::IDX_REACTION);
    hub.update(9100, InputEvent::MEDIUM_HOLD);
    const uint32_t resultAt2 = driveReactionToResult(hub, 9200);
    hub.update(resultAt2 + ReactionLogic::RESULT_GUARD_MS + 100,
               InputEvent::TAP);
    CHECK(hub.inGame());  // a fresh round, not the select list

    // False-start result screen: same window, same auto-return (fresh
    // hub so the flow is independent of the round above).
    os::GamesHubApp hub2;
    hub2.begin();
    hub2.update(12000, InputEvent::TAP);          // -> Reaction Test
    hub2.update(12100, InputEvent::MEDIUM_HOLD);  // open
    CHECK(hub2.inGame());
    // False-start instantly (PRESS during the wait phase).
    hub2.update(12200, InputEvent::PRESS);
    CHECK(hub2.inGame());  // false-start result screen
    hub2.update(12200 + ReactionLogic::RESULT_DISPLAY_MS + 50,
                InputEvent::NONE);
    CHECK(hub2.inSelect());
  }

  // ================= Gyro Game: hub routing + tilt feed ===========
  {
    os::GamesHubApp hub;
    hub.begin();

    // Select Gyro Game and open it (MEDIUM_HOLD — explicit launch).
    hub.update(1000, InputEvent::TAP);
    hub.update(1100, InputEvent::TAP);
    CHECK(hub.selectedGame() == os::GamesHubApp::IDX_GYRO);
    hub.update(1200, InputEvent::MEDIUM_HOLD);
    CHECK(hub.inGame());

    // In-game screens never accept gyro nav: active gameplay cannot
    // generate menu navigation (defense in depth — the module ALSO
    // emits no events at all).
    CHECK(!hub.acceptsGyroNav());
    const uint8_t selBefore = hub.selectedGame();
    hub.update(1300, InputEvent::UP);
    hub.update(1400, InputEvent::DOWN);
    CHECK(hub.inGame());
    CHECK(hub.selectedGame() == selBefore);

    // Touch starts the game (title screen).
    hub.update(1500, InputEvent::TAP);
    CHECK(hub.gyroState().started);
    CHECK(hub.gyroState().running);
    CHECK(!hub.acceptsGyroNav());  // running: still no tilt navigation

    // Tilt feed (read-only sample the shell pushes each loop) steers
    // the player: lean right -> +x movement.
    uint32_t t = 1600;
    const uint8_t x0 = hub.gyroState().playerX;
    for (int i = 0; i < 15; i++) gyroTick(hub, t, kTilt, 0);
    CHECK(hub.gyroState().playerX > x0);

    // UP/DOWN events during gameplay do nothing at all (they are
    // ignored on the game screen; no exit, no restart, no selection).
    hub.update(t, InputEvent::UP);
    hub.update(t + 10, InputEvent::DOWN);
    CHECK(hub.inGame());
    CHECK(hub.gyroState().running);

    // Pause via TAP, resume via TAP.
    t += 20;
    hub.update(t, InputEvent::TAP);
    CHECK(hub.gyroState().paused);
    CHECK(!hub.gyroState().running);
    const uint8_t px = hub.gyroState().playerX;
    t += 30;
    for (int i = 0; i < 20; i++) gyroTick(hub, t, 30000, 0);
    CHECK(hub.gyroState().playerX == px);  // frozen while paused
    t += 1000;
    hub.update(t, InputEvent::TAP);
    CHECK(hub.gyroState().running);
    CHECK(!hub.gyroState().paused);

    // Game over + restart at the hub level: pursue the nearest
    // obstacle (deterministic — see pursueObstacle above).
    t += 1100;
    CHECK(pursueObstacle(hub, t, 400));
    CHECK(!hub.gyroState().running);
    CHECK(!hub.acceptsGyroNav());  // game-over screen: still no nav

    // TAP on the game-over screen restarts (existing convention).
    t += 500;
    hub.update(t, InputEvent::TAP);
    CHECK(hub.gyroState().running);
    CHECK(!hub.gyroState().gameOver);
    CHECK(hub.gyroState().score == 0);  // fresh run

    // LONG_HOLD returns to the hub select screen (not the home face).
    t += 100;
    hub.update(t, InputEvent::LONG_HOLD);
    CHECK(hub.inSelect());
    CHECK(!hub.exitRequested());
    CHECK(hub.selectedGame() == os::GamesHubApp::IDX_GYRO);
  }

  // ---- Jump: entry + tap latch (0.3.1 regression, unchanged) ----
  {
    os::GamesHubApp hub;
    hub.begin();
    CHECK(hub.inSelect());
    CHECK(hub.selectedGame() == os::GamesHubApp::IDX_JUMP);
    hub.update(5000, InputEvent::MEDIUM_HOLD);
    CHECK(hub.inGame() && !hub.inSelect());
    bool jumped = false;
    for (int i = 0; i < 6; i++) {
      hub.update(5100 + (uint32_t)i * 10, InputEvent::TAP);  // no tick
      CHECK(hub.inGame());
    }
    hub.update(5200, InputEvent::NONE);  // >= 33 ms after entry: tick
    for (int i = 0; i < 40 && !jumped; i++) {
      const os::GameState& s = hub.jumpState();
      jumped = s.started && (s.jumperY > 0.5f || s.velocity > 1.0f);
      if (jumped) break;
      hub.update(5205 + (uint32_t)i * 8, InputEvent::NONE);
    }
    CHECK(jumped);
    hub.update(6000, InputEvent::LONG_HOLD);
    CHECK(hub.inSelect());
    CHECK(!hub.exitRequested());
  }

  // ---- Game sfx gate (0.3.1): meaningful cues gated, nav silent ----
  {
    const hw::HardwareProfile& bzP =
        hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER;
    hal::AudioOutput audio(bzP);
    CHECK(audio.begin());

    os::GamesHubApp hub;
    hub.bindAudio(&audio);
    hub.begin();
    hub.setGameSounds(true);
    hub.update(7000, InputEvent::TAP);            // -> Reaction (SILENT)
    audio.tick(7010);
    CHECK(!audio.toneActive());                   // nav tap: no sound
    hub.update(7100, InputEvent::MEDIUM_HOLD);    // explicit launch
    CHECK(audio.toneActive());                    // select confirm tone
    audio.tick(7200);                             // tone ends, silent again
    CHECK(!audio.toneActive());
    CHECK(hub.inGame());

    // Gyro Game launch confirm + collect cue are gated by the setting.
    hub.begin();
    hub.update(7500, InputEvent::TAP);
    hub.update(7600, InputEvent::TAP);            // -> Gyro Game
    hub.update(7700, InputEvent::MEDIUM_HOLD);    // launch
    CHECK(audio.toneActive());                    // confirm (sfx on)
    audio.tick(7800);
    CHECK(!audio.toneActive());
    hub.update(7900, InputEvent::TAP);            // start the run
    CHECK(hub.gyroState().running);
    hub.feedTilt(0, 0, kOneG);
    hub.update(7950, InputEvent::NONE);           // seed tick
    uint32_t t = 7983;
    // Neutral park: the first entity crossings are all beyond this
    // window (obstacle 1 enters the player column ~3.4 s after its
    // spawn) and none share the player's centered row — no cue, no
    // collision expected on a neutral park.
    for (int i = 0; i < 120; i++) {
      hub.feedTilt(0, 0, kOneG);
      hub.update(t, InputEvent::NONE);
      audio.tick(t);
      t += 33;
    }
    CHECK(!hub.gyroState().gameOver);

    // With sfx OFF: the hub is fully silent — no launch confirm, no
    // GO cue, no catch feedback.
    hub.setGameSounds(false);
    hub.begin();
    hub.update(8000, InputEvent::TAP);
    hub.update(8100, InputEvent::MEDIUM_HOLD);
    CHECK(!audio.toneActive());                   // launch confirm gated
    CHECK(hub.inGame());
    uint32_t t3 = 8200;
    while (hub.inGame() && t3 < 30000) {
      hub.update(t3, InputEvent::NONE);  // wait for the GO phase
      t3 += 10;
      audio.tick(t3);
      CHECK(!audio.toneActive());                // sfx off: never sounds
    }
    hub.update(t3, InputEvent::PRESS);           // catch: gated off
    CHECK(!audio.toneActive());
    hub.setGameSounds(true);
  }

  // ================= Gesture gate + decoder simulation =================
  // Full replay of the owner-reported misnavigation: the menu hold
  // that ENTERS the hub leaks its release into the hub in pattern
  // mode. With the gate armed by the transition, the hub must stay on
  // the SELECT screen (no auto-launch, no exit, no selection move).
  {
    hal::TouchDecoder dec;
    os::GestureGate gate;
    os::GamesHubApp hub;
    hub.begin();

    // Classic-mode press in the MENU: HOLD fires at 600 ms mid-press.
    CHECK(dec.feed(true, 1000) == InputEvent::PRESS);
    CHECK(dec.feed(true, 1600) == InputEvent::HOLD);
    // Shell: menu item Games selected -> screen changes to APP ->
    // pattern mode ON (next loop) -> mid-press transition arms the
    // gate (the press is still physically down).
    dec.setPatternMode(true);
    gate.arm();
    CHECK(dec.pressed());  // press in flight at the transition

    // The user keeps the finger down a little longer, then lifts.
    CHECK(dec.feed(true, 1800) == InputEvent::NONE);
    CHECK(dec.feed(false, 1850) == InputEvent::NONE);  // debounce window
    // Still armed through the release-debounce window (the release
    // classification is about to fire).
    CHECK(!gate.blocked(dec.pressed(), false));
    // Release confirmed (pattern mode, duration 850 ms >= 600 ms):
    // the SAME press re-classifies as MEDIUM_HOLD.
    CHECK(dec.feed(false, 1881) == InputEvent::MEDIUM_HOLD);
    // The gate swallows that event and disarms (one gesture, one
    // action): the shell delivers NONE to the hub.
    CHECK(gate.blocked(dec.pressed(), true));
    CHECK(!gate.armed());
    // Before the fix this MEDIUM_HOLD launched Reaction Test (then
    // game 0) instantly; with the gate the hub never sees it.
    hub.update(1881, InputEvent::NONE);
    CHECK(hub.inSelect());
    CHECK(hub.selectedGame() == os::GamesHubApp::IDX_JUMP);

    // Release finished: the gate is open for the next press.
    CHECK(!gate.blocked(false, false));
    // A brand-new tap now navigates the list normally.
    CHECK(dec.feed(true, 2500) == InputEvent::PRESS);
    CHECK(dec.feed(false, 2600) == InputEvent::NONE);
    CHECK(dec.feed(false, 2631) == InputEvent::TAP);
    CHECK(!gate.blocked(dec.pressed(), true));
    hub.update(2631, InputEvent::TAP);
    CHECK(hub.selectedGame() == os::GamesHubApp::IDX_REACTION);
    // And an explicit MEDIUM_HOLD launches exactly the selected game.
    CHECK(dec.feed(true, 2700) == InputEvent::PRESS);
    CHECK(dec.feed(false, 3350) == InputEvent::NONE);
    CHECK(dec.feed(false, 3381) == InputEvent::MEDIUM_HOLD);
    hub.update(3381, InputEvent::MEDIUM_HOLD);
    CHECK(hub.inGame() && !hub.inSelect());
  }

  // ================= Gesture gate unit behaviour =================
  {
    os::GestureGate g;
    CHECK(!g.blocked(false, false));  // disarmed by default
    g.arm();
    // No event yet: nothing to swallow (returns false), but the gate
    // STAYS armed while the press is in flight.
    CHECK(!g.blocked(true, false));
    CHECK(g.armed());
    CHECK(!g.blocked(true, false));
    CHECK(g.armed());
    // The release classification arrives: swallow it and reopen.
    CHECK(g.blocked(true, true));
    CHECK(!g.armed());
    CHECK(!g.blocked(true, true));    // next event is delivered
    CHECK(!g.blocked(false, false));  // idle: nothing to swallow

    // Degenerate press: armed but the touch goes idle with no event
    // (glitch release) -> the gate reopens instead of sticking shut.
    g.arm();
    CHECK(g.armed());
    CHECK(!g.blocked(false, false));  // no event: nothing swallowed...
    CHECK(!g.armed());                // ...but the gate reopened

    // Reset clears everything.
    g.arm();
    g.reset();
    CHECK(!g.armed());
  }
}
