// ============================================================
// menu_model.h — vertical main menu model (pure, host-testable)
//
// The vertical main menu is a plain list model: index navigation with
// wrap-around. Rendering (ui/main_menu) and input handling are separate;
// brand-facing strings (title/footer) are injected by the caller from
// device identity, never stored here.
//
// Minimal one-touch menu: Clock, Games, Timer, Sound Test, Settings,
// Website. (Sleep is available through Settings -> Sleep timeout; the
// legacy Jump game app stays registered outside the menu — the Games
// hub embeds the same logic.)
// 0.6.4 FIX 1: the two duplicate face entries are REMOVED from the
// menu. "Face" (a redundant exit-to-home row) is replaced by the
// universal back gesture — MENU LONG_HOLD returns to the home face —
// and "Faces" (the on-device selector row) is gone: the resting
// expression is selected over the wire vocabulary (website
// facePack.index / serial emotion words) and the face itself IS the
// home screen. The Dasai Mochi engine, its 25 expressions and all
// touch reactions are untouched.
// 0.6.5 FIX: the menu's select gesture covers every release in
// [600, TOUCH_MENU_BACK_MS) (an over-held select no longer returns to
// the home face — the 0.6.4 regression that made apps unreachable);
// the back-to-face gesture is the deliberate hold >= 2000 ms. The
// launch mapping lives in os_core/shell_nav (menuAppSlot) and is
// host-tested against this registry in test_shell_nav.cpp.
// ============================================================
#pragma once

#include <stdint.h>

namespace os {

enum class MenuItem : uint8_t {
  CLOCK = 0,
  GAMES,        // touch-only games hub (reaction / tap / memory / jump)
  TIMER,        // offline countdown timer
  SOUND_TEST,   // PWM audio test
  SETTINGS,
  WEBSITE,      // website connection status + Wi-Fi setup (0.4.0)
  COUNT
};

class MenuModel {
 public:
  MenuModel();

  void reset();
  void next();               // move down (wraps)
  void prev();               // move up (wraps)
  MenuItem current() const;
  uint8_t index() const { return index_; }
  uint8_t count() const { return (uint8_t)MenuItem::COUNT; }

  // Items in menu order (brand-neutral labels).
  static const char* label(MenuItem item);

 private:
  uint8_t index_;
};

}  // namespace os
