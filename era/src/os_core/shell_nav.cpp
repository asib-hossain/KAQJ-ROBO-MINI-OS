// ============================================================
// shell_nav.cpp — pure shell navigation decisions
//
// Every function here is a faithful extraction of the 0.6.4 shell
// router (main.cpp handleInput) with the ONE 0.6.5 regression fix
// applied: the menu's over-held select no longer returns to the home
// face. Branch order and semantics match main.cpp exactly; the
// executor in main.cpp maps NavAction to the same statements the
// 0.6.4 branches ran.
// ============================================================
#include "os_core/shell_nav.h"

#include "apps/app_registry.h"  // appCount() sentinel for menuAppSlot
#include "os_core/os_constants.h"

namespace os {

NavAction decideHomeAction(hal::InputEvent ev, bool gyroReady,
                           hal::InputEvent gyroEv) {
  // 0.6.3 home contract (unchanged): PRESS starts this contact's ONE
  // random mood reaction; TAP is the reaction fallback for contacts
  // whose PRESS was consumed (the executor dedups per contact);
  // HOLD opens the menu; any gyro event opens the menu.
  if (ev == hal::InputEvent::PRESS) return NavAction::HOME_REACT_PRESS;
  if (ev == hal::InputEvent::TAP) return NavAction::HOME_REACT_TAP;
  if (ev == hal::InputEvent::HOLD) return NavAction::OPEN_MENU;
  if (gyroReady && gyroEv != hal::InputEvent::NONE) {
    return NavAction::OPEN_MENU;
  }
  return NavAction::NONE;
}

NavAction decideMenuAction(hal::InputEvent ev, uint32_t lastGestureMs) {
  switch (ev) {
    case hal::InputEvent::TAP:
      return NavAction::MENU_NEXT;  // silent: list navigation

    case hal::InputEvent::MEDIUM_HOLD:
      // 0.6.4 language, unchanged: release 600..1199 ms = select.
      return NavAction::MENU_SELECT;

    case hal::InputEvent::LONG_HOLD:
      // 0.6.5 REGRESSION FIX: 0.6.4 routed EVERY menu release
      // >= 1200 ms here — straight back to the home face. The
      // natural select gesture ("hold ~1-2 s, release" — the
      // gesture all earlier releases trained, because select used
      // to fire at the 600 ms notch while the finger was still
      // down) releases in this band, so apps were unreachable.
      // The menu's back-to-face gesture is now the DELIBERATE long
      // hold (>= TOUCH_MENU_BACK_MS); anything shorter is an
      // over-held select and opens the highlighted app.
      if (lastGestureMs >= os::TOUCH_MENU_BACK_MS) {
        return NavAction::MENU_BACK_FACE;
      }
      return NavAction::MENU_SELECT;

    default:
      // PRESS / NONE / gyro events are not menu touch actions (the
      // menu gyro row steps are decided by decideMenuGyroAction).
      return NavAction::NONE;
  }
}

NavAction decideAppAction(hal::InputEvent ev, bool appConsumesAllGestures) {
  // 0.6.2 language, unchanged: LONG_HOLD leaves the app for the menu
  // unless the app consumes the whole gesture language (games hub
  // handles its own exit). Everything else — including PRESS (game
  // false starts) and NONE (animation ticks) — stays inside the app.
  if (ev == hal::InputEvent::LONG_HOLD && !appConsumesAllGestures) {
    return NavAction::APP_TO_MENU;
  }
  return NavAction::APP_EVENT;
}

NavAction decideMenuGyroAction(hal::InputEvent gyroEv) {
  // Faithful extraction of the 0.7.0 executor's menu gyro branch:
  // UP = previous row, DOWN = next row; everything else (touch
  // release classifications, PRESS, NONE) is not a gyro row step.
  if (gyroEv == hal::InputEvent::UP) return NavAction::MENU_PREV;
  if (gyroEv == hal::InputEvent::DOWN) return NavAction::MENU_NEXT;
  return NavAction::NONE;
}

NavAction decideAppGyroAction(hal::InputEvent gyroEv,
                              bool appAcceptsGyroNav) {
  // 0.7.0 gyro list navigation: route the tilt INTO the active app's
  // own list (games hub select screen, settings list, timer preset
  // screen). Only UP/DOWN on an app that currently accepts gyro nav
  // is delivered; every other case consumes the event so a tilt can
  // never disturb in-game inputs and never leaks to the root menu.
  if ((gyroEv == hal::InputEvent::UP ||
       gyroEv == hal::InputEvent::DOWN) &&
      appAcceptsGyroNav) {
    return NavAction::APP_GYRO_EVENT;
  }
  return NavAction::NONE;
}

hal::InputEvent gateGyroForNav(hal::InputEvent gyroEv, bool wokeThisPoll,
                               uint32_t wakeAgeMs, uint32_t bootAgeMs) {
  if (gyroEv == hal::InputEvent::NONE) return hal::InputEvent::NONE;
  // 1. The wake gesture is spent: the power manager consumed it to
  //    wake the device, so the navigation layer must never see it
  //    (waking straight into the menu was the 0.7.0 review finding).
  if (wokeThisPoll) return hal::InputEvent::NONE;
  // 2. Short post-wake cooldown: swallow gyro events for the re-arm
  //    window after waking. The tilt engine's hysteresis (release at
  //    12°) independently requires the device to come back to neutral
  //    before it can fire again, so this window only trims the tail
  //    of the wake gesture; normal HOME/MENU tilt navigation resumes
  //    right after.
  if (wakeAgeMs != UINT32_MAX && wakeAgeMs < os::GYRO_WAKE_COOLDOWN_MS) {
    return hal::InputEvent::NONE;
  }
  // 3. Boot cooldown (startup navigation fix): the same policy class
  //    applied to POWER-ON. The engine arms during boot with whatever
  //    orientation the robot happens to be plugged in at, so a
  //    tilted-but-calm device fires UP/DOWN within ~30 ms of the face
  //    appearing and decideHomeAction would open the menu BY ITSELF.
  //    Inside this window after boot the gyro event belongs to
  //    startup alone (the initialization tilt + the power-on
  //    hand-off); the engine still latches behind the gate, so no
  //    event is queued for replay, and deliberate tilt navigation
  //    resumes unchanged right after the window.
  if (bootAgeMs != UINT32_MAX && bootAgeMs < os::GYRO_BOOT_COOLDOWN_MS) {
    return hal::InputEvent::NONE;
  }
  // 4. Outside wake and boot handling the gate is transparent: HOME
  //    open-menu and MENU UP/DOWN receive the event unchanged.
  return gyroEv;
}

hal::InputEvent gateGyroForAppCycle(hal::InputEvent touchEv,
                                    hal::InputEvent gyroEv) {
  if (gyroEv == hal::InputEvent::NONE) return hal::InputEvent::NONE;
  // Same-cycle conflict: a release-classified touch gesture wins —
  // exactly one navigation action this cycle, the tilt is consumed.
  // PRESS is the instant contact event (no app-list action) and NONE
  // is a plain animation tick; neither ever blocks the tilt — the
  // MENU screen's else-if chain behaves the same way (the gyro branch
  // runs whenever the touch decision was NONE, including PRESS).
  if (touchEv == hal::InputEvent::TAP ||
      touchEv == hal::InputEvent::MEDIUM_HOLD ||
      touchEv == hal::InputEvent::LONG_HOLD) {
    return hal::InputEvent::NONE;
  }
  return gyroEv;
}

DizzyMoodAction decideDizzyMoodAction(hal::GyroDizzyEvent ev,
                                      bool dizzyActiveNow,
                                      bool wokeThisPoll, bool sleeping,
                                      bool onHomeScreen, bool packActive,
                                      bool gyroReady, uint32_t bootAgeMs) {
  if (dizzyActiveNow) {
    // Priority 1/2 over the active dizzy mood: sleep, navigation away
    // from the home face, or a lost gyro sensor (fail-safe) end it at
    // once — a navigation event can never leave the dizzy mood stuck.
    if (sleeping || !onHomeScreen || !gyroReady) return DizzyMoodAction::EXIT_DIZZY;
    // The controlled release: the classifier reported the device
    // stable past the settle window.
    if (ev == hal::GyroDizzyEvent::END) return DizzyMoodAction::EXIT_DIZZY;
    // Otherwise the dizzy mood simply continues (a START while active
    // is not re-delivered by the classifier; ignore defensively).
    return DizzyMoodAction::NONE;
  }
  // Not active: only a confirmed rotation gesture can enter, and only
  // when the face (mood) layer actually owns the screen.
  if (ev != hal::GyroDizzyEvent::START) return DizzyMoodAction::NONE;
  if (sleeping || wokeThisPoll || !onHomeScreen || !packActive ||
      !gyroReady) {
    return DizzyMoodAction::NONE;  // priority 1/2: consumed, not queued
  }
  // Startup owns the gyro channel first (same window as the
  // navigation gate): power-on handling motion is not a dizzy gesture.
  if (bootAgeMs != UINT32_MAX && bootAgeMs < os::GYRO_BOOT_COOLDOWN_MS) {
    return DizzyMoodAction::NONE;
  }
  return DizzyMoodAction::ENTER_DIZZY;
}

uint8_t menuAppSlot(MenuItem item) {
  switch (item) {
    case MenuItem::CLOCK: return 0;
    case MenuItem::GAMES: return 4;       // games hub
    case MenuItem::TIMER: return 5;
    case MenuItem::SOUND_TEST: return 3;
    case MenuItem::SETTINGS: return 2;
    case MenuItem::WEBSITE: return 6;
    case MenuItem::COUNT: break;          // not launchable
  }
  return appCount();  // invalid sentinel: never a live slot
}

}  // namespace os
