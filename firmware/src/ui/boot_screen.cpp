// ============================================================
// boot_screen.cpp — boot splash renderer
// ============================================================
#include "ui/boot_screen.h"

#include "os_config/brand_config.h"

namespace ui {

void drawBootScreen(Adafruit_GFX& gfx, uint8_t width, uint8_t height) {
  const brand::BrandIdentity& id = brand::identity();

  gfx.fillScreen(0);
  gfx.setTextColor(1);
  gfx.setTextWrap(false);

  int y = 8;

  // Logo (optional asset) centered.
  if (id.logo != nullptr) {
    const int lx = (width - id.logo->width) / 2;
    gfx.drawBitmap(lx, y, id.logo->bits, id.logo->width, id.logo->height, 1);
    y += id.logo->height + 2;
  }

  // BOOT_SCREEN_TEXT (branding module value).
  gfx.setTextSize(1);
  int16_t x1 = 0, y1 = 0;
  uint16_t tw = 0, th = 0;
  gfx.getTextBounds(id.bootScreenText, 0, 0, &x1, &y1, &tw, &th);
  gfx.setCursor((width - tw) / 2, y);
  gfx.print(id.bootScreenText);
  y += th + 2;

  // Model line (composed identity, never hardcoded).
  gfx.setTextSize(1);
  gfx.getTextBounds(id.robotModelName, 0, 0, &x1, &y1, &tw, &th);
  gfx.setCursor((width - tw) / 2, y + 4);
  gfx.print(id.robotModelName);
}

}  // namespace ui
