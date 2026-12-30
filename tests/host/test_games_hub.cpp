// ============================================================
// test_games_hub.cpp — touch-only game logic (pure modules) +
// games hub gesture routing (0.3.1: Jump first, explicit launch
// only, hub-return semantics, Jump tap latch, Game sfx gate)
// ============================================================
#include "apps/games_hub.h"
#include "apps/memory_logic.h"
#include "apps/reaction_logic.h"
#include "apps/tap_logic.h"
#include "hal/touch_decoder.h"
#include "os_core/gesture_gate.h"

#include "os_config/hardware_profiles_gen.h"

#include "test_main.h"

using hal::InputEvent;
using os::MemSymbol;
using os::MemoryLogic;
using os::ReactionLogic;
using os::TapLogic;

void run_games_hub_tests() {
  // ================= Reaction Test =================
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

    // TAP on the result screen restarts a clean round.
    r.update(2500, InputEvent::TAP);
    CHECK(r.state().roundActive);
    CHECK(r.state().waiting);
    CHECK(!r.state().falseStart);

    // Drive to GO with no contact, then catch it.
    uint32_t t = 2500;
    while (r.state().waiting && t < 20000) {
      r.update(t, InputEvent::NONE);
      t += 10;
    }
    CHECK(r.state().goShown);
    const uint32_t goShownAt = t - 10;  // GO appeared at this time
    r.update(goShownAt + 123, InputEvent::PRESS);
    CHECK(r.state().finished);
    CHECK(!r.state().falseStart);
    CHECK(r.state().reactionMs == 123);
    CHECK(!r.state().roundActive);

    // Restart works again.
    r.update(goShownAt + 500, InputEvent::TAP);
    CHECK(r.state().roundActive && r.state().waiting);
  }

  // ================= Tap Challenge =================
  {
    TapLogic g;
    g.reset(1000);
    CHECK(g.state().ready);

    // Holds are NOT valid taps (only release-classified TAP events).
    g.update(1100, InputEvent::MEDIUM_HOLD);
    g.update(1200, InputEvent::LONG_HOLD);
    g.update(1300, InputEvent::PRESS);  // press alone does not count
    CHECK(g.state().ready);             // still waiting for the start tap

    g.update(1400, InputEvent::TAP);    // starts the 10 s window
    CHECK(g.state().running);
    CHECK(g.state().taps == 0);

    g.update(1500, InputEvent::TAP);
    g.update(1700, InputEvent::TAP);
    g.update(1900, InputEvent::TAP);
    g.update(2100, InputEvent::MEDIUM_HOLD);  // invalid: not counted
    g.update(2200, InputEvent::TAP);
    CHECK(g.state().taps == 4);
    CHECK(g.state().remainingMs > 0);

    // Window end: the countdown finishes exactly at duration.
    g.update(1400 + TapLogic::DURATION_MS, InputEvent::NONE);
    CHECK(g.state().finished);
    CHECK(!g.state().running);
    CHECK(g.state().remainingMs == 0);
    CHECK(g.state().taps == 4);  // no late taps

    // A tap after the window is a replay request (not a late count).
    g.update(1400 + TapLogic::DURATION_MS + 100, InputEvent::TAP);
    CHECK(g.state().ready);
    CHECK(g.state().taps == 0);

    // Replay starts a fresh 10 s window on the next tap.
    g.update(15000, InputEvent::TAP);
    CHECK(g.state().running && g.state().taps == 0);
  }

  // ================= Memory Sequence =================
  {
    MemoryLogic m;
    m.reset(0);
    CHECK(m.state().showing);
    CHECK(!m.state().inputPhase);
    CHECK(m.state().level == 1);
    CHECK(m.state().seqLen == MemoryLogic::START_LEN);

    // Record the sequence while the playback advances (watch phase:
    // inputs are ignored).
    MemSymbol seq[MemoryLogic::MAX_LEN];
    uint32_t t = 0;
    uint8_t seen = 0;
    while (seen < m.state().seqLen && t < 100000) {
      if (m.state().showing && m.state().showIndex == seen &&
          m.slotRemaining(t) <= m.showMs()) {
        // First update inside this slot: the symbol is displayed now.
        if (m.slotRemaining(t) > m.showMs() - 40) {
          seq[seen] = m.currentSymbol();
          seen++;
        }
      }
      m.update(t, InputEvent::TAP);  // taps must be ignored while showing
      t += 10;
    }
    CHECK(seen == MemoryLogic::START_LEN);
    // Drain the remaining playback slots until the input phase opens.
    while (!m.state().inputPhase && t < 100000) {
      m.update(t, InputEvent::TAP);  // taps stay ignored while showing
      t += 10;
    }
    CHECK(m.state().inputPhase);
    CHECK(m.state().inputIndex == 0);

    // Repeat the sequence exactly; correct inputs advance one by one.
    const uint8_t len0 = m.state().seqLen;
    for (uint8_t i = 0; i < len0; i++) {
      const InputEvent ev =
          seq[i] == MemSymbol::A   ? InputEvent::TAP
          : seq[i] == MemSymbol::B ? InputEvent::MEDIUM_HOLD
                                   : InputEvent::LONG_HOLD;
      m.update(100000 + i * 1000, ev);
      if (i + 1 < len0) {
        CHECK(m.state().inputIndex == (uint8_t)(i + 1));
        CHECK(m.state().inputPhase);
      }
    }

    // Round completed: score up, difficulty ramps, new playback.
    CHECK(m.state().score == 1);
    CHECK(m.state().level == 2);
    CHECK(m.state().seqLen == MemoryLogic::START_LEN + 1);
    CHECK(m.state().showing);
    CHECK(!m.state().finished);

    // Playback speeds up with the level.
    CHECK(m.showMs() == MemoryLogic::SHOW_MS - 60);

    // A wrong input ends the game and names the missed symbol.
    t = 200000;
    while (m.state().showing && t < 300000) {
      m.update(t, InputEvent::NONE);
      t += 10;
    }
    CHECK(m.state().inputPhase);
    m.update(t, InputEvent::TAP);  // first expected symbol is unknown; if it
    // happens to be A this finishes the round instead — force a wrong one:
    while (!m.state().finished) {
      const MemSymbol next = m.currentSymbol();
      const InputEvent ev =
          next == MemSymbol::A   ? InputEvent::LONG_HOLD
          : next == MemSymbol::B ? InputEvent::TAP
                                 : InputEvent::TAP;
      m.update(t += 1000, ev);
    }
    CHECK(m.state().finished);
    CHECK(m.state().lastWrong);
    CHECK(m.state().inputPhase == false);

    // TAP restarts a fresh level-1 game.
    m.update(t + 1000, InputEvent::TAP);
    CHECK(!m.state().finished);
    CHECK(m.state().level == 1);
    CHECK(m.state().score == 0);
  }

  // ================= Games hub routing =================
  {
    // The real target profile: passive buzzer PWM audio is PRESENT on
    // the host build (LEDC compiled out), so toneActive() is a real
    // observable for the Game sfx gate below.
    const hw::HardwareProfile& bzP =
        hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER;
    hal::AudioOutput audio(bzP);
    CHECK(audio.begin());

    os::GamesHubApp hub;
    hub.bindAudio(&audio);
    hub.begin();
    CHECK(hub.inSelect());
    CHECK(hub.selectedGame() == os::GamesHubApp::IDX_JUMP);  // Jump first
    CHECK(!hub.exitRequested());
    CHECK(hub.consumesAllGestures());  // shell must not pre-empt LONG_HOLD

    // SELECT: TAP cycles the games (wrap) in the owner-specified
    // order: Jump, Reaction Test, Tap Challenge, Memory Sequence.
    hub.update(1000, InputEvent::TAP);
    CHECK(hub.selectedGame() == os::GamesHubApp::IDX_REACTION);
    hub.update(1100, InputEvent::TAP);
    CHECK(hub.selectedGame() == os::GamesHubApp::IDX_TAPCH);
    hub.update(1200, InputEvent::TAP);
    hub.update(1300, InputEvent::TAP);
    CHECK(hub.selectedGame() == os::GamesHubApp::IDX_JUMP);
    hub.update(1400, InputEvent::TAP);
    CHECK(hub.selectedGame() == os::GamesHubApp::IDX_REACTION);

    // SELECT: LONG_HOLD asks the shell to return to the menu.
    hub.update(1500, InputEvent::LONG_HOLD);
    CHECK(hub.exitRequested());

    hub.begin();  // re-entry resets the flag
    CHECK(!hub.exitRequested());

    // SELECT: MEDIUM_HOLD opens the selected game. Cycle to Reaction
    // (game 1) and open it.
    hub.update(1600, InputEvent::TAP);   // -> game 1 (Reaction)
    CHECK(hub.selectedGame() == os::GamesHubApp::IDX_REACTION);
    hub.update(1900, InputEvent::MEDIUM_HOLD);
    CHECK(!hub.inSelect());

    // In-game (round still in the waiting phase): LONG_HOLD is NOT an
    // exit while the round is active; the player must first finish or
    // false-start. Drive to GO, catch it, then LONG_HOLD exits.
    uint32_t t = 2000;
    while (!hub.inSelect() && t < 20000) {
      hub.update(t, InputEvent::NONE);
      t += 10;
    }
    CHECK(!hub.inSelect());  // reaction round is live (GO phase)
    hub.update(t, InputEvent::PRESS);  // catch -> result screen
    hub.update(t + 100, InputEvent::LONG_HOLD);
    CHECK(hub.inSelect());
    CHECK(!hub.exitRequested());  // back to SELECT = the Games hub,
    // NOT the home screen and NOT a menu exit (owner requirement 7).

    // Tap Challenge: LONG_HOLD exits from the READY state directly.
    hub.update(2100, InputEvent::TAP);  // -> game 2 (Tap Challenge)
    hub.update(2200, InputEvent::MEDIUM_HOLD);
    CHECK(!hub.inSelect());
    hub.update(2300, InputEvent::LONG_HOLD);  // not running yet -> exit
    CHECK(hub.inSelect());

    // Memory: during playback LONG_HOLD exits to select, but during
    // the input phase LONG_HOLD is symbol C (no exit).
    hub.update(2400, InputEvent::TAP);  // -> game 3
    hub.update(2500, InputEvent::MEDIUM_HOLD);
    CHECK(!hub.inSelect());
    // Drive playback to the input phase.
    uint32_t t2 = 2500;
    while (!hub.inSelect() && t2 < 6000) {
      hub.update(t2, InputEvent::NONE);
      t2 += 10;
    }
    CHECK(!hub.inSelect());  // memory active
    // LONG_HOLD as symbol C must NOT exit; the hub stays in memory.
    hub.update(t2, InputEvent::LONG_HOLD);
    CHECK(!hub.inSelect());

    // ---- Jump: entry + tap latch (0.3.1 regression) ----
    hub.begin();
    CHECK(hub.inSelect());
    CHECK(hub.selectedGame() == os::GamesHubApp::IDX_JUMP);
    // Explicit launch: MEDIUM_HOLD on Jump opens the game screen.
    hub.update(3000, InputEvent::MEDIUM_HOLD);
    CHECK(hub.inGame() && !hub.inSelect());
    // A TAP classified between two 33 ms ticks must NOT be dropped:
    // feed taps on NON-tick loops, then a tick loop.
    bool jumped = false;
    for (int i = 0; i < 6; i++) {
      hub.update(3100 + (uint32_t)i * 10, InputEvent::TAP);  // no tick
      CHECK(hub.inGame());
    }
    // The next tick consumes the latched tap: the jumper leaves the
    // ground (velocity positive, height above zero).
    hub.update(3200, InputEvent::NONE);  // >= 33 ms after entry: tick
    for (int i = 0; i < 40 && !jumped; i++) {
      const os::GameState& s = hub.jumpState();
      jumped = s.started && (s.jumperY > 0.5f || s.velocity > 1.0f);
      if (jumped) break;
      hub.update(3205 + (uint32_t)i * 8, InputEvent::NONE);
    }
    CHECK(jumped);  // the latched tap really caused a jump
    // LONG_HOLD returns to the hub list (not the home screen).
    hub.update(4000, InputEvent::LONG_HOLD);
    CHECK(hub.inSelect());
    CHECK(!hub.exitRequested());

    // ---- Game sfx gate (0.3.1): meaningful cues gated, nav silent ----
    // With sfx ON: launching a game confirms with a short tone...
    hub.setGameSounds(true);
    hub.begin();
    hub.update(5000, InputEvent::TAP);            // -> Reaction (SILENT)
    audio.tick(5010);
    CHECK(!audio.toneActive());                   // nav tap: no sound
    hub.update(5100, InputEvent::MEDIUM_HOLD);    // explicit launch
    CHECK(audio.toneActive());                    // select confirm tone
    audio.tick(5200);                             // tone ends, silent again
    CHECK(!audio.toneActive());
    // In-game cues sound while the round plays (GO signal later).
    CHECK(hub.inGame());

    // With sfx OFF: the hub is fully silent — no launch confirm, no
    // GO cue, no catch feedback, no melodies.
    hub.setGameSounds(false);
    hub.begin();
    hub.update(6000, InputEvent::TAP);
    hub.update(6100, InputEvent::MEDIUM_HOLD);
    CHECK(!audio.toneActive());                   // launch confirm gated
    CHECK(hub.inGame());
    uint32_t t3 = 6100;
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
