// ============================================================
// test_gyro_nav.cpp — 0.7.0 gyro list-navigation routing suite
//
// Owner report (0.7.0): "Gyroscope navigation works in the main OS
// menu, but it does not work inside nested lists such as the Games
// Hub game selection list, the Settings options list and other
// scrollable/selectable OS app menus."
//
// Root cause: main.cpp's executor routed gyro UP/DOWN ONLY on the
// MENU screen; on the APP screen the tilt event was dropped, so the
// apps' (already existing) UP/DOWN handling — e.g. SettingsApp's
// wired-for-gyro prev/next — never received an event.
//
// The fix is a SHARED routing change, not per-app gyro code:
//   - App::acceptsGyroNav(): the app reports whether its selectable
//     list is the active screen (games hub SELECT screen, settings
//     list, timer SET presets; games in-game and non-list apps never
//     accept tilts);
//   - os::decideAppGyroAction(): pure decision in os_core/shell_nav —
//     a tilt routes INTO the active app's list or is consumed; it can
//     never leak into root-menu navigation while an app is active;
//   - os::decideMenuGyroAction(): the root-menu tilt branch extracted
//     from the executor into the same pure-decision pattern (UP =
//     MENU_PREV, DOWN = MENU_NEXT — identical behavior, now tested);
//   - the executor delivers an accepted tilt through the app's normal
//     update() path, so each app keeps ONE event stream.
//
// Required verifications (0.7.0 list-navigation task):
//  1. Root menu UP/DOWN (steps, wrap, one row per event).
//  2. Games Hub list UP/DOWN (select screen only; in-game never).
//  3. Settings list UP/DOWN (selection only — never adjusts values).
//  4. Touch navigation regression (TAP/MEDIUM_HOLD/LONG_HOLD paths
//     unchanged in every screen and app).
//  5. No duplicate navigation events (engine: one tilt = one event;
//     routing: one delivered event = one row; wake tilts consumed by
//     the power manager reach neither the root menu nor any app list).
//
// 0.7.0 same-cycle priority task (§9-§11): the executor's APP branch
// called app->update() TWICE per poll (gyroEv, then ev), and every
// gyro-navigable list screen treats TAP and DOWN as the same action —
// so a tilt landing in the same poll as a release-classified touch
// gesture produced TWO navigation actions (DOWN+TAP moved two rows,
// UP+TAP netted zero, DOWN+MEDIUM_HOLD launched the newly highlighted
// entry). The fix is a pure gate in the shared routing layer:
// os::gateGyroForAppCycle(touchEv, gyroEv) — the touch gesture wins
// the cycle (the same priority the MENU else-if chain and the HOME
// decision already apply), PRESS/NONE never block a tilt, and the
// gate is stateless per cycle. Covered here at three levels: the pure
// gate table, the full combined-cycle routing sim (touch AND gyro
// events together, all screens, exactly the executor's decision
// order), and cross-cycle sequences proving no suppression leaks.
// ============================================================
#include <stdint.h>

#include "apps/clock_app.h"
#include "apps/games_hub.h"
#include "apps/settings_app.h"
#include "apps/sound_test_app.h"
#include "apps/timer_app.h"
#include "apps/website_app.h"
#include "hal/gyro_math.h"
#include "os_core/menu_model.h"
#include "os_core/os_constants.h"
#include "os_core/settings_store.h"
#include "os_core/shell_nav.h"

#include "test_main.h"

using hal::InputEvent;

namespace {

constexpr int16_t kOneG = 16384;  // ±2 g scale: 1 g
constexpr uint32_t kStep = 10;    // poll period ms (100 Hz sample rate)
constexpr uint32_t kNow = 1000;   // fixed executor timestamp

// Engine helpers (same shape as test_gyro.cpp): a device tilted by
// angleDeg around the X axis (Y-Z plane), calm gyro.
hal::GyroSample tiltAt(float angleDeg) {
  const float rad = angleDeg * 3.14159265f / 180.0f;
  hal::GyroSample s;
  s.ax = 0;
  s.ay = (int16_t)(sinf(rad) * kOneG);
  s.az = (int16_t)(cosf(rad) * kOneG);
  s.gx = 0;
  s.gy = 0;
  s.gz = 0;
  return s;
}

int countEvents(hal::GyroTiltEngine& e, float angleDeg, uint32_t start,
                int samples) {
  int events = 0;
  for (int i = 0; i < samples; ++i) {
    if (e.update(tiltAt(angleDeg), start + i * kStep) != InputEvent::NONE) {
      ++events;
    }
  }
  return events;
}

// ------------------------------------------------------------
// GyroNavSim — the shell's routing path, end to end, without
// hardware. One pollCycle() call = ONE polling cycle of main.cpp
// loop() + handleInput() for a FULL event pair (touch + gyro):
// wake gate (gateGyroForNav) -> screen decision (pure shell_nav) ->
// same-cycle priority (gateGyroForAppCycle) -> executor effects on
// the REAL models/apps. The decisions call the REAL pure functions
// in the SAME order the executor wires them; only the executor's
// thin effects (menu prev/next, screen flips, one update() call per
// delivered event) are replicated here, because main.cpp itself is
// the firmware entry point and not host-linkable.
// ------------------------------------------------------------
struct GyroNavSim {
  os::MenuModel menu;
  os::NavScreen screen{os::NavScreen::HOME};
  os::GamesHubApp hub;
  os::MemorySettingsStore store;
  os::SettingsApp settings{&store};
  os::TimerApp timer;
  uint8_t activeApp{200};  // "no app"
  bool gyroReady{true};

  GyroNavSim() { settings.setSettings(os::defaultSettings()); }

  os::App* app() {
    switch (activeApp) {
      case 2: return &settings;
      case 4: return &hub;
      case 5: return &timer;
      default: return nullptr;
    }
  }

  void launch(uint8_t slot) {
    activeApp = slot;
    screen = os::NavScreen::APP;
    if (os::App* a = app()) a->begin();
  }

  // One full polling cycle with BOTH HAL events, exactly as main.cpp
  // runs them (wake policy + same-cycle priority included).
  // `touchGestureMs` stands in for TouchDecoder::lastGestureMs() of
  // the event that produced `touchEv` (LONG_HOLD disambiguation).
  void pollCycle(InputEvent touchEv, InputEvent gyroEv,
                 bool wokeThisPoll = false,
                 uint32_t wakeAgeMs = UINT32_MAX,
                 uint32_t touchGestureMs = 0) {
    // main.cpp loop(): a wake flips the shell to the home face
    // (enterHome) BEFORE the router sees this cycle's events.
    if (wokeThisPoll) screen = os::NavScreen::HOME;
    const InputEvent gated =
        os::gateGyroForNav(gyroEv, wokeThisPoll, wakeAgeMs);
    if (screen == os::NavScreen::HOME) {
      // HOME: every touch event is decided BEFORE any gyro event
      // (decideHomeAction's own priority order).
      switch (os::decideHomeAction(touchEv, gyroReady, gated)) {
        case os::NavAction::HOME_REACT_PRESS:
        case os::NavAction::HOME_REACT_TAP:
          // The face reaction — no navigation action to observe.
          break;
        case os::NavAction::OPEN_MENU:
          menu.reset();
          screen = os::NavScreen::MENU;
          break;
        default:
          break;
      }
      return;
    }
    if (screen == os::NavScreen::MENU) {
      // Touch decision first; the gyro row step only runs when the
      // touch decision was NONE — the executor's else-if chain.
      const os::NavAction a =
          os::decideMenuAction(touchEv, touchGestureMs);
      if (a == os::NavAction::MENU_NEXT) {
        menu.next();  // silent: list navigation
      } else if (a == os::NavAction::MENU_SELECT) {
        launch(os::menuAppSlot(menu.current()));
      } else if (a == os::NavAction::MENU_BACK_FACE) {
        screen = os::NavScreen::HOME;
      } else if (gyroReady) {
        const os::NavAction g = os::decideMenuGyroAction(gated);
        if (g == os::NavAction::MENU_PREV) menu.prev();
        else if (g == os::NavAction::MENU_NEXT) menu.next();
      }
      return;
    }
    os::App* a = app();
    if (a == nullptr) {
      screen = os::NavScreen::MENU;
      return;
    }
    if (os::decideAppAction(touchEv, a->consumesAllGestures()) ==
        os::NavAction::APP_TO_MENU) {
      screen = os::NavScreen::MENU;
      return;
    }
    // Same-cycle priority (0.7.0): a release-classified touch gesture
    // wins, the tilt is consumed for this cycle — exactly the line
    // the executor runs before decideAppGyroAction.
    const InputEvent appGyroEv =
        os::gateGyroForAppCycle(touchEv, gated);
    if (os::decideAppGyroAction(appGyroEv, a->acceptsGyroNav()) ==
        os::NavAction::APP_GYRO_EVENT) {
      a->update(kNow, appGyroEv);
    }
    a->update(kNow, touchEv);
    if (a->exitRequested()) screen = os::NavScreen::MENU;
  }

  // Gyro-only poll (the touch HAL produced nothing): every pre-existing
  // call site flows through the SAME combined-cycle routing.
  void pollGyro(InputEvent gyroEv, bool wokeThisPoll = false,
                uint32_t wakeAgeMs = UINT32_MAX) {
    pollCycle(InputEvent::NONE, gyroEv, wokeThisPoll, wakeAgeMs);
  }
};

}  // namespace

void run_gyro_nav_tests() {
  // =========================================================
  // 0. The pure routing decisions (shared layer under test).
  // =========================================================
  {
    // Menu tilt rows: UP = previous, DOWN = next; nothing else maps.
    CHECK(os::decideMenuGyroAction(InputEvent::UP) ==
          os::NavAction::MENU_PREV);
    CHECK(os::decideMenuGyroAction(InputEvent::DOWN) ==
          os::NavAction::MENU_NEXT);
    CHECK(os::decideMenuGyroAction(InputEvent::NONE) ==
          os::NavAction::NONE);
    CHECK(os::decideMenuGyroAction(InputEvent::TAP) ==
          os::NavAction::NONE);
    CHECK(os::decideMenuGyroAction(InputEvent::PRESS) ==
          os::NavAction::NONE);
    CHECK(os::decideMenuGyroAction(InputEvent::HOLD) ==
          os::NavAction::NONE);
    CHECK(os::decideMenuGyroAction(InputEvent::MEDIUM_HOLD) ==
          os::NavAction::NONE);
    CHECK(os::decideMenuGyroAction(InputEvent::LONG_HOLD) ==
          os::NavAction::NONE);

    // App tilt routing: UP/DOWN + app-accepts -> deliver; every other
    // combination is consumed (NONE) — including non-nav events on an
    // accepting app and tilts on games / non-list apps.
    CHECK(os::decideAppGyroAction(InputEvent::UP, true) ==
          os::NavAction::APP_GYRO_EVENT);
    CHECK(os::decideAppGyroAction(InputEvent::DOWN, true) ==
          os::NavAction::APP_GYRO_EVENT);
    CHECK(os::decideAppGyroAction(InputEvent::UP, false) ==
          os::NavAction::NONE);
    CHECK(os::decideAppGyroAction(InputEvent::DOWN, false) ==
          os::NavAction::NONE);
    CHECK(os::decideAppGyroAction(InputEvent::TAP, true) ==
          os::NavAction::NONE);
    CHECK(os::decideAppGyroAction(InputEvent::PRESS, true) ==
          os::NavAction::NONE);
    CHECK(os::decideAppGyroAction(InputEvent::MEDIUM_HOLD, true) ==
          os::NavAction::NONE);
    CHECK(os::decideAppGyroAction(InputEvent::LONG_HOLD, true) ==
          os::NavAction::NONE);
    CHECK(os::decideAppGyroAction(InputEvent::NONE, true) ==
          os::NavAction::NONE);
  }

  // =========================================================
  // 1. Root menu UP/DOWN (the previously-working path, unchanged).
  // =========================================================
  {
    GyroNavSim sim;
    sim.pollGyro(InputEvent::DOWN);  // HOME tilt opens the menu
    CHECK(sim.screen == os::NavScreen::MENU);
    CHECK(sim.menu.index() == 0);  // reset on entry: Clock

    sim.pollGyro(InputEvent::DOWN);
    CHECK(sim.menu.index() == 1);  // Games
    sim.pollGyro(InputEvent::DOWN);
    CHECK(sim.menu.index() == 2);  // Timer
    sim.pollGyro(InputEvent::UP);
    CHECK(sim.menu.index() == 1);  // one row per event, both directions

    // Wrap down: 6 rows, index 1 -> ... -> 0 -> 5.
    sim.pollGyro(InputEvent::UP);
    CHECK(sim.menu.index() == 0);
    sim.pollGyro(InputEvent::UP);
    CHECK(sim.menu.index() == 5);  // Website (wrap)
    sim.pollGyro(InputEvent::DOWN);
    CHECK(sim.menu.index() == 0);  // wrap forward

    // Sustained tilt = ONE event from the engine = ONE row step: the
    // shell never sees UP twice for one gesture (engine proven in §5;
    // here: two separate events = exactly two steps, never zero/skip).
    sim.pollGyro(InputEvent::DOWN);
    sim.pollGyro(InputEvent::DOWN);
    CHECK(sim.menu.index() == 2);

    // Non-nav events never move the root menu.
    sim.pollGyro(InputEvent::TAP);
    sim.pollGyro(InputEvent::PRESS);
    sim.pollGyro(InputEvent::NONE);
    CHECK(sim.menu.index() == 2);
  }

  // =========================================================
  // 2. Games Hub list UP/DOWN (select screen; never in-game).
  // =========================================================
  {
    GyroNavSim sim;
    sim.launch(4);  // games hub slot (menuAppSlot(GAMES))
    CHECK(sim.hub.inSelect());
    CHECK(sim.hub.acceptsGyroNav());  // select list is active

    sim.pollGyro(InputEvent::DOWN);
    CHECK(sim.hub.selectedGame() == 1);  // Reaction Test
    sim.pollGyro(InputEvent::DOWN);
    CHECK(sim.hub.selectedGame() == 2);  // Gyro Game
    sim.pollGyro(InputEvent::DOWN);
    CHECK(sim.hub.selectedGame() == 0);  // wrap forward (3 entries)
    sim.pollGyro(InputEvent::UP);
    CHECK(sim.hub.selectedGame() == 2);  // wrap backward
    sim.pollGyro(InputEvent::UP);
    CHECK(sim.hub.selectedGame() == 1);  // Reaction Test

    // A tilt NEVER launches a game — only MEDIUM_HOLD does (touch).
    sim.pollGyro(InputEvent::DOWN);
    CHECK(sim.hub.inSelect());

    // In-game (selection 2 = Gyro Game opened): the hub stops
    // accepting gyro nav, so the shell cannot deliver a tilt; a direct
    // delivery is also a no-op (defense in depth — game inputs stay
    // touch-only and the game screens never touch the select index
    // anyway). Active Gyro Game gameplay can never navigate.
    sim.hub.update(kNow, InputEvent::MEDIUM_HOLD);  // open Gyro Game (idx 2)
    CHECK(sim.hub.inGame());
    CHECK(!sim.hub.acceptsGyroNav());
    const uint8_t before = sim.hub.selectedGame();
    sim.hub.update(kNow, InputEvent::UP);
    sim.hub.update(kNow, InputEvent::DOWN);
    CHECK(sim.hub.selectedGame() == before);  // in-game tilts do nothing

    // Start the run (touch) and re-assert: a running Gyro Game never
    // accepts a tilt either, and a delivered tilt does not exit, does
    // not navigate, and does not disturb the run.
    sim.hub.update(kNow, InputEvent::TAP);
    CHECK(sim.hub.gyroState().running);
    CHECK(!sim.hub.acceptsGyroNav());
    sim.hub.update(kNow, InputEvent::DOWN);
    sim.hub.update(kNow, InputEvent::UP);
    CHECK(sim.hub.inGame());
    CHECK(sim.hub.gyroState().running);
    CHECK(sim.hub.selectedGame() == before);

    // Re-entering the app restores the gyro-navigable select screen
    // (begin() resets the hub; the shell launches it fresh).
    sim.screen = os::NavScreen::MENU;
    sim.launch(4);
    CHECK(sim.hub.inSelect());
    CHECK(sim.hub.acceptsGyroNav());
  }

  // Hub select list through the real shell routing: tilt UP selects
  // the PREVIOUS game and a MEDIUM_HOLD launch still opens THAT game.
  {
    GyroNavSim sim;
    sim.launch(4);
    sim.pollGyro(InputEvent::DOWN);  // -> 1 Reaction Test
    sim.pollGyro(InputEvent::DOWN);  // -> 2 Gyro Game
    sim.pollGyro(InputEvent::UP);    // -> 1 Reaction Test
    CHECK(sim.hub.selectedGame() == 1);
    sim.hub.update(kNow, InputEvent::MEDIUM_HOLD);
    CHECK(sim.hub.inGame());
    CHECK(!sim.hub.inSelect());
  }

  // =========================================================
  // 3. Settings list UP/DOWN (selection only, never adjusts).
  // =========================================================
  {
    GyroNavSim sim;
    sim.launch(2);  // settings slot
    CHECK(sim.settings.acceptsGyroNav());
    CHECK(sim.settings.model().current() == os::SettingsItem::CONTRAST);

    sim.pollGyro(InputEvent::DOWN);
    CHECK(sim.settings.model().current() ==
          os::SettingsItem::SLEEP_TIMEOUT);
    sim.pollGyro(InputEvent::DOWN);
    CHECK(sim.settings.model().current() == os::SettingsItem::VOLUME);
    sim.pollGyro(InputEvent::UP);
    CHECK(sim.settings.model().current() ==
          os::SettingsItem::SLEEP_TIMEOUT);

    // Wrap backward past the first row, forward past the last.
    sim.pollGyro(InputEvent::UP);
    sim.pollGyro(InputEvent::UP);
    CHECK(sim.settings.model().current() == os::SettingsItem::ABOUT);
    sim.pollGyro(InputEvent::DOWN);
    CHECK(sim.settings.model().current() == os::SettingsItem::CONTRAST);

    // A tilt is selection ONLY: no value changes, nothing persisted.
    const os::OsSettings before = sim.settings.settings();
    sim.pollGyro(InputEvent::DOWN);
    sim.pollGyro(InputEvent::DOWN);
    CHECK(sim.settings.model().current() == os::SettingsItem::VOLUME);
    CHECK(!sim.settings.dirty());
    CHECK(sim.settings.settings().contrast == before.contrast);
    CHECK(sim.settings.settings().volume == before.volume);
    CHECK(sim.settings.settings().sleepTimeout == before.sleepTimeout);
    CHECK(sim.settings.settings().gameSounds == before.gameSounds);

    // About page: a tilt closes it and moves the selection (the
    // app's existing UP/DOWN semantics), never toggles it open.
    sim.pollGyro(InputEvent::UP);
    sim.pollGyro(InputEvent::UP);
    sim.pollGyro(InputEvent::UP);  // -> ABOUT (wrap)
    sim.settings.update(kNow, InputEvent::MEDIUM_HOLD);  // open About
    CHECK(sim.settings.aboutPage());
    sim.pollGyro(InputEvent::DOWN);
    CHECK(!sim.settings.aboutPage());
    CHECK(sim.settings.model().current() == os::SettingsItem::CONTRAST);
  }

  // =========================================================
  // 4. Timer SET presets UP/DOWN; countdown phases reject tilts.
  // =========================================================
  {
    GyroNavSim sim;
    sim.launch(5);  // timer slot
    CHECK(sim.timer.acceptsGyroNav());  // SET = preset list
    CHECK(sim.timer.model().presetIndex() == 0);

    sim.pollGyro(InputEvent::DOWN);
    CHECK(sim.timer.model().presetIndex() == 1);  // 30 s
    sim.pollGyro(InputEvent::DOWN);
    CHECK(sim.timer.model().presetIndex() == 2);  // 60 s
    sim.pollGyro(InputEvent::UP);
    CHECK(sim.timer.model().presetIndex() == 1);
    sim.pollGyro(InputEvent::UP);
    sim.pollGyro(InputEvent::UP);
    CHECK(sim.timer.model().presetIndex() == 6);  // wrap to 600 s
    CHECK(sim.timer.model().durationMs() == 600000);
    sim.pollGyro(InputEvent::DOWN);
    CHECK(sim.timer.model().presetIndex() == 0);  // wrap to 10 s

    // A tilt never starts the countdown (only MEDIUM_HOLD does).
    CHECK(sim.timer.model().phase() == os::TimerPhase::SET);
    sim.timer.update(kNow, InputEvent::MEDIUM_HOLD);
    CHECK(sim.timer.model().phase() == os::TimerPhase::RUNNING);
    CHECK(!sim.timer.acceptsGyroNav());  // not a list anymore

    // RUNNING: the shell cannot deliver a tilt; a direct delivery is
    // also a no-op — the countdown state is untouched.
    const uint8_t preset = sim.timer.model().presetIndex();
    const uint32_t remaining = sim.timer.model().remainingMs();
    sim.timer.update(kNow + 100, InputEvent::UP);
    sim.timer.update(kNow + 100, InputEvent::DOWN);
    CHECK(sim.timer.model().phase() == os::TimerPhase::RUNNING);
    CHECK(sim.timer.model().presetIndex() == preset);
    CHECK(sim.timer.model().remainingMs() == remaining - 100);

    // PAUSED and DONE also report false (no list screen).
    sim.timer.update(kNow + 200, InputEvent::TAP);  // pause
    CHECK(sim.timer.model().phase() == os::TimerPhase::PAUSED);
    CHECK(!sim.timer.acceptsGyroNav());
  }

  // =========================================================
  // 5. No duplicate navigation events.
  // =========================================================
  // 5a. Engine: one sustained tilt gesture yields EXACTLY one event,
  //     no matter how long the tilt is held; only a genuine return to
  //     neutral re-arms, and the rate limit swallows a too-soon second
  //     gesture. (Firmware tune: alpha 0.5 -> the seeded first sample
  //     of a 30 deg tilt reaches the trigger zone immediately, the
  //     3-sample debounce fires DOWN at exactly t+20 ms.)
  {
    hal::GyroTune t;
    t.rateLimitMs = 250;
    hal::GyroTiltEngine e(t);
    // 2 s of sustained tilt: exactly one DOWN event total.
    CHECK(countEvents(e, 30.0f, 1000, 200) == 1);
    CHECK(e.latched());
    // Hold tilted even longer: still exactly one (latch holds).
    CHECK(countEvents(e, 30.0f, 3000, 200) == 0);

    // Return to neutral re-arms silently (EMA crosses the 12 deg
    // release zone after two -5 deg samples; no event fires).
    CHECK(countEvents(e, -5.0f, 5000, 10) == 0);
    CHECK(!e.latched());
    // A fresh gesture fires exactly once (UP this time).
    CHECK(countEvents(e, -30.0f, 5100, 200) == 1);
    CHECK(e.latched());

    // Full neutral re-arm again, then one more single event.
    CHECK(countEvents(e, 0.0f, 8000, 30) == 0);
    CHECK(countEvents(e, -30.0f, 8300, 200) == 1);
  }

  // 5a-bis. Rate limit trim: after an event at 1020 ms, a re-tilt
  //     inside the 250 ms window is swallowed COMPLETELY (the streak
  //     resets every suppressed sample) and the same held tilt then
  //     fires exactly once past the window — one gesture can never
  //     produce two events, however it is held.
  {
    hal::GyroTune t;
    t.rateLimitMs = 250;
    hal::GyroTiltEngine e(t);
    CHECK(countEvents(e, 30.0f, 1000, 6) == 1);   // fires at 1020
    CHECK(countEvents(e, -5.0f, 1080, 3) == 0);   // silent re-arm
    CHECK(!e.latched());
    CHECK(countEvents(e, 30.0f, 1110, 16) == 0);  // < 1270: swallowed
    CHECK(countEvents(e, 30.0f, 1280, 100) == 1);  // past the window
  }

  // 5b. Routing: one delivered event = exactly one row, in every
  //     list. Two events = exactly two rows (never zero, never a
  //     skip). Also: a NONE or non-nav event moves nothing.
  {
    GyroNavSim sim;
    sim.launch(4);
    const uint8_t start = sim.hub.selectedGame();
    sim.pollGyro(InputEvent::DOWN);
    CHECK(sim.hub.selectedGame() ==
          (uint8_t)((start + 1) % os::GamesHubApp::GAME_COUNT));
    sim.pollGyro(InputEvent::DOWN);
    CHECK(sim.hub.selectedGame() ==
          (uint8_t)((start + 2) % os::GamesHubApp::GAME_COUNT));
    sim.pollGyro(InputEvent::NONE);
    sim.pollGyro(InputEvent::TAP);
    CHECK(sim.hub.selectedGame() ==
          (uint8_t)((start + 2) % os::GamesHubApp::GAME_COUNT));
  }

  // 5c. Wake policy integration: the wake tilt (and everything inside
  //     the post-wake cooldown) is consumed by the power manager ALONE
  //     — it reaches NEITHER the root menu NOR any app list.
  {
    GyroNavSim sim;
    // Wake on the HOME screen: the tilt opens nothing, navigates
    // nothing; the device stays on HOME.
    sim.pollGyro(InputEvent::UP, true, 0);
    CHECK(sim.screen == os::NavScreen::HOME);

    // Inside the cooldown window: still consumed.
    sim.screen = os::NavScreen::MENU;
    const uint8_t idx = sim.menu.index();
    sim.pollGyro(InputEvent::DOWN, false,
                 os::GYRO_WAKE_COOLDOWN_MS - 1);
    CHECK(sim.menu.index() == idx);

    // After the cooldown the same tilt navigates the root menu again.
    sim.pollGyro(InputEvent::DOWN, false, os::GYRO_WAKE_COOLDOWN_MS);
    CHECK(sim.menu.index() == (uint8_t)((idx + 1) % sim.menu.count()));

    // Wake/cooldown tilts never land in an app list either. The wake
    // cycle itself returns the shell to the home face (loop(): enterHome
    // before routing) — the consumed tilt navigates nothing there.
    sim.launch(2);
    CHECK(sim.settings.model().current() == os::SettingsItem::CONTRAST);
    sim.pollGyro(InputEvent::DOWN, true, 0);
    CHECK(sim.screen == os::NavScreen::HOME);  // wake -> home face
    CHECK(sim.settings.model().current() == os::SettingsItem::CONTRAST);

    // An app list open DURING the cooldown window (direct launch, as
    // the shell only reaches an app list this fast through the sim):
    // the wake gate swallows the tilt before any screen logic, so the
    // list cannot navigate and the screen cannot flip.
    sim.launch(2);
    sim.pollGyro(InputEvent::DOWN, false, 0);
    CHECK(sim.screen == os::NavScreen::APP);
    CHECK(sim.settings.model().current() == os::SettingsItem::CONTRAST);

    // Past the cooldown the same tilt navigates the app list again.
    sim.pollGyro(InputEvent::DOWN, false, os::GYRO_WAKE_COOLDOWN_MS);
    CHECK(sim.screen == os::NavScreen::APP);
    CHECK(sim.settings.model().current() ==
          os::SettingsItem::SLEEP_TIMEOUT);
  }

  // =========================================================
  // 6. No root-menu navigation while an app list is active — and no
  //    app-list navigation from the root menu. One screen, one list.
  // =========================================================
  {
    GyroNavSim sim;
    sim.screen = os::NavScreen::MENU;
    sim.pollGyro(InputEvent::DOWN);  // index 1 (Games)
    sim.pollGyro(InputEvent::DOWN);  // index 2 (Timer)
    CHECK(sim.menu.index() == 2);

    // Open settings via a direct launch (the touch path's effect):
    // the root menu index must stay frozen while the app list
    // navigates.
    sim.launch(2);
    sim.pollGyro(InputEvent::DOWN);  // -> SLEEP_TIMEOUT
    sim.pollGyro(InputEvent::DOWN);  // -> VOLUME
    sim.pollGyro(InputEvent::UP);    // -> SLEEP_TIMEOUT
    CHECK(sim.settings.model().current() ==
          os::SettingsItem::SLEEP_TIMEOUT);
    CHECK(sim.menu.index() == 2);  // root menu NOT navigated
    CHECK(sim.screen == os::NavScreen::APP);  // no screen change

    // A gyro event cannot exit the app into the menu by itself.
    sim.pollGyro(InputEvent::UP);
    CHECK(sim.screen == os::NavScreen::APP);

    // Same guarantee with the games hub (consumesAllGestures app).
    sim.launch(4);
    sim.pollGyro(InputEvent::DOWN);
    CHECK(sim.hub.selectedGame() == 1);
    CHECK(sim.menu.index() == 2);
    CHECK(sim.screen == os::NavScreen::APP);

    // Back on the MENU screen the app list stays frozen (leaving the
    // app screen without relaunching preserves the app's state).
    sim.screen = os::NavScreen::MENU;
    sim.pollGyro(InputEvent::DOWN);
    CHECK(sim.menu.index() == 3);
    CHECK(sim.hub.selectedGame() == 1);
  }

  // =========================================================
  // 7. Touch navigation regression — the gesture language is
  //    unchanged by the gyro routing (touch decisions + app touch
  //    paths with the new UP/DOWN branches present).
  // =========================================================
  {
    // Root menu touch decisions (unchanged; the deep 0.6.5 suite
    // keeps running — these pin the contract at this layer too).
    CHECK(os::decideMenuAction(InputEvent::TAP, 0) ==
          os::NavAction::MENU_NEXT);
    CHECK(os::decideMenuAction(InputEvent::MEDIUM_HOLD, 600) ==
          os::NavAction::MENU_SELECT);
    CHECK(os::decideMenuAction(InputEvent::LONG_HOLD,
                               os::TOUCH_MENU_BACK_MS) ==
          os::NavAction::MENU_BACK_FACE);
    CHECK(os::decideMenuAction(InputEvent::LONG_HOLD, 1500) ==
          os::NavAction::MENU_SELECT);
    CHECK(os::decideAppAction(InputEvent::LONG_HOLD, false) ==
          os::NavAction::APP_TO_MENU);
    CHECK(os::decideAppAction(InputEvent::LONG_HOLD, true) ==
          os::NavAction::APP_EVENT);
    CHECK(os::decideAppAction(InputEvent::TAP, false) ==
          os::NavAction::APP_EVENT);

    // Games hub touch path: TAP next, MEDIUM_HOLD open, LONG_HOLD exit.
    {
      os::GamesHubApp hub;
      hub.begin();
      CHECK(hub.inSelect());
      hub.update(kNow, InputEvent::TAP);
      CHECK(hub.selectedGame() == 1);
      hub.update(kNow, InputEvent::TAP);
      CHECK(hub.selectedGame() == 2);
      hub.update(kNow, InputEvent::MEDIUM_HOLD);
      CHECK(hub.inGame());  // Gyro Game opened (title screen)
      CHECK(!hub.exitRequested());
      hub.update(kNow, InputEvent::LONG_HOLD);
      // In-game LONG_HOLD with the run not started -> back to select
      // (the same exit route every game screen shares).
      CHECK(hub.inSelect());
      hub.update(kNow, InputEvent::LONG_HOLD);
      CHECK(hub.exitRequested());  // select screen exit -> shell menu
    }

    // Settings touch path: TAP next, MEDIUM_HOLD adjusts ONLY the
    // selected item, values wrap.
    {
      os::MemorySettingsStore store;
      os::SettingsApp app(&store);
      app.setSettings(os::defaultSettings());
      app.begin();
      app.update(kNow, InputEvent::TAP);  // -> SLEEP_TIMEOUT
      CHECK(app.model().current() == os::SettingsItem::SLEEP_TIMEOUT);
      app.update(kNow, InputEvent::MEDIUM_HOLD);  // adjust value
      CHECK(app.dirty());
      CHECK(app.settings().sleepTimeout != os::SleepTimeout::OFF);
      app.update(kNow, InputEvent::TAP);
      app.update(kNow, InputEvent::TAP);  // -> GAME_SFX
      app.update(kNow, InputEvent::MEDIUM_HOLD);
      CHECK(app.settings().gameSounds == false);  // toggled
    }

    // Timer touch path: TAP cycles forward, MEDIUM_HOLD starts,
    // RUNNING TAP pauses — untouched by the gyro branches.
    {
      os::TimerApp app;
      app.begin();
      app.update(kNow, InputEvent::TAP);
      CHECK(app.model().presetIndex() == 1);
      app.update(kNow, InputEvent::MEDIUM_HOLD);
      CHECK(app.model().phase() == os::TimerPhase::RUNNING);
      app.update(kNow + 50, InputEvent::TAP);
      CHECK(app.model().phase() == os::TimerPhase::PAUSED);
    }
  }

  // =========================================================
  // 8. Non-list apps never accept gyro nav (contract defaults).
  // =========================================================
  {
    os::ClockApp clock;
    os::SoundTestApp sound(nullptr);
    os::WebsiteApp website;
    CHECK(!clock.acceptsGyroNav());
    CHECK(!sound.acceptsGyroNav());
    CHECK(!website.acceptsGyroNav());
    // And the pure router honors that: no delivery, no leak.
    CHECK(os::decideAppGyroAction(InputEvent::DOWN,
                                  clock.acceptsGyroNav()) ==
          os::NavAction::NONE);
  }

  // =========================================================
  // 9. Same-cycle conflict: a tilt and a touch gesture arriving in
  //    ONE polling cycle produce exactly ONE navigation action.
  //
  //    Pre-fix bug (executor delivered gyroEv AND ev to the app in
  //    the same poll): every list screen treats TAP and DOWN as the
  //    same action, so DOWN+TAP moved TWO rows, UP+TAP moved none,
  //    and DOWN+MEDIUM_HOLD moved the selection right before the
  //    launch (accidental app selection).
  // =========================================================

  // 9a. The pure priority gate: release-classified touch gestures
  //     suppress the same-cycle tilt; PRESS/NONE never block it; no
  //     tilt means the gate is transparent.
  {
    CHECK(os::gateGyroForAppCycle(InputEvent::TAP, InputEvent::DOWN) ==
          InputEvent::NONE);
    CHECK(os::gateGyroForAppCycle(InputEvent::TAP, InputEvent::UP) ==
          InputEvent::NONE);
    CHECK(os::gateGyroForAppCycle(InputEvent::MEDIUM_HOLD,
                                  InputEvent::DOWN) == InputEvent::NONE);
    CHECK(os::gateGyroForAppCycle(InputEvent::MEDIUM_HOLD,
                                  InputEvent::UP) == InputEvent::NONE);
    CHECK(os::gateGyroForAppCycle(InputEvent::LONG_HOLD,
                                  InputEvent::DOWN) == InputEvent::NONE);
    CHECK(os::gateGyroForAppCycle(InputEvent::LONG_HOLD,
                                  InputEvent::UP) == InputEvent::NONE);
    CHECK(os::gateGyroForAppCycle(InputEvent::PRESS,
                                  InputEvent::DOWN) == InputEvent::DOWN);
    CHECK(os::gateGyroForAppCycle(InputEvent::PRESS,
                                  InputEvent::UP) == InputEvent::UP);
    CHECK(os::gateGyroForAppCycle(InputEvent::NONE,
                                  InputEvent::DOWN) == InputEvent::DOWN);
    CHECK(os::gateGyroForAppCycle(InputEvent::NONE,
                                  InputEvent::UP) == InputEvent::UP);
    CHECK(os::gateGyroForAppCycle(InputEvent::TAP,
                                  InputEvent::NONE) == InputEvent::NONE);
    CHECK(os::gateGyroForAppCycle(InputEvent::NONE,
                                  InputEvent::NONE) == InputEvent::NONE);
  }

  // 9b. Games Hub SELECT: gyro DOWN + touch TAP in one cycle = ONE row.
  {
    GyroNavSim sim;
    sim.launch(4);
    CHECK(sim.hub.selectedGame() == 0);
    sim.pollCycle(InputEvent::TAP, InputEvent::DOWN);
    CHECK(sim.hub.selectedGame() == 1);  // one step, NOT two
    CHECK(sim.hub.inSelect());           // nothing launched
  }

  // 9c. Games Hub SELECT: gyro UP + touch TAP in one cycle = exactly
  //     ONE action: the TAP's step (touch wins). Pre-fix this pair
  //     delivered BOTH events and netted ZERO movement — the tilt
  //     stepped back and the tap stepped forward again, so the user
  //     saw their tap do nothing.
  {
    GyroNavSim sim;
    sim.launch(4);
    sim.pollCycle(InputEvent::TAP, InputEvent::UP);
    CHECK(sim.hub.selectedGame() == 1);  // the tap's one step, not zero
    CHECK(sim.hub.inSelect());
  }

  // 9d. Settings list: same-cycle conflicts move exactly one row and
  //     never adjust a value (selection only, dirty flag stays false).
  {
    GyroNavSim sim;
    sim.launch(2);
    const os::OsSettings before = sim.settings.settings();
    sim.pollCycle(InputEvent::TAP, InputEvent::DOWN);
    CHECK(sim.settings.model().current() ==
          os::SettingsItem::SLEEP_TIMEOUT);
    sim.pollCycle(InputEvent::TAP, InputEvent::UP);
    CHECK(sim.settings.model().current() == os::SettingsItem::VOLUME);
    CHECK(!sim.settings.dirty());
    CHECK(sim.settings.settings().contrast == before.contrast);
    CHECK(sim.settings.settings().volume == before.volume);
    CHECK(sim.settings.settings().sleepTimeout == before.sleepTimeout);
  }

  // 9e. Timer preset list: gyro DOWN + touch TAP in one cycle = ONE
  //     preset step, countdown never starts.
  {
    GyroNavSim sim;
    sim.launch(5);
    sim.pollCycle(InputEvent::TAP, InputEvent::DOWN);
    CHECK(sim.timer.model().presetIndex() == 1);  // 30 s, one step only
    CHECK(sim.timer.model().phase() == os::TimerPhase::SET);
    sim.pollCycle(InputEvent::TAP, InputEvent::UP);
    CHECK(sim.timer.model().presetIndex() == 2);  // the tap's one step
    CHECK(sim.timer.model().phase() == os::TimerPhase::SET);
  }

  // 9f. Games Hub: gyro DOWN + MEDIUM_HOLD in one cycle — the launch
  //     acts on the PRE-TILT selection with NO movement (pre-fix the
  //     tilt moved the selection and the hold then launched the newly
  //     highlighted game: accidental app selection).
  {
    GyroNavSim sim;
    sim.launch(4);  // selection 0 = Jump
    sim.pollCycle(InputEvent::MEDIUM_HOLD, InputEvent::DOWN);
    CHECK(sim.hub.inGame());
    CHECK(sim.hub.selectedGame() == 0);  // Jump — the selection the
                                         // user held on, unmoved
  }

  // 9g. Games Hub select: LONG_HOLD (exit) + gyro DOWN in one cycle —
  //     the shell returns to the menu and no row moved.
  {
    GyroNavSim sim;
    sim.launch(4);
    sim.pollCycle(InputEvent::LONG_HOLD, InputEvent::DOWN);
    CHECK(sim.screen == os::NavScreen::MENU);  // exit honored
    CHECK(sim.hub.selectedGame() == 0);        // selection untouched
    CHECK(!sim.hub.inGame());
  }

  // 9h. Non-hub app: LONG_HOLD (universal back) + gyro DOWN in one
  //     cycle — the shell pre-empts the back gesture before any gyro
  //     delivery; exactly one action (exit), no movement.
  {
    GyroNavSim sim;
    sim.launch(2);
    sim.pollCycle(InputEvent::LONG_HOLD, InputEvent::DOWN);
    CHECK(sim.screen == os::NavScreen::MENU);
    CHECK(sim.settings.model().current() == os::SettingsItem::CONTRAST);
  }

  // 9i. PRESS + tilt in one cycle: PRESS is the instant contact event
  //     (no app-list action — every list screen ignores it), so the
  //     tilt still navigates, exactly like the MENU screen where the
  //     gyro branch runs whenever the touch decision was NONE.
  {
    GyroNavSim sim;
    sim.launch(2);
    sim.pollCycle(InputEvent::PRESS, InputEvent::DOWN);
    CHECK(sim.settings.model().current() ==
          os::SettingsItem::SLEEP_TIMEOUT);
  }

  // 9j. Root menu: touch TAP + gyro DOWN in one cycle = ONE row (the
  //     else-if chain already resolved this; pinned here at the
  //     combined-cycle level).
  {
    GyroNavSim sim;
    sim.screen = os::NavScreen::MENU;
    sim.menu.reset();  // row 0 = Clock
    sim.pollCycle(InputEvent::TAP, InputEvent::DOWN);
    CHECK(sim.menu.index() == 1);  // one step, not two
  }

  // 9k. HOME face: touch TAP + tilt in one cycle = the face reaction
  //     only; the tilt does NOT also open the menu (decideHomeAction
  //     checks every touch event before any gyro event).
  {
    GyroNavSim sim;
    CHECK(sim.screen == os::NavScreen::HOME);
    sim.pollCycle(InputEvent::TAP, InputEvent::DOWN);
    CHECK(sim.screen == os::NavScreen::HOME);
  }

  // =========================================================
  // 10. Consecutive polling cycles: the same-cycle gate is stateless
  //     — events arriving in SEPARATE cycles each produce their own
  //     action (no suppression leaks across cycles, and no queueing
  //     that would replay the tilt one cycle later).
  // =========================================================
  {
    GyroNavSim sim;
    sim.launch(4);
    sim.pollCycle(InputEvent::NONE, InputEvent::DOWN);  // N: gyro only
    CHECK(sim.hub.selectedGame() == 1);
    sim.pollCycle(InputEvent::TAP, InputEvent::NONE);   // N+1: touch only
    CHECK(sim.hub.selectedGame() == 2);
    sim.pollCycle(InputEvent::TAP, InputEvent::DOWN);   // N+2: conflict
    CHECK(sim.hub.selectedGame() == 0);                 // one action (wrap)
    sim.pollCycle(InputEvent::NONE, InputEvent::UP);    // N+3: gyro only
    CHECK(sim.hub.selectedGame() == 2);
  }

  // Settings across cycles: gyro step, touch step, conflict step —
  // each cycle acts exactly once.
  {
    GyroNavSim sim;
    sim.launch(2);
    sim.pollCycle(InputEvent::NONE, InputEvent::DOWN);
    CHECK(sim.settings.model().current() ==
          os::SettingsItem::SLEEP_TIMEOUT);
    sim.pollCycle(InputEvent::TAP, InputEvent::NONE);
    CHECK(sim.settings.model().current() == os::SettingsItem::VOLUME);
    sim.pollCycle(InputEvent::TAP, InputEvent::DOWN);
    CHECK(sim.settings.model().current() == os::SettingsItem::GAME_SFX);
    CHECK(!sim.settings.dirty());  // navigation never adjusts values
  }

  // =========================================================
  // 11. Wake gesture followed by navigation: the wake tilt is consumed
  //     by the power manager ALONE (existing §5c contract), a touch
  //     gesture in the SAME wake cycle still acts (touch is never
  //     wake-gated), and after the cooldown BOTH channels navigate
  //     again — end to end: wake -> menu -> launch -> tilt.
  // =========================================================
  {
    GyroNavSim sim;
    // Wake cycle carrying a touch TAP as well: the tilt is consumed
    // (wake), the TAP is the face reaction — no navigation anywhere.
    sim.pollCycle(InputEvent::TAP, InputEvent::DOWN, true, 0);
    CHECK(sim.screen == os::NavScreen::HOME);

    // Inside the cooldown nothing navigates either.
    sim.pollCycle(InputEvent::NONE, InputEvent::DOWN, false,
                  os::GYRO_WAKE_COOLDOWN_MS - 1);
    CHECK(sim.screen == os::NavScreen::HOME);

    // After the cooldown the tilt opens the menu again.
    sim.pollCycle(InputEvent::NONE, InputEvent::DOWN, false,
                  os::GYRO_WAKE_COOLDOWN_MS);
    CHECK(sim.screen == os::NavScreen::MENU);
    CHECK(sim.menu.index() == 0);  // menu.reset() on entry

    // Touch navigation works right after the wake (never suppressed).
    sim.pollCycle(InputEvent::TAP, InputEvent::NONE);
    CHECK(sim.menu.index() == 1);  // Games row

    // Select via MEDIUM_HOLD and tilt-navigate the hub list.
    sim.pollCycle(InputEvent::MEDIUM_HOLD, InputEvent::NONE);
    CHECK(sim.screen == os::NavScreen::APP);
    CHECK(sim.hub.inSelect());
    sim.pollCycle(InputEvent::NONE, InputEvent::DOWN);
    CHECK(sim.hub.selectedGame() == 1);
  }
}
