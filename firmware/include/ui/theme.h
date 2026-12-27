// ============================================================
// theme.h — home screen theme registry (brand-free)
//
// HOME_SCREEN_THEME (branding module) selects a theme by id here.
// Unknown ids fall back to the default theme with a boot warning.
// ============================================================
#pragma once

#include <stdint.h>

namespace ui {

struct Theme {
  const char* id;
  bool invert;       // invert the whole panel (mono display)
  bool showFooter;   // device name footer on the home screen
};

// Resolve a theme id (never returns nullptr).
const Theme* resolveTheme(const char* id);
const Theme* defaultTheme();

}  // namespace ui
