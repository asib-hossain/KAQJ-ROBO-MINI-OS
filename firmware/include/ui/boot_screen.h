// ============================================================
// boot_screen.h — boot splash (logo + BOOT_SCREEN_TEXT)
// ============================================================
#pragma once

#include <Adafruit_GFX.h>

namespace ui {

// Draw the boot splash: brand logo (if registered) centered above
// BOOT_SCREEN_TEXT, model name below. All text comes from the branding
// module. Returns immediately (no blocking).
void drawBootScreen(Adafruit_GFX& gfx, uint8_t width, uint8_t height);

}  // namespace ui
