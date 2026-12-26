// ============================================================
// test_menu.cpp — vertical main menu model
// ============================================================
#include "os_core/menu_model.h"

#include "test_main.h"

void run_menu_tests() {
  os::MenuModel m;

  // Count + labels.
  CHECK(m.count() == 5);
  CHECK(strcmp(os::MenuModel::label(os::MenuItem::FACE), "Face") == 0);
  CHECK(strcmp(os::MenuModel::label(os::MenuItem::CLOCK), "Clock") == 0);
  CHECK(strcmp(os::MenuModel::label(os::MenuItem::GAME), "Game") == 0);
  CHECK(strcmp(os::MenuModel::label(os::MenuItem::SETTINGS), "Settings") == 0);
  CHECK(strcmp(os::MenuModel::label(os::MenuItem::SLEEP), "Sleep") == 0);

  // Order: Face, Clock, Game, Settings, Sleep (vertical menu).
  m.reset();
  CHECK(m.current() == os::MenuItem::FACE);
  m.next();
  CHECK(m.current() == os::MenuItem::CLOCK);
  m.next();
  CHECK(m.current() == os::MenuItem::GAME);
  m.next();
  CHECK(m.current() == os::MenuItem::SETTINGS);
  m.next();
  CHECK(m.current() == os::MenuItem::SLEEP);

  // Wrap-around down.
  m.next();
  CHECK(m.current() == os::MenuItem::FACE);
  CHECK(m.index() == 0);

  // Wrap-around up.
  m.prev();
  CHECK(m.current() == os::MenuItem::SLEEP);
  m.prev();
  CHECK(m.current() == os::MenuItem::SETTINGS);
  m.reset();
  m.prev();
  CHECK(m.current() == os::MenuItem::SLEEP);
}
