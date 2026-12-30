// ============================================================
// shell_nav.h — pure shell navigation decisions (brand-free)
//
// 0.6.5 REGRESSION FIX (owner report: "entering Clock / Game /
// Settings opens the Home Face instead"): 0.6.4 moved the menu's
// select gesture from the classic mid-press HOLD (fired at 600 ms
// WHILE STILL DOWN — the gesture every earlier release trained,
// where the app opened while the finger was still holding) to the
// release-classified language, and hard-wired EVERY menu release
// >= 1200 ms (LONG_HOLD) to the home face. The select window
// became a narrow release band [600, 1200) ms, so the natural
// "hold ~1-2 s and release" select — exactly what 0.6.2/0.6.3
// trained and what the 0.6.4 menu hold-bar (filling toward the
// 1200 ms mark) still invites — classified as LONG_HOLD and
// returned to the Home Face. Apps were unreachable.
//
// The 0.6.5 fix widens the menu select to absorb the over-held
// gesture and keeps the back gesture reachable:
//   TAP         (release < 600 ms)              = next item
//   MEDIUM_HOLD (release 600..1199 ms)          = select
//   over-hold   (release 1200..1999 ms)         = select  (NEW:
//               the 0.6.4 regression — this band returned to the
//               home face and made every app unreachable)
//   LONG_HOLD   (release >= TOUCH_MENU_BACK_MS) = back to the
//               home face (the universal back gesture, preserved)
// APP screens are UNCHANGED: LONG_HOLD >= 1200 ms returns to the
// menu (or the app consumes the whole gesture language), so the
// ladder APP -> MENU -> FACE still completes with increasing hold
// depths: 1200 ms exits an app, 2000 ms exits the menu.
//
// The module is PURE (no hardware types, no shell state): the shell
// executor (main.cpp) feeds it the decoded event plus the two flags
// it needs and executes the returned action. This is the layer the
// 0.6.4 delivery never host-tested — the routing switch itself was
// correct, so the gesture-window collision was invisible to the
// decoder-only tests. All 0.6.5 navigation regression tests run
// against THESE functions plus the real TouchDecoder/GestureGate.
// ============================================================
#pragma once

#include <stdint.h>

#include "hal/input_hal.h"
#include "os_core/menu_model.h"

namespace os {

// Mirrors shell_rt::Screen (same underlying values); the executor
// casts, keeping shell.h free of this header.
enum class NavScreen : uint8_t { HOME, MENU, APP };

// The decision the shell executor must carry out for one poll's
// gesture event. Exactly ONE action is ever returned per event.
enum class NavAction : uint8_t {
  NONE = 0,
  HOME_REACT_PRESS,  // home contact start: this contact's ONE random
                     // mood reaction (starts at contact, release-
                     // classification independent)
  HOME_REACT_TAP,    // home tap: reaction fallback for contacts whose
                     // PRESS was consumed (executor dedups via the
                     // per-contact gate)
  OPEN_MENU,         // home -> main menu
  MENU_NEXT,         // menu: advance one row (wraps)
  MENU_SELECT,       // menu: open the highlighted app
  MENU_BACK_FACE,    // menu: universal back -> home face
  APP_TO_MENU,       // app: universal back -> menu
  APP_EVENT,         // app: keep the event inside the app
};

// HOME screen (classic contract, unchanged since 0.6.3): PRESS/TAP =
// the one mood reaction per contact, HOLD = open the menu, any gyro
// event = open the menu.
NavAction decideHomeAction(hal::InputEvent ev, bool gyroReady,
                           hal::InputEvent gyroEv);

// MENU screen (release-classified language): TAP = next row,
// MEDIUM_HOLD = select, LONG_HOLD >= the back threshold = home face,
// over-held LONG_HOLD below the threshold = select (0.6.5 regression
// fix). `lastGestureMs` is TouchDecoder::lastGestureMs() for the
// gesture that produced `ev` (the classified contact duration).
NavAction decideMenuAction(hal::InputEvent ev, uint32_t lastGestureMs);

// APP screen (release-classified language, unchanged since 0.6.2):
// LONG_HOLD = back to the menu unless the app consumes the whole
// gesture language (games hub); every other event stays inside the
// app (the executor also honors the app's exitRequested()).
NavAction decideAppAction(hal::InputEvent ev, bool appConsumesAllGestures);

// Menu row -> app-registry slot (the launch mapping, host-testable
// so no menu row can ever silently route to a wrong/removed slot).
// Returns appCount() for COUNT (invalid sentinel — never launchable).
uint8_t menuAppSlot(MenuItem item);

}  // namespace os
