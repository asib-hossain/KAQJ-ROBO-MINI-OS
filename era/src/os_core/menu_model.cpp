// ============================================================
// menu_model.cpp — vertical main menu model
// ============================================================
#include "os_core/menu_model.h"

namespace os {

MenuModel::MenuModel() : index_(0) {}

void MenuModel::reset() { index_ = 0; }

void MenuModel::next() {
  index_ = (uint8_t)((index_ + 1) % (uint8_t)MenuItem::COUNT);
}

void MenuModel::prev() {
  index_ = (uint8_t)((index_ + (uint8_t)MenuItem::COUNT - 1) %
                     (uint8_t)MenuItem::COUNT);
}

MenuItem MenuModel::current() const {
  return (MenuItem)index_;
}

const char* MenuModel::label(MenuItem item) {
  switch (item) {
    case MenuItem::CLOCK: return "Clock";
    case MenuItem::GAMES: return "Games";
    case MenuItem::TIMER: return "Timer";
    case MenuItem::SOUND_TEST: return "Sound Test";
    case MenuItem::SETTINGS: return "Settings";
    case MenuItem::WEBSITE: return "Website";
    case MenuItem::COUNT: return "?";
  }
  return "?";
}

}  // namespace os
