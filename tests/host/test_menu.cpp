// ============================================================
// test_menu.cpp — vertical main menu model (six-entry menu:
// 0.6.4 FIX 1 — the two duplicate face entries are REMOVED from
// navigation. "Face" (redundant exit-to-home row) and "Faces"
// (on-device selector) are gone; the menu exits to the home face
// with the universal LONG_HOLD back gesture (shell-level, proven in
// test_touch/main routing) and the resting expression is selected
// via the wire vocabulary. Navigation contract unchanged.)
// ============================================================
#include "os_core/menu_model.h"

#include "test_main.h"

void run_menu_tests() {
  os::MenuModel m;

  // Count + labels.
  CHECK(m.count() == 6);
  CHECK(strcmp(os::MenuModel::label(os::MenuItem::CLOCK), "Clock") == 0);
  CHECK(strcmp(os::MenuModel::label(os::MenuItem::GAMES), "Games") == 0);
  CHECK(strcmp(os::MenuModel::label(os::MenuItem::TIMER), "Timer") == 0);
  CHECK(strcmp(os::MenuModel::label(os::MenuItem::SOUND_TEST),
               "Sound Test") == 0);
  CHECK(strcmp(os::MenuModel::label(os::MenuItem::SETTINGS), "Settings") == 0);
  CHECK(strcmp(os::MenuModel::label(os::MenuItem::WEBSITE), "Website") == 0);

  // Order: Clock, Games, Timer, Sound Test, Settings, Website.
  m.reset();
  CHECK(m.current() == os::MenuItem::CLOCK);
  m.next();
  CHECK(m.current() == os::MenuItem::GAMES);
  m.next();
  CHECK(m.current() == os::MenuItem::TIMER);
  m.next();
  CHECK(m.current() == os::MenuItem::SOUND_TEST);
  m.next();
  CHECK(m.current() == os::MenuItem::SETTINGS);
  m.next();
  CHECK(m.current() == os::MenuItem::WEBSITE);

  // Wrap-around down.
  m.next();
  CHECK(m.current() == os::MenuItem::CLOCK);
  CHECK(m.index() == 0);

  // Wrap-around up (CLOCK first: CLOCK wraps to WEBSITE).
  m.prev();
  CHECK(m.current() == os::MenuItem::WEBSITE);
  m.reset();
  m.prev();
  CHECK(m.current() == os::MenuItem::WEBSITE);
  m.reset();
  m.prev();
  m.prev();
  CHECK(m.current() == os::MenuItem::SETTINGS);
  m.reset();
  m.prev();
  m.prev();
  m.prev();
  CHECK(m.current() == os::MenuItem::SOUND_TEST);
}
