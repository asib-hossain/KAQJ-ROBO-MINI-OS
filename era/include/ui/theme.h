// ============================================================
// theme.h — home screen theme registry (brand-free)
//
// HOME_SCREEN_THEME (branding module) selects a theme by id here.
// Unknown ids fall back to the default theme with a boot warning.
//
// The home screen is a clean robot face: no theme renders a permanent
// device-name/device-id footer. The display name appears only on the
// temporary boot splash and inside Settings -> About.
// ============================================================
#pragma once

#include <stdint.h>

namespace ui {

struct Theme {
  const char* id;
  bool invert;       // invert the whole panel (mono display)
};

// Resolve a theme id (never returns nullptr).
const Theme* resolveTheme(const char* id);
const Theme* defaultTheme();

}  // namespace ui
