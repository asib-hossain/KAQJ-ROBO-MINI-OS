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

#include "hal/gyro_dizzy.h"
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
  MENU_NEXT,         // menu: advance one row (wraps) — also the gyro
                     // DOWN row step via decideMenuGyroAction()
  MENU_PREV,         // menu: gyro UP = previous row (wraps)
  MENU_SELECT,       // menu: open the highlighted app
  MENU_BACK_FACE,    // menu: universal back -> home face
  APP_TO_MENU,       // app: universal back -> menu
  APP_EVENT,         // app: keep the event inside the app
  APP_GYRO_EVENT,    // app: deliver the gyro tilt to the active app's
                     // own list (0.7.0 gyro list navigation)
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

// MENU screen gyro row navigation (0.7.0 behavior — previously an
// inline executor branch, now the same pure-decision pattern as the
// touch language so the root-menu tilt path is host-tested):
// UP = previous row (MENU_PREV), DOWN = next row (MENU_NEXT); every
// other event (touch releases, PRESS, NONE) is not a menu gyro action.
NavAction decideMenuGyroAction(hal::InputEvent gyroEv);

// 0.7.0 gyro wake policy: a gyro event that wakes the device from
// soft sleep belongs to the power manager ALONE. The shell loop polls
// each HAL once and feeds the SAME events to the power manager (wake)
// and the router (navigation) — without this gate, the wake tilt
// would ALSO land in decideHomeAction and open the menu straight
// after waking. gateGyroForNav() returns the gyro event the
// NAVIGATION layer may consume this poll:
//   - the wake poll's own event is swallowed (one gesture = one wake),
//   - events inside the post-wake cooldown (GYRO_WAKE_COOLDOWN_MS)
//     are swallowed (safe re-arm window after waking),
//   - events inside the BOOT window (GYRO_BOOT_COOLDOWN_MS after the
//     face appears) are swallowed — the startup navigation fix: the
//     tilt engine starts ARMED and seeds its filter from whatever
//     orientation the robot happens to be at while it is plugged in,
//     so a tilted-but-calm device fires UP/DOWN within ~30 ms of the
//     face appearing and the HOME rule "any gyro event opens the
//     menu" would open the Function/Menu BY ITSELF right after boot.
//     Boot is treated exactly like a wake for the gyro channel: the
//     initialization tilt and the power-on hand-off belong to startup
//     alone. The engine still latches behind the gate (one event per
//     completed tilt), so nothing is queued for replay, and a device
//     left lying tilted stays silent until it is deliberately
//     straightened (|angle| < 12°) and re-tilted. Touch is never
//     gated — the touch decoder only starts sampling when the main
//     loop polls, and the deliberate 600 ms long-press contract is
//     untouched.
//   - everything else passes through unchanged, so normal
//     HOME-to-MENU opening and MENU UP/DOWN stepping behave exactly
//     as before. Touch events never pass through this function — the
//     wake touch path (PRESS reaction etc.) is untouched.
// `wakeAgeMs`: milliseconds since the most recent wake; pass
// UINT32_MAX when the device has not woken from sleep since boot.
// `bootAgeMs`: milliseconds since the boot sequence completed
// (`shell.bootDoneAt`); pass UINT32_MAX when unknown (the default —
// existing callers keep the pre-boot-gate behavior exactly).
hal::InputEvent gateGyroForNav(hal::InputEvent gyroEv, bool wokeThisPoll,
                               uint32_t wakeAgeMs,
                               uint32_t bootAgeMs = UINT32_MAX);

// APP screen (release-classified language, unchanged since 0.6.2):
// LONG_HOLD = back to the menu unless the app consumes the whole
// gesture language (games hub); every other event stays inside the
// app (the executor also honors the app's exitRequested()).
NavAction decideAppAction(hal::InputEvent ev, bool appConsumesAllGestures);

// APP screen gyro routing (0.7.0 gyro list navigation): a tilt goes
// to the ACTIVE APP's own selectable list — never to the root menu.
// `appAcceptsGyroNav` is App::acceptsGyroNav() (the app reports whether
// its list screen is active; games and non-list apps answer false).
//   UP/DOWN + app-accepts -> APP_GYRO_EVENT (the executor delivers the
//     tilt through the app's normal update() path: one event, one row)
//   everything else -> NONE: the tilt is consumed and dropped. In-game
//     screens and non-list apps never see gyro events, and a tilt can
//     never leak into root-menu navigation while an app is active.
// Upstream the wake policy (gateGyroForNav) has already spent the wake
// gesture and the post-wake cooldown; the engine's hysteresis (fire at
// 22 deg, re-arm only below 12 deg) plus its rate limit guarantee one
// event per completed tilt, so one delivered APP_GYRO_EVENT moves the
// list by exactly one row.
NavAction decideAppGyroAction(hal::InputEvent gyroEv,
                              bool appAcceptsGyroNav);

// 0.7.0 same-cycle event priority (one gesture, one action): the APP
// screen is the only screen where a touch event and a gyro tilt can
// BOTH reach the app in one polling cycle. The MENU branch already
// resolves that conflict with its else-if chain (the touch decision
// runs first; the gyro row step only runs when the touch decision was
// NONE) and the HOME decision checks every touch event before any
// gyro event — but the APP executor delivered the tilt AND the touch
// event in the same cycle, and every gyro-navigable list screen
// treats TAP and DOWN as the same action (games hub select, settings
// list, timer presets). A tilt landing in the same poll as a touch
// release therefore produced TWO navigation actions: DOWN + TAP moved
// two rows, UP + TAP moved none (the tap swallowed by the tilt),
// DOWN + MEDIUM_HOLD moved the selection and THEN launched the
// newly highlighted entry — accidental app selection.
//
// gateGyroForAppCycle() applies the SAME priority the other screens
// already use — the touch gesture wins, the tilt is consumed for this
// cycle:
//   - a release-classified touch gesture (TAP / MEDIUM_HOLD /
//     LONG_HOLD) in the same cycle suppresses the tilt (returns NONE);
//     the tilt engine has already latched (one event per completed
//     tilt), so the losing gesture is simply not delivered — the same
//     "conflicting gesture is consumed" policy as the wake gate above;
//   - PRESS (the instant contact event — no app-list action) and NONE
//     (a plain animation tick) never block the tilt, exactly like the
//     MENU screen, where PRESS also lets the gyro branch run;
//   - no tilt (gyroEv NONE) or a non-conflicting cycle: transparent —
//     gyro-only and touch-only polls behave byte-identically to the
//     pre-gate executor.
// `touchEv` is the touch HAL event of the SAME polling cycle; `gyroEv`
// is the (already wake-gated) tilt event of that cycle.
hal::InputEvent gateGyroForAppCycle(hal::InputEvent touchEv,
                                    hal::InputEvent gyroEv);

// ---------------- 0.7.2 (Fix 6) Dizzy mood priority ----------------
// The shell runs the gyro rotation-gesture classifier BESIDE the tilt
// navigation engine (they classify different gestures from the same
// samples — a slow menu tilt can never fire the rotation channel and
// a vigorous rotation is motion-gated out of the tilt engine). This
// pure decision maps the classifier's events onto the dizzy mood
// override under the owner's priority order:
//   1. startup and sleep/wake behavior,
//   2. menu and application navigation,
//   3. active Dizzy Mood,
//   4. normal mood/expression sound.
// Rules:
//   - while the dizzy mood is active it ends IMMEDIATELY on sleep, on
//     navigation away from the home face (menu/app opened), or when
//     the gyro sensor is lost (fail-safe: a dead sensor can never
//     leave the dizzy mood stuck) — priority 1/2 over 3. Its own
//     END event (stable past the settle window) is the controlled
//     release: cancel the sound, restore the previous/default mood.
//   - a START only ENTERS the dizzy mood on the home face, awake,
//     with the face pack enabled, gyro ready, outside the wake cycle
//     and outside the startup boot window (the same window the
//     navigation gate uses — power-on handling owns the gyro channel
//     first). A START everywhere else is consumed (never queued, so a
//     gesture can never fire late after navigating back home).
//   - everything else is NONE (the active dizzy mood simply
//     continues; an END without an active mood is a no-op).
enum class DizzyMoodAction : uint8_t {
  NONE = 0,
  ENTER_DIZZY,  // the rotation gesture is confirmed on the home face
  EXIT_DIZZY    // sleep/navigation/sensor-loss priority or controlled
                // release after the settle window
};
DizzyMoodAction decideDizzyMoodAction(hal::GyroDizzyEvent ev,
                                      bool dizzyActiveNow,
                                      bool wokeThisPoll, bool sleeping,
                                      bool onHomeScreen, bool packActive,
                                      bool gyroReady,
                                      uint32_t bootAgeMs = UINT32_MAX);

// Menu row -> app-registry slot (the launch mapping, host-testable
// so no menu row can ever silently route to a wrong/removed slot).
// Returns appCount() for COUNT (invalid sentinel — never launchable).
uint8_t menuAppSlot(MenuItem item);

}  // namespace os
