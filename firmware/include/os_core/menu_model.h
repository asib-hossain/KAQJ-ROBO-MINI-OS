// ============================================================
// menu_model.h — vertical main menu model (pure, host-testable)
//
// The vertical main menu is a plain list model: index navigation with
// wrap-around. Rendering (ui/main_menu) and input handling are separate;
// brand-facing strings (title/footer) are injected by the caller from
// device identity, never stored here.
// ============================================================
#pragma once

#include <stdint.h>

namespace os {

enum class MenuItem : uint8_t {
  FACE = 0,     // animated home face
  CLOCK,
  GAME,
  SETTINGS,
  SLEEP,        // power sleep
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
