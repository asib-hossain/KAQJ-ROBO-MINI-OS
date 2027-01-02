// ============================================================
// test_startup_nav.cpp — 0.7.0 startup navigation regression suite
//
// Owner report (Era OS 0.7.0 gyro integration): "When Era is powered
// ON, it opens a Function/Menu screen instead of staying on the
// default Dasai Mochi Face screen."
//
// Root cause (REPRODUCED on the pre-fix tree before the fix): boot
// itself is correct — shell.screen defaults to Screen::HOME and
// runShellBoot() ends with enterHome() at step 8. The bug is an
// UNINTENDED NAVIGATION EVENT in the first polls after boot: the
// gyro driver's calibration measures ONLY gyro bias (never the
// boot-time orientation), so the tilt engine starts ARMED and seeds
// its filter from whatever angle the robot happens to be at while it
// is plugged in (lying on its side, leaning, held in hand). A
// tilted-but-calm device fires UP/DOWN within ~30 ms of the face
// appearing, and the HOME rule "any gyro event opens the menu"
// (decideHomeAction) opened the Function/Menu BY ITSELF. The 0.7.0
// wake gate (gateGyroForNav) only covered the SLEEP->wake transition
// — power-on had no equivalent gate.
//
// The fix extends the SAME shared gate with a BOOT window:
// gateGyroForNav(ev, woke, wakeAge, bootAge) swallows gyro events
// for GYRO_BOOT_COOLDOWN_MS (1000 ms) after the face appears — boot
// is treated exactly like a wake for the gyro channel. The engine
// still latches behind the gate (one event per completed tilt, so
// nothing is queued for replay), touch is NEVER gated, and
// deliberate tilt navigation resumes unchanged after the window.
//
// Required verifications (startup task):
//  1. Power ON -> Face screen (boot state + stays).
//  2. Startup -> no automatic Function/Menu opening (tilted at boot).
//  3. Face + short touch -> existing intended behavior.
//  4. Face + LONG PRESS -> Function/Menu opens (threshold unchanged).
//  5. Function/Menu -> Back -> Face screen.
//  6. Gyroscope movement during startup -> no accidental opening.
//  7. Normal gyro navigation after startup still works.
// plus the pure boot-window gate table and the touch-noise-at-boot
// structural regression.
//
// StartupNavSim models main.cpp loop() + handleInput() for the
// startup window: one pollCycle() = one polling cycle = ONE fresh
// data-ready frame through the REAL tilt engine, the REAL gate (wake
// window AND boot window, in the executor's argument order) and the
// REAL pure screen decisions, with the executor's thin effects
// replicated (menu prev/next/select, screen flips, one update() call
// per delivered event) — the same proven shape as GyroNavSim.
// ============================================================
#include <stdint.h>

#include "apps/games_hub.h"
#include "apps/settings_app.h"
#include "apps/timer_app.h"
#include "hal/gyro_math.h"
#include "hal/touch_decoder.h"
#include "os_core/menu_model.h"
#include "os_core/os_constants.h"
#include "os_core/settings_store.h"
#include "os_core/shell_nav.h"

#include "test_main.h"

using hal::InputEvent;

namespace {

constexpr int16_t kOneG = 16384;   // ±2 g scale: 1 g
constexpr uint32_t kStep = 10;     // poll period ms (100 Hz sample rate)
constexpr uint32_t kBootAt = 2500; // boot done: the face appears

// A device tilted by angleDeg around the X axis (Y-Z mount plane).
// `rateLsb` != 0 adds gyro rate (motion) to every axis.
hal::GyroSample frameAt(float angleDeg, int16_t rateLsb = 0) {
  const float rad = angleDeg * 3.14159265f / 180.0f;
  hal::GyroSample s;
  s.ax = 0;
  s.ay = (int16_t)(sinf(rad) * kOneG);
  s.az = (int16_t)(cosf(rad) * kOneG);
  s.gx = rateLsb;
  s.gy = rateLsb;
  s.gz = rateLsb;
  return s;
}

// ------------------------------------------------------------
// StartupNavSim — the shell's startup window, end to end, without
// hardware. Decisions call the REAL pure functions in the SAME order
// the executor wires them (wake+boot gate -> screen decision ->
// same-cycle priority -> single update per delivered event).
// ------------------------------------------------------------
struct StartupNavSim {
  os::MenuModel menu;
  os::NavScreen screen{os::NavScreen::HOME};
  os::GamesHubApp hub;
  os::MemorySettingsStore store;
  os::SettingsApp settings{&store};
  os::TimerApp timer;
  uint8_t activeApp{200};  // "no app"
  bool gyroReady{true};
  hal::GyroTiltEngine engine;
  // boot/wake clocks, exactly the main.cpp state:
  uint32_t bootDoneAtMs{kBootAt};
  bool gyroHasWake{false};
  uint32_t gyroWakeAtMs{0};
  // diagnostics: what the engine produced vs what navigation saw
  int rawGyroEvents{0};
  int swallowedGyroEvents{0};

  StartupNavSim() {
    settings.setSettings(os::defaultSettings());
    // GyroInput::begin() during boot: 50 calm calibration frames
    // measure ONLY gyro bias — the boot-time orientation is unknown
    // to the driver, the tilt FSM stays armed (the bug's ingredient).
    engine.startCalibration();
    for (int i = 0; i < 50; ++i) engine.feedCalibration(0, 0, 0);
  }

  // Set the sensor frame the NEXT poll cycle reads.
  void feedFrame(hal::GyroSample s) { frame_ = s; }

  // The power manager wakes this cycle (main.cpp: enterHome BEFORE
  // the router sees the events; the wake poll's gyro event is spent).
  void wakeThisCycle() { wakePending_ = true; }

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

  void pollCycle(uint32_t now, InputEvent touchEv = InputEvent::NONE,
                 uint32_t touchGestureMs = 0) {
    const bool wokeThisPoll = wakePending_;
    wakePending_ = false;
    if (wokeThisPoll) {
      screen = os::NavScreen::HOME;
      gyroWakeAtMs = now;
      gyroHasWake = true;
    }
    // gyro HAL poll: one fresh data-ready frame -> one engine step.
    const InputEvent rawGyro =
        gyroReady ? engine.update(frame_, now) : InputEvent::NONE;
    if (rawGyro != InputEvent::NONE) ++rawGyroEvents;
    // main.cpp: wake age + boot age, then the shared gate (wake
    // window, boot window) — the exact executor argument order.
    const uint32_t wakeAge =
        gyroHasWake ? now - gyroWakeAtMs : UINT32_MAX;
    const uint32_t bootAgeMs = now - bootDoneAtMs;
    const InputEvent gated =
        os::gateGyroForNav(rawGyro, wokeThisPoll, wakeAge, bootAgeMs);
    if (rawGyro != InputEvent::NONE && gated == InputEvent::NONE) {
      ++swallowedGyroEvents;
    }
    if (screen == os::NavScreen::HOME) {
      // HOME: every touch event is decided BEFORE any gyro event
      // (decideHomeAction's own priority order).
      switch (os::decideHomeAction(touchEv, gyroReady, gated)) {
        case os::NavAction::HOME_REACT_PRESS:
        case os::NavAction::HOME_REACT_TAP:
          // The face reaction — navigation never moves.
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
      const os::NavAction a = os::decideMenuAction(touchEv, touchGestureMs);
      if (a == os::NavAction::MENU_NEXT) {
        menu.next();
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
    const InputEvent appGyroEv = os::gateGyroForAppCycle(touchEv, gated);
    if (os::decideAppGyroAction(appGyroEv, a->acceptsGyroNav()) ==
        os::NavAction::APP_GYRO_EVENT) {
      a->update(now, appGyroEv);
    }
    a->update(now, touchEv);
    if (a->exitRequested()) screen = os::NavScreen::MENU;
  }

  // Run `cycles` calm upright frames (device at rest on the desk).
  void runIdle(uint32_t startMs, int cycles) {
    feedFrame(frameAt(0.0f));
    for (int i = 0; i < cycles; ++i) {
      pollCycle(startMs + (uint32_t)i * kStep);
    }
  }

 private:
  bool wakePending_{false};
  hal::GyroSample frame_{};
};

}  // namespace

void run_startup_nav_tests() {
  // =========================================================
  // §0. The pure boot-window gate (shared routing layer).
  // =========================================================
  {
    // Default bootAgeMs (UINT32_MAX): every pre-existing 3-arg caller
    // (executor tests, routing sim) keeps byte-identical behavior.
    CHECK(os::gateGyroForNav(InputEvent::UP, false, UINT32_MAX) ==
          InputEvent::UP);
    CHECK(os::gateGyroForNav(InputEvent::DOWN, false, UINT32_MAX) ==
          InputEvent::DOWN);

    // Boot window swallows every tilt event.
    CHECK(os::gateGyroForNav(InputEvent::DOWN, false, UINT32_MAX, 0) ==
          InputEvent::NONE);
    CHECK(os::gateGyroForNav(InputEvent::UP, false, UINT32_MAX,
                             os::GYRO_BOOT_COOLDOWN_MS - 1) ==
          InputEvent::NONE);

    // The window edge is exact: first millisecond after -> pass.
    CHECK(os::gateGyroForNav(InputEvent::DOWN, false, UINT32_MAX,
                             os::GYRO_BOOT_COOLDOWN_MS) ==
          InputEvent::DOWN);
    CHECK(os::gateGyroForNav(InputEvent::UP, false, UINT32_MAX,
                             os::GYRO_BOOT_COOLDOWN_MS + 5000) ==
          InputEvent::UP);

    // NONE stays NONE inside and outside the window.
    CHECK(os::gateGyroForNav(InputEvent::NONE, false, UINT32_MAX, 0) ==
          InputEvent::NONE);
    CHECK(os::gateGyroForNav(InputEvent::NONE, false, UINT32_MAX,
                             UINT32_MAX) == InputEvent::NONE);

    // The boot case alone (device never slept/woken since boot).
    CHECK(os::gateGyroForNav(InputEvent::UP, false, UINT32_MAX, 500) ==
          InputEvent::NONE);
    CHECK(os::gateGyroForNav(InputEvent::DOWN, false, UINT32_MAX, 999) ==
          InputEvent::NONE);

    // Wake precedence is untouched: the wake poll and the wake
    // cooldown swallow regardless of the boot age.
    CHECK(os::gateGyroForNav(InputEvent::UP, true, 0, 0) ==
          InputEvent::NONE);
    CHECK(os::gateGyroForNav(InputEvent::DOWN, false,
                             os::GYRO_WAKE_COOLDOWN_MS - 1, 0) ==
          InputEvent::NONE);

    // Both windows expired: transparent again.
    CHECK(os::gateGyroForNav(InputEvent::DOWN, false,
                             os::GYRO_WAKE_COOLDOWN_MS,
                             os::GYRO_BOOT_COOLDOWN_MS) ==
          InputEvent::DOWN);
    // Wake age known but long past + boot window active: swallowed.
    CHECK(os::gateGyroForNav(InputEvent::UP, false, 999999, 500) ==
          InputEvent::NONE);
  }

  // =========================================================
  // §1 (required 1). Power ON -> Face screen.
  // =========================================================
  {
    StartupNavSim sim;
    // The boot contract: the shell state machine starts and STAYS on
    // the home face (Screen::HOME default + enterHome at boot step 8)
    // — the menu model is at its first row, untouched.
    CHECK(sim.screen == os::NavScreen::HOME);
    CHECK(sim.menu.index() == 0);
    // A calm, upright device on the desk: every cycle of the whole
    // startup window keeps the face on screen.
    sim.runIdle(sim.bootDoneAtMs, 120);  // 1.2 s — through the window
    CHECK(sim.screen == os::NavScreen::HOME);
    CHECK(sim.rawGyroEvents == 0);
  }

  // =========================================================
  // §2 (required 2). Startup -> no automatic Function/Menu opening.
  // THE REPRODUCTION: device tilted 30° (in the 22°..135° trigger
  // zone) and CALM at power-on. On the pre-fix tree this opened the
  // menu at t≈+20 ms (verified before the fix); the boot window now
  // consumes the initialization tilt.
  // =========================================================
  {
    StartupNavSim sim;
    sim.feedFrame(frameAt(30.0f));
    bool menuEverOpened = false;
    for (int i = 0; i < 150; ++i) {  // 1.5 s — through AND past it
      sim.pollCycle(sim.bootDoneAtMs + (uint32_t)i * kStep);
      if (sim.screen != os::NavScreen::HOME) menuEverOpened = true;
    }
    // The raw ingredient EXISTS: the engine fired its initialization
    // tilt (this is the exact event that opened the menu pre-fix).
    CHECK(sim.rawGyroEvents >= 1);
    // ...and the gate consumed it: no navigation, ever.
    CHECK(sim.swallowedGyroEvents >= 1);
    CHECK(menuEverOpened == false);
    CHECK(sim.screen == os::NavScreen::HOME);
    // No queued replay: the tilt persists, the engine stays latched
    // (one event per completed tilt) — the face remains.
    CHECK(sim.engine.latched());
    sim.feedFrame(frameAt(30.0f));
    for (int i = 0; i < 50; ++i) {
      sim.pollCycle(sim.bootDoneAtMs + 1500 + (uint32_t)i * kStep);
    }
    CHECK(sim.screen == os::NavScreen::HOME);
    CHECK(sim.rawGyroEvents == 1);  // nothing new fired while tilted
  }

  // =========================================================
  // §3 (required 3). Face + short touch -> existing intended
  // behavior (reaction only; navigation never moves).
  // =========================================================
  {
    StartupNavSim sim;
    // Contact start: the ONE mood reaction (silent, face-only).
    sim.pollCycle(sim.bootDoneAtMs + 100, InputEvent::PRESS);
    CHECK(sim.screen == os::NavScreen::HOME);
    CHECK(sim.menu.index() == 0);
    // A quick tap: reaction fallback path, still no navigation.
    sim.pollCycle(sim.bootDoneAtMs + 200, InputEvent::TAP, 200);
    CHECK(sim.screen == os::NavScreen::HOME);
    CHECK(sim.menu.index() == 0);
    // The menu contract is untouched: nothing selects anything.
  }

  // =========================================================
  // §4 (required 4). Face + LONG PRESS -> Function/Menu opens.
  // Classic decoder contract (PRESS -> one-shot HOLD at exactly
  // TOUCH_HOLD_MS) — and the menu hold works even INSIDE the boot
  // window: touch is never gated.
  // =========================================================
  {
    StartupNavSim sim;
    hal::TouchDecoder dec;  // classic mode = the HOME screen mode
    const uint32_t t0 = sim.bootDoneAtMs + 100;  // inside the window
    InputEvent ev = dec.feed(true, t0);
    CHECK(ev == InputEvent::PRESS);
    sim.pollCycle(t0, ev);
    CHECK(sim.screen == os::NavScreen::HOME);
    ev = dec.feed(true, t0 + 100);
    CHECK(ev == InputEvent::NONE);  // still holding, nothing yet
    sim.pollCycle(t0 + 100, ev);
    CHECK(sim.screen == os::NavScreen::HOME);
    ev = dec.feed(true, t0 + os::TOUCH_HOLD_MS);
    CHECK(ev == InputEvent::HOLD);  // the deliberate threshold, 600 ms
    sim.pollCycle(t0 + os::TOUCH_HOLD_MS, ev);
    CHECK(sim.screen == os::NavScreen::MENU);  // Function/Menu open
    CHECK(sim.menu.index() == 0);
  }

  // =========================================================
  // §5 (required 5). Function/Menu -> Back -> Face screen.
  // The universal back gesture: menu (pattern mode) release >=
  // TOUCH_MENU_BACK_MS returns to the face.
  // =========================================================
  {
    StartupNavSim sim;
    // Open the menu with a deliberate hold (as §4), then back out.
    hal::TouchDecoder dec;  // classic on HOME
    const uint32_t t0 = sim.bootDoneAtMs + os::GYRO_BOOT_COOLDOWN_MS + 50;
    sim.pollCycle(t0, dec.feed(true, t0));
    sim.pollCycle(t0 + os::TOUCH_HOLD_MS,
                  dec.feed(true, t0 + os::TOUCH_HOLD_MS));
    CHECK(sim.screen == os::NavScreen::MENU);
    // MENU runs the release-classified language (pattern mode).
    dec.setPatternMode(true);
    const uint32_t t1 = t0 + os::TOUCH_HOLD_MS + 200;
    sim.pollCycle(t1, dec.feed(true, t1));
    // Release edge 1 enters RELEASE_PENDING (debounced); the gesture
    // classifies on the confirmed low level one DEBOUNCE_MS later.
    const uint32_t tRel = t1 + os::TOUCH_MENU_BACK_MS + 50;
    (void)dec.feed(false, tRel);
    InputEvent ev = dec.feed(false, tRel + hal::TouchDecoder::DEBOUNCE_MS);
    CHECK(ev == InputEvent::LONG_HOLD);
    CHECK(dec.lastGestureMs() >= os::TOUCH_MENU_BACK_MS);
    sim.pollCycle(tRel + hal::TouchDecoder::DEBOUNCE_MS, ev,
                  dec.lastGestureMs());
    CHECK(sim.screen == os::NavScreen::HOME);  // back on the face
  }

  // =========================================================
  // §6 (required 6). Gyroscope movement during startup -> no
  // accidental menu opening.
  // =========================================================
  {
    // 6a: the robot is HANDLED through the whole window (moved,
    // carried): the motion gate suppresses every frame — zero engine
    // events, zero navigation.
    StartupNavSim sim;
    sim.feedFrame(frameAt(30.0f, 8000));  // ~61 deg/s: in motion
    for (int i = 0; i < 100; ++i) {
      sim.pollCycle(sim.bootDoneAtMs + (uint32_t)i * kStep);
    }
    CHECK(sim.screen == os::NavScreen::HOME);
    CHECK(sim.rawGyroEvents == 0);

    // 6b: the hand-off ends INSIDE the window — the robot is put
    // down tilted (30°) and still at t=+900 ms. The engine fires
    // ~20 ms later (inside the window), the gate consumes it.
    StartupNavSim sim2;
    sim2.feedFrame(frameAt(30.0f, 8000));
    for (int i = 0; i < 90; ++i) {  // +0..890 ms: carried
      sim2.pollCycle(sim2.bootDoneAtMs + (uint32_t)i * kStep);
    }
    sim2.feedFrame(frameAt(30.0f));  // released: tilted, calm
    for (int i = 0; i < 30; ++i) {   // +900..1190 ms: window ends at
      sim2.pollCycle(sim2.bootDoneAtMs + 900 + (uint32_t)i * kStep);
    }                                // +1000 — the fire is inside it
    CHECK(sim2.rawGyroEvents >= 1);
    CHECK(sim2.swallowedGyroEvents >= 1);
    CHECK(sim2.screen == os::NavScreen::HOME);

    // 6c: the tilt then persists past the window: the engine is
    // latched (the gesture was spent on the swallowed event), so no
    // late navigation happens either — the face stays until the
    // device is deliberately straightened.
    sim2.feedFrame(frameAt(30.0f));
    for (int i = 0; i < 200; ++i) {  // +1200..3190 ms: well past it
      sim2.pollCycle(sim2.bootDoneAtMs + 1200 + (uint32_t)i * kStep);
    }
    CHECK(sim2.screen == os::NavScreen::HOME);
    CHECK(sim2.rawGyroEvents == 1);  // the spent initialization tilt
  }

  // =========================================================
  // §7 (required 7). Normal gyro navigation after startup still
  // works — the DESIGNED 0.7.0 behavior is preserved after the
  // window: HOME tilt opens the menu, MENU tilt steps rows, the
  // hub list tilts step the selection.
  // =========================================================
  {
    StartupNavSim sim;
    // Upright on the desk through the whole window: nothing fires.
    sim.runIdle(sim.bootDoneAtMs, 150);
    CHECK(sim.screen == os::NavScreen::HOME);
    CHECK(sim.rawGyroEvents == 0);
    // A DELIBERATE tilt after the window (t=+1700 ms): the engine
    // fires DOWN, the gate is transparent, the menu opens — the
    // exact designed HOME tilt behavior.
    sim.feedFrame(frameAt(30.0f));
    for (int i = 0; i < 10; ++i) {
      sim.pollCycle(sim.bootDoneAtMs + 1700 + (uint32_t)i * kStep);
    }
    CHECK(sim.screen == os::NavScreen::MENU);
    // MENU tilt rows: DOWN = next, UP = previous (with wrap). The
    // engine is latched from the opening gesture — it re-arms only
    // after real neutral frames RUN through polling cycles (the
    // 12° release hysteresis), then a fresh tilt gesture fires.
    sim.feedFrame(frameAt(0.0f));
    for (int i = 0; i < 20; ++i) {  // neutral: unlatch, no events
      sim.pollCycle(sim.bootDoneAtMs + 2000 + (uint32_t)i * kStep);
    }
    const uint8_t idx0 = sim.menu.index();
    sim.feedFrame(frameAt(30.0f));  // fresh deliberate DOWN gesture
    for (int i = 0; i < 10; ++i) {
      sim.pollCycle(sim.bootDoneAtMs + 2200 + (uint32_t)i * kStep);
    }
    CHECK(sim.menu.index() == (uint8_t)((idx0 + 1) % sim.menu.count()));
    // Launch the highlighted row with a MEDIUM_HOLD (pattern mode
    // release 600..1199 ms) and tilt-step the hub selection.
    hal::TouchDecoder dec;
    dec.setPatternMode(true);
    const uint32_t tSel = sim.bootDoneAtMs + 3000;
    sim.pollCycle(tSel, dec.feed(true, tSel));
    (void)dec.feed(false, tSel + 800);  // release pending (debounce)
    InputEvent ev =
        dec.feed(false, tSel + 800 + hal::TouchDecoder::DEBOUNCE_MS);
    CHECK(ev == InputEvent::MEDIUM_HOLD);
    sim.pollCycle(tSel + 800 + hal::TouchDecoder::DEBOUNCE_MS, ev,
                  dec.lastGestureMs());
    CHECK(sim.screen == os::NavScreen::APP);
    CHECK(sim.hub.inSelect());
    CHECK(sim.hub.acceptsGyroNav());
    const uint8_t sel0 = sim.hub.selectedGame();
    // Re-arm through neutral, then a deliberate UP tilt steps the
    // hub selection back one row (wraps).
    sim.feedFrame(frameAt(0.0f));
    for (int i = 0; i < 20; ++i) {
      sim.pollCycle(sim.bootDoneAtMs + 3200 + (uint32_t)i * kStep);
    }
    sim.feedFrame(frameAt(-30.0f));  // fresh deliberate UP gesture
    for (int i = 0; i < 10; ++i) {
      sim.pollCycle(sim.bootDoneAtMs + 3400 + (uint32_t)i * kStep);
    }
    CHECK(sim.hub.selectedGame() ==
          (uint8_t)((sel0 + os::GamesHubApp::GAME_COUNT - 1) %
                    os::GamesHubApp::GAME_COUNT));
  }

  // =========================================================
  // §8. Touch-noise-at-boot structural regression.
  // The touch decoder only samples from the first main-loop poll
  // (boot screen dwell + gyro calibration are long over by then), so
  // TTP223 power-up noise that ends before polling CANNOT reach the
  // decoder at all; a contact that persists into polling IS the
  // deliberate gesture (threshold unchanged); a sub-threshold glitch
  // classifies as TAP — a reaction, never navigation.
  // =========================================================
  {
    // 8a: noise asserted during boot only, released before the first
    // poll: the decoder (reset at begin()) sees only low levels.
    StartupNavSim sim;
    hal::TouchDecoder dec;
    const uint32_t firstPoll = sim.bootDoneAtMs;
    CHECK(dec.feed(false, firstPoll) == InputEvent::NONE);
    CHECK(dec.feed(false, firstPoll + 100) == InputEvent::NONE);
    sim.pollCycle(firstPoll);
    sim.pollCycle(firstPoll + 100);
    CHECK(sim.screen == os::NavScreen::HOME);
    CHECK(sim.menu.index() == 0);

    // 8b: a contact that persists into polling is the deliberate
    // long press: nothing navigates BEFORE the 600 ms threshold, and
    // the menu opens exactly at it (contract unchanged).
    hal::TouchDecoder dec2;
    const uint32_t t0 = firstPoll + 300;
    InputEvent ev = dec2.feed(true, t0);
    CHECK(ev == InputEvent::PRESS);
    sim.pollCycle(t0, ev);
    CHECK(sim.screen == os::NavScreen::HOME);
    ev = dec2.feed(true, t0 + os::TOUCH_HOLD_MS - 1);
    CHECK(ev == InputEvent::NONE);
    sim.pollCycle(t0 + os::TOUCH_HOLD_MS - 1, ev);
    CHECK(sim.screen == os::NavScreen::HOME);  // not yet
    ev = dec2.feed(true, t0 + os::TOUCH_HOLD_MS);
    CHECK(ev == InputEvent::HOLD);
    sim.pollCycle(t0 + os::TOUCH_HOLD_MS, ev);
    CHECK(sim.screen == os::NavScreen::MENU);  // deliberate, exactly at
    // the threshold — the existing long-press semantics, preserved.

    // 8c: a sub-threshold startup glitch (250 ms) is a TAP — the
    // reaction fallback, never navigation.
    StartupNavSim sim2;
    hal::TouchDecoder dec3;
    const uint32_t g0 = sim2.bootDoneAtMs + 100;
    CHECK(dec3.feed(true, g0) == InputEvent::PRESS);
    sim2.pollCycle(g0, InputEvent::PRESS);
    CHECK(dec3.feed(false, g0 + 250) == InputEvent::NONE);  // debounce
    const InputEvent tap = dec3.feed(false, g0 + 280);
    CHECK(tap == InputEvent::TAP);
    sim2.pollCycle(g0 + 280, tap, dec3.lastGestureMs());
    CHECK(sim2.screen == os::NavScreen::HOME);
    CHECK(sim2.menu.index() == 0);
  }

  // =========================================================
  // §9. Wake during the startup window: the wake keeps its own
  // precedence (enterHome + wake clock) and the boot window keeps
  // swallowing — the two windows compose, neither breaks the other.
  // =========================================================
  {
    StartupNavSim sim;
    sim.runIdle(sim.bootDoneAtMs, 20);
    // Sleep + wake 300 ms after boot (still inside the boot window).
    // The wake tilt needs a few frames for the EMA to reach the
    // trigger — the wake poll + cooldown swallow whatever fires.
    sim.wakeThisCycle();
    sim.feedFrame(frameAt(30.0f));
    for (int i = 0; i < 6; ++i) {
      sim.pollCycle(sim.bootDoneAtMs + 300 + (uint32_t)i * kStep);
    }
    CHECK(sim.screen == os::NavScreen::HOME);  // wake enters the face
    CHECK(sim.rawGyroEvents >= 1);
    CHECK(sim.swallowedGyroEvents >= 1);  // wake window spent it
    CHECK(sim.gyroHasWake);
    // Both windows now run concurrently; tilts stay consumed.
    sim.feedFrame(frameAt(0.0f));  // neutral: re-arm (no event)
    for (int i = 0; i < 20; ++i) {
      sim.pollCycle(sim.bootDoneAtMs + 320 + (uint32_t)i * kStep);
    }
    sim.feedFrame(frameAt(30.0f));  // still inside the boot window
    for (int i = 0; i < 20; ++i) {
      sim.pollCycle(sim.bootDoneAtMs + 600 + (uint32_t)i * kStep);
    }
    CHECK(sim.screen == os::NavScreen::HOME);
    // After BOTH windows expire, deliberate navigation works again.
    sim.feedFrame(frameAt(0.0f));
    for (int i = 0; i < 40; ++i) {  // past wake cooldown + boot window
      sim.pollCycle(sim.bootDoneAtMs + 1100 + (uint32_t)i * kStep);
    }
    sim.feedFrame(frameAt(30.0f));  // deliberate tilt
    for (int i = 0; i < 10; ++i) {
      sim.pollCycle(sim.bootDoneAtMs + 1800 + (uint32_t)i * kStep);
    }
    CHECK(sim.screen == os::NavScreen::MENU);
  }
}
