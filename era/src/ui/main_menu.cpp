// ============================================================
// main_menu.cpp — vertical main menu renderer
//
// 128x64 layout: 11 px title bar, scrolling 10 px rows (4 visible),
// 8 px footer with the robot model. Scrolling keeps every item of the
// six-entry menu reachable. All brand-facing text is injected via the
// device identity — the menu contains no brand literals.
// ============================================================
#include "ui/main_menu.h"

#include "ui/list_view.h"

namespace ui {

void drawMainMenu(Adafruit_GFX& gfx, uint8_t width, uint8_t height,
                  const device::DeviceIdentity& identity,
                  const os::MenuModel& menu) {
  ListViewRow rows[(uint8_t)os::MenuItem::COUNT];
  for (uint8_t i = 0; i < (uint8_t)os::MenuItem::COUNT; i++) {
    rows[i].label = os::MenuModel::label((os::MenuItem)i);
    rows[i].value = nullptr;
  }
  drawListView(gfx, width, height, identity.osName, rows,
               (uint8_t)os::MenuItem::COUNT, menu.index(),
               identity.modelFullName);
}

}  // namespace ui
