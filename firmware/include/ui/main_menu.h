// ============================================================
// main_menu.h — vertical main menu renderer (brand-free)
// ============================================================
#pragma once

#include <Adafruit_GFX.h>

#include "os_config/device_identity.h"
#include "os_core/menu_model.h"

namespace ui {

// Vertical list: title bar (OS name from device identity), one row per
// item with a '>' selection marker and inverted highlight row, footer
// line with the robot model. All brand-facing text is injected via the
// device identity — the menu contains no brand literals.
void drawMainMenu(Adafruit_GFX& gfx, uint8_t width, uint8_t height,
                  const device::DeviceIdentity& identity,
                  const os::MenuModel& menu);

}  // namespace ui
