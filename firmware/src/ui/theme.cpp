// ============================================================
// theme.cpp — home screen theme registry
// ============================================================
#include "ui/theme.h"

#include <string.h>

namespace ui {

namespace {

// Mono-display themes. New themes = one row here + a brand.json edit.
const Theme THEMES[] = {
    {"classic-dark", false, true},
    {"classic-light", true, true},
    {"clean", false, false},
};

constexpr size_t THEME_COUNT = sizeof(THEMES) / sizeof(THEMES[0]);

}  // namespace

const Theme* defaultTheme() { return &THEMES[0]; }

const Theme* resolveTheme(const char* id) {
  if (id != nullptr) {
    for (size_t i = 0; i < THEME_COUNT; i++) {
      if (strcmp(THEMES[i].id, id) == 0) return &THEMES[i];
    }
  }
  return defaultTheme();
}

}  // namespace ui
