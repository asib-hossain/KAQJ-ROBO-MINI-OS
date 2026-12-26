// ============================================================
// main_menu.cpp — vertical main menu renderer
//
// 128x64 layout: 12 px title bar, 5 rows of 10 px, footer 8 px.
// ============================================================
#include "ui/main_menu.h"

namespace ui {

void drawMainMenu(Adafruit_GFX& gfx, uint8_t width, uint8_t height,
                  const device::DeviceIdentity& identity,
                  const os::MenuModel& menu) {
  gfx.fillScreen(0);
  gfx.setTextWrap(false);

  // Title bar: OS name (identity-composed), inverted strip.
  gfx.fillRect(0, 0, width, 11, 1);
  gfx.setTextColor(0, 1);
  gfx.setTextSize(1);
  gfx.setCursor(2, 2);
  gfx.print(identity.osName);

  // Items.
  gfx.setTextColor(1);
  const uint8_t rows = menu.count();
  for (uint8_t i = 0; i < rows; i++) {
    const os::MenuItem item = (os::MenuItem)i;
    const int y = 13 + i * 10;
    if (i == menu.index()) {
      gfx.fillRect(0, y - 1, width, 10, 1);
      gfx.setTextColor(0, 1);
    } else {
      gfx.setTextColor(1);
    }
    gfx.setCursor(10, y);
    gfx.print(os::MenuModel::label(item));
    if (i == menu.index()) {
      gfx.setCursor(2, y);
      gfx.print('>');
    }
    gfx.setTextColor(1);
  }

  // Footer: robot model (identity-composed).
  gfx.setTextColor(1);
  gfx.setCursor(2, height - 8);
  gfx.print(identity.modelFullName);
}

}  // namespace ui
