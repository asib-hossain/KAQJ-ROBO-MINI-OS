// ============================================================
// test_shell_nav.cpp — 0.6.5 navigation regression suite
//
// Owner report (0.6.5): "When I try to enter Clock, Game, Settings
// or another app, the device opens the Home Face instead. Apps are
// therefore inaccessible." Root cause: the 0.6.4 menu gesture
// adjustment classified every menu release >= 1200 ms as LONG_HOLD
// and hard-wired it to enterHome(), while select was narrowed to
// the release window [600, 1200) ms. The natural "hold ~1-2 s and
// release" select (trained by every earlier release, because select
// used to fire at the 600 ms notch while the finger was still down)
// landed in the >= 1200 ms band and went to the Home Face.
//
// The 0.6.4 delivery had NO tests at this layer: main.cpp's routing
// was never host-compiled, and the decoder/menu tests only covered
// the pieces in isolation. This suite closes that gap:
//   - the routing decisions themselves (os_core/shell_nav, the exact
//     functions the firmware shell executes);
//   - FULL gesture flows through the real TouchDecoder + GestureGate
//     + shell_nav decisions, replicating the main-loop input path
//     (pattern-mode switch, gate arm/swallow, decision execution) —
//     including the exact owner regression flow;
//   - the app registry contract (slot identities after the FacesApp
//     removal; menu rows -> slots -> live registered apps).
//
// Required verifications (0.6.5 task):
//  1. Clock launches from the menu.
//  2. Game (games hub) launches from the menu.
//  3. Settings launches from the menu.
//  4. Every other registered app launches correctly.
//  5. LONG_HOLD in the Main Menu returns to Home Face.
//  6. LONG_HOLD inside each app does not accidentally open Home Face.
//  7. App exit returns to the correct previous screen (menu).
//  8. Removing FacesApp does not shift or corrupt any remaining app
//     registry IDs.
// ============================================================
#include <stdint.h>

#include "apps/app_registry.h"
#include "hal/input_hal.h"
#include "hal/touch_decoder.h"
#include "os_core/gesture_gate.h"
#include "os_core/menu_model.h"
#include "os_core/os_constants.h"
#include "os_core/shell_nav.h"

#include "test_main.h"

using hal::InputEvent;
using hal::TouchDecoder;

namespace {

// ------------------------------------------------------------
// NavSim — the shell input path, end to end, without hardware.
// Same order and semantics as main.cpp loop() + handleInput():
//   pattern-mode switch (APP/MENU) -> decoder feed -> GestureGate ->
//   screen decision (pure shell_nav) -> executor effects.
// Navigation state: screen, menu index, active app. Reaction side
// effects (face) and app internals are not modeled — the tests focus
// on WHERE each gesture routes.
// ------------------------------------------------------------
struct NavSim {
  TouchDecoder dec;
  os::GestureGate gate;
  os::NavScreen screen{os::NavScreen::HOME};
  os::MenuModel menu;
  uint8_t activeApp{200};           // "no app"
  int launches[8]{0, 0, 0, 0, 0, 0, 0, 0};
  int faceReturns{0};
  int reactions{0};                 // home mood reactions (PRESS/TAP)

  // Executor effects (same statements main.cpp runs).
  void launch(uint8_t slot) {
    if (slot >= os::appCount()) return;  // invalid slot never launches
    activeApp = slot;
    screen = os::NavScreen::APP;
    launches[slot]++;
  }
  void goFace() {
    screen = os::NavScreen::HOME;
    faceReturns++;
  }

  // One poll of the shell input path.
  void poll(bool level, uint32_t now) {
    const os::NavScreen prevScreen = screen;
    // main.cpp loop(): pattern mode on APP and MENU screens.
    dec.setPatternMode(screen != os::NavScreen::HOME);
    const InputEvent ev = dec.feed(level, now);
    // handleInput(): gate first, then the screen's decision.
    if (gate.blocked(dec.pressed(), ev != InputEvent::NONE)) return;
    switch (screen) {
      case os::NavScreen::HOME:
        switch (os::decideHomeAction(ev, false, InputEvent::NONE)) {
          case os::NavAction::HOME_REACT_PRESS:
          case os::NavAction::HOME_REACT_TAP:
            reactions++;  // face reaction: no navigation
            break;
          case os::NavAction::OPEN_MENU:
            menu.reset();
            screen = os::NavScreen::MENU;
            break;
          default:
            break;
        }
        break;
      case os::NavScreen::MENU: {
        const os::NavAction a =
            os::decideMenuAction(ev, dec.lastGestureMs());
        if (a == os::NavAction::MENU_NEXT) {
          menu.next();
        } else if (a == os::NavAction::MENU_SELECT) {
          launch(os::menuAppSlot(menu.current()));
        } else if (a == os::NavAction::MENU_BACK_FACE) {
          goFace();
        }
        break;
      }
      case os::NavScreen::APP: {
        // Executor detail: only the games hub consumes all gestures.
        const bool consumesAll = (activeApp == 4);
        if (os::decideAppAction(ev, consumesAll) ==
            os::NavAction::APP_TO_MENU) {
          screen = os::NavScreen::MENU;  // back to the previous screen
        }
        // app->update() + exitRequested() are app-internal and covered
        // by the app-level suites (e.g. the hub exit in
        // test_games_hub.cpp); the navigation path under test here is
        // the shell-level LONG_HOLD exit above.
        break;
      }
    }
    // main.cpp loop(): arm only on MID-PRESS transitions.
    if (screen != prevScreen && dec.pressed()) gate.arm();
  }

  // Gesture helpers (physical contact timelines). The firmware loop
  // polls the touch pin every few milliseconds; the decoder's classic
  // HOLD fires only if a poll lands at/past the 600 ms boundary WHILE
  // the contact is down, so the helpers sample the whole hold (33 ms
  // steps — the frame cadence) instead of touching only the edges.
  void pressFor(uint32_t t, uint32_t duration) {
    poll(true, t);
    for (uint32_t s = t + 33; s < t + duration; s += 33) poll(true, s);
    poll(false, t + duration);
    poll(false, t + duration + 31);  // release confirmed after debounce
  }
  void tap(uint32_t t) { pressFor(t, 300); }  // quick press < 600 ms
  void holdFor(uint32_t t, uint32_t duration) { pressFor(t, duration); }
};

// ------------------------------------------------------------
// 1. HOME screen decisions (classic contract, unchanged).
// ------------------------------------------------------------
void test_home_decisions() {
  CHECK(os::decideHomeAction(InputEvent::PRESS, false, InputEvent::NONE) ==
        os::NavAction::HOME_REACT_PRESS);
  CHECK(os::decideHomeAction(InputEvent::TAP, false, InputEvent::NONE) ==
        os::NavAction::HOME_REACT_TAP);
  CHECK(os::decideHomeAction(InputEvent::HOLD, false, InputEvent::NONE) ==
        os::NavAction::OPEN_MENU);
  CHECK(os::decideHomeAction(InputEvent::NONE, false, InputEvent::NONE) ==
        os::NavAction::NONE);
  // Gyro opens the menu only when the gyro is ready.
  CHECK(os::decideHomeAction(InputEvent::NONE, true, InputEvent::UP) ==
        os::NavAction::OPEN_MENU);
  CHECK(os::decideHomeAction(InputEvent::NONE, true, InputEvent::DOWN) ==
        os::NavAction::OPEN_MENU);
  CHECK(os::decideHomeAction(InputEvent::NONE, true, InputEvent::NONE) ==
        os::NavAction::NONE);
  CHECK(os::decideHomeAction(InputEvent::NONE, false, InputEvent::UP) ==
        os::NavAction::NONE);
}

// ------------------------------------------------------------
// 2. MENU screen decisions — the 0.6.5 regression fix.
//    select = release [600, TOUCH_MENU_BACK_MS);
//    back to face = release >= TOUCH_MENU_BACK_MS.
// ------------------------------------------------------------
void test_menu_decisions_select_window() {
  // TAP advances; every release in [600, 2000) selects (MEDIUM_HOLD
  // and the over-held LONG_HOLD band alike); >= 2000 goes to the face.
  CHECK(os::decideMenuAction(InputEvent::TAP, 0) ==
        os::NavAction::MENU_NEXT);
  CHECK(os::decideMenuAction(InputEvent::MEDIUM_HOLD, 600) ==
        os::NavAction::MENU_SELECT);
  CHECK(os::decideMenuAction(InputEvent::MEDIUM_HOLD, 1199) ==
        os::NavAction::MENU_SELECT);
  // The 0.6.4 REGRESSION BAND (1200..1999): now a select, NOT the face.
  CHECK(os::decideMenuAction(InputEvent::LONG_HOLD, 1200) ==
        os::NavAction::MENU_SELECT);
  CHECK(os::decideMenuAction(InputEvent::LONG_HOLD, 1500) ==
        os::NavAction::MENU_SELECT);
  CHECK(os::decideMenuAction(InputEvent::LONG_HOLD, 1999) ==
        os::NavAction::MENU_SELECT);
  // The deliberate back gesture: >= TOUCH_MENU_BACK_MS.
  CHECK(os::decideMenuAction(InputEvent::LONG_HOLD,
                             os::TOUCH_MENU_BACK_MS) ==
        os::NavAction::MENU_BACK_FACE);
  CHECK(os::decideMenuAction(InputEvent::LONG_HOLD, 2400) ==
        os::NavAction::MENU_BACK_FACE);
  // Threshold sanity: the boundary really is 2000 ms.
  CHECK(os::TOUCH_MENU_BACK_MS == 2000);
  // Non-gesture events decide nothing (gyro navigation is the
  // executor's branch, as in 0.6.4).
  CHECK(os::decideMenuAction(InputEvent::NONE, 0) == os::NavAction::NONE);
  CHECK(os::decideMenuAction(InputEvent::PRESS, 0) ==
        os::NavAction::NONE);
  CHECK(os::decideMenuAction(InputEvent::HOLD, 900) ==
        os::NavAction::NONE);
  CHECK(os::decideMenuAction(InputEvent::UP, 0) == os::NavAction::NONE);
  CHECK(os::decideMenuAction(InputEvent::DOWN, 0) == os::NavAction::NONE);
}

// ------------------------------------------------------------
// 3. APP screen decisions — LONG_HOLD exits to the MENU, never to
//    the face; everything else stays inside the app.
// ------------------------------------------------------------
void test_app_decisions() {
  // Every event, both consumesAll values: LONG_HOLD pre-empted only
  // for apps that do NOT consume the whole language.
  const InputEvent events[] = {
      InputEvent::NONE,   InputEvent::TAP, InputEvent::HOLD,
      InputEvent::MEDIUM_HOLD, InputEvent::LONG_HOLD,
      InputEvent::PRESS,  InputEvent::UP,  InputEvent::DOWN};
  for (const InputEvent ev : events) {
    CHECK(os::decideAppAction(ev, false) ==
          (ev == InputEvent::LONG_HOLD ? os::NavAction::APP_TO_MENU
                                       : os::NavAction::APP_EVENT));
    CHECK(os::decideAppAction(ev, true) == os::NavAction::APP_EVENT);
    // Requirement 6: no app gesture can ever route to the face — the
    // APP decision layer has no MENU_BACK_FACE / OPEN_MENU output.
    CHECK(os::decideAppAction(ev, false) != os::NavAction::MENU_BACK_FACE);
    CHECK(os::decideAppAction(ev, true) != os::NavAction::MENU_BACK_FACE);
  }
  // The menu decision layer conversely never emits app actions.
  CHECK(os::decideMenuAction(InputEvent::LONG_HOLD, 3000) !=
        os::NavAction::APP_EVENT);
  CHECK(os::decideMenuAction(InputEvent::MEDIUM_HOLD, 800) !=
        os::NavAction::APP_TO_MENU);
}

// ------------------------------------------------------------
// 4. Menu row -> registry slot mapping.
// ------------------------------------------------------------
void test_menu_app_slots() {
  CHECK(os::menuAppSlot(os::MenuItem::CLOCK) == 0);
  CHECK(os::menuAppSlot(os::MenuItem::GAMES) == 4);      // games hub
  CHECK(os::menuAppSlot(os::MenuItem::TIMER) == 5);
  CHECK(os::menuAppSlot(os::MenuItem::SOUND_TEST) == 3);
  CHECK(os::menuAppSlot(os::MenuItem::SETTINGS) == 2);
  CHECK(os::menuAppSlot(os::MenuItem::WEBSITE) == 6);
  CHECK(os::menuAppSlot(os::MenuItem::COUNT) == os::appCount());
}

// ------------------------------------------------------------
// 5. Registry contract after the FacesApp removal (requirement 8):
//    appCount 7, slot 7 gone, no slot shifted, all apps alive and
//    distinct, gesture-consumption flags correct.
// ------------------------------------------------------------
void test_registry_contract() {
  CHECK(os::appCount() == 7);
  os::App* slots[8] = {};
  for (uint8_t i = 0; i < 7; i++) {
    slots[i] = os::appByIndex(i);
    CHECK(slots[i] != nullptr);
  }
  // All seven apps are distinct instances (no slot aliasing).
  for (uint8_t i = 0; i < 7; i++) {
    for (uint8_t j = (uint8_t)(i + 1); j < 7; j++) {
      CHECK(slots[i] != slots[j]);
    }
  }
  // The removed FacesApp slot (7) — and every unknown slot — routes
  // nowhere; the registry must not wrap or alias.
  for (uint8_t i = 7; i < 250; i++) {
    CHECK(os::appByIndex(i) == nullptr);
  }
  // Slot identities (stable since 0.4.x): the FacesApp removal must
  // not have shifted any remaining app.
  CHECK(strcmp(slots[0]->id(), "clock") == 0);
  CHECK(strcmp(slots[1]->id(), "game") == 0);       // legacy, menu-free
  CHECK(strcmp(slots[2]->id(), "settings") == 0);
  CHECK(strcmp(slots[3]->id(), "sound-test") == 0);
  CHECK(strcmp(slots[4]->id(), "games") == 0);      // games hub
  CHECK(strcmp(slots[5]->id(), "timer") == 0);
  CHECK(strcmp(slots[6]->id(), "website") == 0);
  // Gesture consumption: only the hub consumes the whole language.
  CHECK(slots[4]->consumesAllGestures() == true);
  for (uint8_t i = 0; i < 7; i++) {
    if (i == 4) continue;
    CHECK(slots[i]->consumesAllGestures() == false);
  }
}

// ------------------------------------------------------------
// 6. Requirements 1-4: EVERY menu row launches its registered app
//    through the real gesture flow (navigate with TAPs, select with
//    MEDIUM_HOLD).
// ------------------------------------------------------------
void test_all_menu_rows_launch() {
  const os::MenuItem rows[] = {
      os::MenuItem::CLOCK,   os::MenuItem::GAMES,     os::MenuItem::TIMER,
      os::MenuItem::SOUND_TEST, os::MenuItem::SETTINGS,
      os::MenuItem::WEBSITE};
  for (const os::MenuItem row : rows) {
    NavSim sim;
    // Open the menu (HOME HOLD 600 ms, finger still down).
    sim.holdFor(0, 700);
    CHECK(sim.screen == os::NavScreen::MENU);
    CHECK(sim.menu.current() == os::MenuItem::CLOCK);  // reset on open
    // Navigate to the row with TAPs.
    const uint8_t target = (uint8_t)row;
    for (uint8_t k = 0; k < target; k++) sim.tap(5000 + 500 * k);
    CHECK(sim.menu.current() == row);
    // Select with the documented gesture (~0.8 s press, release).
    sim.holdFor(20000, 800);
    CHECK(sim.launches[os::menuAppSlot(row)] == 1);
    CHECK(sim.activeApp == os::menuAppSlot(row));
    CHECK(sim.screen == os::NavScreen::APP);
    CHECK(sim.faceReturns == 0);  // never the face
  }
}

// ------------------------------------------------------------
// 7. THE OWNER'S REGRESSION FLOW (0.6.4 -> 0.6.5): open the menu
//    with a long hold, then select an app by holding ~1.5 s and
//    releasing. In 0.6.4 the select press classified as LONG_HOLD
//    and returned to the Home Face (apps unreachable). In 0.6.5 it
//    launches the app.
// ------------------------------------------------------------
void test_regression_flow_overheld_select() {
  // Flow: HOME -> (hold 1.4 s: menu opens at 600 ms, release at
  // 1400 ms is the entering press's swallowed LONG_HOLD) -> Clock
  // select with a 1500 ms hold-and-release.
  NavSim sim;
  sim.holdFor(0, 1400);
  CHECK(sim.screen == os::NavScreen::MENU);   // menu opened at 600 ms
  CHECK(sim.faceReturns == 0);                // opening press consumed
  CHECK(sim.launches[0] == 0);
  // The owner's natural select gesture: press ~1.5 s, release.
  sim.holdFor(2000, 1500);
  CHECK(sim.screen == os::NavScreen::APP);
  CHECK(sim.activeApp == 0);                  // Clock (menu row 0)
  CHECK(sim.launches[0] == 1);
  CHECK(sim.faceReturns == 0);                // NOT the home face

  // Same flow, deeper hold (1.9 s) — still a select.
  NavSim sim2;
  sim2.holdFor(0, 1400);
  CHECK(sim2.screen == os::NavScreen::MENU);
  sim2.holdFor(2000, 1900);
  CHECK(sim2.screen == os::NavScreen::APP);
  CHECK(sim2.launches[0] == 1);
  CHECK(sim2.faceReturns == 0);

  // The documented short select still works after the same opening.
  NavSim sim3;
  sim3.holdFor(0, 1400);
  sim3.holdFor(2000, 800);
  CHECK(sim3.screen == os::NavScreen::APP);
  CHECK(sim3.launches[0] == 1);
  CHECK(sim3.faceReturns == 0);
}

// ------------------------------------------------------------
// 8. Requirement 5: the DELIBERATE menu back gesture (>= 2000 ms)
//    returns to the Home Face — and only that gesture does.
// ------------------------------------------------------------
void test_menu_back_to_face() {
  NavSim sim;
  sim.holdFor(0, 1400);
  CHECK(sim.screen == os::NavScreen::MENU);
  sim.holdFor(2000, 2400);
  CHECK(sim.screen == os::NavScreen::HOME);
  CHECK(sim.faceReturns == 1);
  CHECK(sim.launches[0] == 0);  // nothing launched

  // Back gesture from a deeper menu position (navigated rows reset on
  // re-entry — the face return is the only effect).
  NavSim sim2;
  sim2.holdFor(0, 700);            // open menu
  sim2.tap(1000);                  // row 1
  sim2.tap(2000);                  // row 2
  CHECK(sim2.menu.current() == os::MenuItem::TIMER);
  sim2.holdFor(3000, 3000);        // deliberate back
  CHECK(sim2.screen == os::NavScreen::HOME);
  CHECK(sim2.faceReturns == 1);

  // The menu-opening press release (even a LONG one) never returns to
  // the face by itself — the gate consumes it (one gesture, one
  // action); the menu stays open.
  NavSim sim3;
  sim3.holdFor(0, 2600);           // menu opens at 600, release at 2600
  CHECK(sim3.screen == os::NavScreen::MENU);
  CHECK(sim3.faceReturns == 0);
}

// ------------------------------------------------------------
// 9. Requirement 6 + 7: LONG_HOLD inside each registered app goes
//    back to the MENU (never the face); a second back gesture from
//    the menu then reaches the face; the menu keeps its position
//    semantics (reset on open).
// ------------------------------------------------------------
void test_app_exit_returns_to_menu() {
  for (uint8_t slot = 0; slot < os::appCount(); slot++) {
    if (slot == 1) continue;  // legacy game is menu-free (hub embeds it)
    NavSim sim;
    // Reach the app via the menu (rows 0..5 map to slots 0,4,5,3,2,6).
    sim.holdFor(0, 700);
    uint8_t row = 0;
    for (uint8_t i = 0; i < os::appCount(); i++) {
      if (os::menuAppSlot((os::MenuItem)i) == slot) {
        row = i;
        break;
      }
    }
    for (uint8_t k = 0; k < row; k++) sim.tap(5000 + 500 * k);
    sim.holdFor(20000, 800);
    CHECK(sim.screen == os::NavScreen::APP);
    CHECK(sim.activeApp == slot);
    // LONG_HOLD inside the app: back to the menu for regular apps.
    sim.holdFor(30000, 1300);
    if (slot == 4) {
      // The hub consumes the whole gesture language: its own input
      // layer handles LONG_HOLD (exitRequested -> menu at the app
      // layer, covered by test_games_hub.cpp). The shell must NOT
      // have pre-empted it.
      CHECK(sim.screen == os::NavScreen::APP);
    } else {
      CHECK(sim.screen == os::NavScreen::MENU);   // correct previous screen
      CHECK(sim.faceReturns == 0);                // never the face
    }
  }

  // Full ladder: APP -> MENU -> FACE (increasing hold depths).
  NavSim sim;
  sim.holdFor(0, 700);        // open menu
  sim.holdFor(1000, 800);     // select Clock
  CHECK(sim.screen == os::NavScreen::APP);
  sim.holdFor(2000, 1300);    // exit app (>= 1200)
  CHECK(sim.screen == os::NavScreen::MENU);
  sim.holdFor(3000, 2400);    // exit menu (>= 2000)
  CHECK(sim.screen == os::NavScreen::HOME);
  CHECK(sim.faceReturns == 1);
}

// ------------------------------------------------------------
// 10. One gesture, one action: the gate swallows exactly one event
//     after a mid-press transition, and never blocks a fresh press.
// ------------------------------------------------------------
void test_one_gesture_one_action() {
  // The menu-opening press's release (MEDIUM_HOLD classification) is
  // swallowed: the menu must NOT instantly select row 0.
  NavSim sim;
  sim.holdFor(0, 900);  // menu opens at 600 ms; release at 900 ms
  CHECK(sim.screen == os::NavScreen::MENU);
  CHECK(sim.launches[0] == 0);
  CHECK(sim.faceReturns == 0);
  // The very next press is fully live (gate disarmed): a TAP navigates.
  sim.tap(2000);
  CHECK(sim.menu.current() == os::MenuItem::GAMES);

  // A transition caused by a RELEASE-classified event (menu select)
  // never arms the gate: the next press acts immediately.
  NavSim sim2;
  sim2.holdFor(0, 700);       // open menu
  sim2.holdFor(1000, 800);    // select Clock (release-classified)
  CHECK(sim2.screen == os::NavScreen::APP);
  sim2.holdFor(2000, 1300);   // LONG_HOLD exits to the menu
  CHECK(sim2.screen == os::NavScreen::MENU);
  CHECK(sim2.launches[0] == 1);
  CHECK(sim2.faceReturns == 0);
  // Exiting an app must not consume the next gesture: the face-return
  // hold works right away.
  sim2.holdFor(3000, 2400);
  CHECK(sim2.screen == os::NavScreen::HOME);

  // Gate unit semantics: one swallow per arm; rearm on idle.
  os::GestureGate g;
  g.arm();
  CHECK(g.blocked(true, true) == true);    // swallow the release
  CHECK(g.armed() == false);               // exactly once
  CHECK(g.blocked(true, true) == false);   // fresh events pass
  g.arm();
  CHECK(g.blocked(false, false) == false); // press ended without event
  CHECK(g.armed() == false);               // gate reopens on idle
}

// ------------------------------------------------------------
// 11. Decoder-level proof of the fix band: a pattern-mode press
//     classified LONG_HOLD carries its exact duration in
//     lastGestureMs() — the value the menu decision consumes.
// ------------------------------------------------------------
void test_decoder_gesture_durations() {
  TouchDecoder d;
  d.setPatternMode(true);
  CHECK(d.feed(true, 0) == InputEvent::PRESS);
  CHECK(d.feed(false, 1500) == InputEvent::NONE);
  CHECK(d.feed(false, 1531) == InputEvent::LONG_HOLD);
  CHECK(d.lastGestureMs() == 1500);  // < 2000: menu treats as select
  CHECK(d.feed(true, 2000) == InputEvent::PRESS);
  CHECK(d.feed(false, 4500) == InputEvent::NONE);
  CHECK(d.feed(false, 4531) == InputEvent::LONG_HOLD);
  CHECK(d.lastGestureMs() == 2500);  // >= 2000: menu treats as back
}

// ------------------------------------------------------------
// 12. 0.7.0 gyro integration: the tilt sensor is a SECOND input
//     source behind the same shell_nav decisions. On the home face
//     any gyro event opens the menu (only when the sensor reports
//     ready); an absent/failed sensor must leave every touch path
//     untouched. Menu-screen tilt steps (prev/next) are routed in
//     main.cpp; the FSM side producing UP/DOWN is proven in
//     test_gyro.cpp.
// ------------------------------------------------------------
void test_gyro_nav_integration() {
  using hal::InputEvent;

  // gyro ready: tilt events open the menu from the home face
  CHECK(os::decideHomeAction(InputEvent::NONE, true, InputEvent::UP) ==
        os::NavAction::OPEN_MENU);
  CHECK(os::decideHomeAction(InputEvent::NONE, true, InputEvent::DOWN) ==
        os::NavAction::OPEN_MENU);

  // gyro ready but idle: no event, no action
  CHECK(os::decideHomeAction(InputEvent::NONE, true, InputEvent::NONE) ==
        os::NavAction::NONE);

  // SENSOR UNAVAILABLE (profile disabled / NACK / auto-disabled):
  // gyroReady=false must swallow gyro events — touch-only behavior
  CHECK(os::decideHomeAction(InputEvent::NONE, false, InputEvent::UP) ==
        os::NavAction::NONE);
  CHECK(os::decideHomeAction(InputEvent::NONE, false, InputEvent::DOWN) ==
        os::NavAction::NONE);

  // touch contract unchanged whether or not a gyro is present
  CHECK(os::decideHomeAction(InputEvent::PRESS, true, InputEvent::NONE) ==
        os::NavAction::HOME_REACT_PRESS);
  CHECK(os::decideHomeAction(InputEvent::TAP, true, InputEvent::NONE) ==
        os::NavAction::HOME_REACT_TAP);
  CHECK(os::decideHomeAction(InputEvent::HOLD, true, InputEvent::NONE) ==
        os::NavAction::OPEN_MENU);
  CHECK(os::decideHomeAction(InputEvent::PRESS, false, InputEvent::NONE) ==
        os::NavAction::HOME_REACT_PRESS);
  CHECK(os::decideHomeAction(InputEvent::HOLD, false, InputEvent::NONE) ==
        os::NavAction::OPEN_MENU);

  // touch wins over gyro when both fire in the same loop pass
  CHECK(os::decideHomeAction(InputEvent::TAP, true, InputEvent::UP) ==
        os::NavAction::HOME_REACT_TAP);
}

// ------------------------------------------------------------
// 13. 0.7.0 gyro wake policy: the tilt gesture that wakes the device
//     is consumed by the power manager ALONE. gateGyroForNav() is
//     the pure decision main.cpp executes: swallow on the wake poll,
//     swallow during the post-wake cooldown, transparent otherwise.
// ------------------------------------------------------------
void test_gyro_wake_suppression() {
  using hal::InputEvent;

  // the cooldown constant is the documented 500 ms (> the 250 ms
  // engine rate limit, so the wake gesture is fully spent first)
  CHECK(os::GYRO_WAKE_COOLDOWN_MS == 500);

  // THE WAKE POLL: the event that woke the device must never navigate
  CHECK(os::gateGyroForNav(InputEvent::UP, true, 0) == InputEvent::NONE);
  CHECK(os::gateGyroForNav(InputEvent::DOWN, true, 0) == InputEvent::NONE);

  // POST-WAKE COOLDOWN: any gyro event inside the window is swallowed
  CHECK(os::gateGyroForNav(InputEvent::UP, false, 0) == InputEvent::NONE);
  CHECK(os::gateGyroForNav(InputEvent::DOWN, false, 1) == InputEvent::NONE);
  CHECK(os::gateGyroForNav(InputEvent::DOWN, false,
                           os::GYRO_WAKE_COOLDOWN_MS - 1) ==
        InputEvent::NONE);

  // COOLDOWN EXPIRY (boundary): navigation is live again — fresh
  // HOME-to-MENU and MENU UP/DOWN events pass unchanged
  CHECK(os::gateGyroForNav(InputEvent::UP, false,
                           os::GYRO_WAKE_COOLDOWN_MS) == InputEvent::UP);
  CHECK(os::gateGyroForNav(InputEvent::DOWN, false,
                           os::GYRO_WAKE_COOLDOWN_MS) == InputEvent::DOWN);
  CHECK(os::gateGyroForNav(InputEvent::UP, false,
                           os::GYRO_WAKE_COOLDOWN_MS + 1234) ==
        InputEvent::UP);

  // BEFORE ANY WAKE (millis() since boot < any wake): fully transparent
  CHECK(os::gateGyroForNav(InputEvent::UP, false, UINT32_MAX) ==
        InputEvent::UP);
  CHECK(os::gateGyroForNav(InputEvent::DOWN, false, UINT32_MAX) ==
        InputEvent::DOWN);

  // NONE stays NONE in every case (the gate never fabricates events)
  CHECK(os::gateGyroForNav(InputEvent::NONE, true, 0) == InputEvent::NONE);
  CHECK(os::gateGyroForNav(InputEvent::NONE, false, 0) ==
        InputEvent::NONE);
  CHECK(os::gateGyroForNav(InputEvent::NONE, false, UINT32_MAX) ==
        InputEvent::NONE);
}

// ------------------------------------------------------------
// 14. Wake-suppression integration with the HOME decision: the wake
//     tilt cannot open the menu; a fresh gesture after the cooldown
//     opens it exactly as before; the touch wake path and touch
//     navigation are untouched by the gate.
// ------------------------------------------------------------
void test_wake_gesture_never_opens_menu() {
  using hal::InputEvent;

  // the wake tilt (UP/DOWN) on the wake poll: no OPEN_MENU, no action
  CHECK(os::decideHomeAction(
            InputEvent::NONE, true,
            os::gateGyroForNav(InputEvent::UP, true, 0)) ==
        os::NavAction::NONE);
  CHECK(os::decideHomeAction(
            InputEvent::NONE, true,
            os::gateGyroForNav(InputEvent::DOWN, true, 0)) ==
        os::NavAction::NONE);

  // during the cooldown: still no menu from gyro
  CHECK(os::decideHomeAction(
            InputEvent::NONE, true,
            os::gateGyroForNav(InputEvent::UP, false,
                               os::GYRO_WAKE_COOLDOWN_MS - 1)) ==
        os::NavAction::NONE);

  // after the cooldown a fresh tilt gesture opens the menu as before
  CHECK(os::decideHomeAction(
            InputEvent::NONE, true,
            os::gateGyroForNav(InputEvent::UP, false,
                               os::GYRO_WAKE_COOLDOWN_MS)) ==
        os::NavAction::OPEN_MENU);

  // touch wake path untouched: a PRESS on the wake poll still reacts
  CHECK(os::decideHomeAction(
            InputEvent::PRESS, true,
            os::gateGyroForNav(InputEvent::NONE, true, 0)) ==
        os::NavAction::HOME_REACT_PRESS);
  // touch navigation works during the gyro cooldown too (the gate
  // only ever touches gyro events)
  CHECK(os::decideHomeAction(
            InputEvent::HOLD, true,
            os::gateGyroForNav(InputEvent::UP, false, 0)) ==
        os::NavAction::OPEN_MENU);
}

}  // namespace

void run_shell_nav_tests() {
  test_home_decisions();
  test_menu_decisions_select_window();
  test_app_decisions();
  test_menu_app_slots();
  test_registry_contract();
  test_all_menu_rows_launch();
  test_regression_flow_overheld_select();
  test_menu_back_to_face();
  test_app_exit_returns_to_menu();
  test_one_gesture_one_action();
  test_decoder_gesture_durations();
  test_gyro_nav_integration();
  test_gyro_wake_suppression();
  test_wake_gesture_never_opens_menu();
}
