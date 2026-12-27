// ============================================================
// shell.h — OS shell state shared by boot_sequence.cpp and main.cpp
//
// Screen model: HOME (animated face) -> MENU (vertical) -> APP.
// Sleep: soft sleep (panel off) from menu/timeout; touch or serial wakes.
// All brand-facing strings flow through the identity modules — the
// shell itself contains no brand literals.
// ============================================================
#pragma once

#include <stdint.h>

#include "apps/app_registry.h"
#include "apps/clock_app.h"
#include "apps/settings_app.h"
#include "hal/display_hal.h"
#include "hal/gyro_input.h"
#include "hal/touch_input.h"
#include "os_core/menu_model.h"
#include "os_core/power_manager.h"
#include "os_core/serial_cli.h"
#include "os_core/settings_store.h"
#include "ui/face_engine.h"
#include "ui/theme.h"

namespace shell_rt {

enum class Screen : uint8_t { HOME, MENU, APP };

struct Shell {
  hal::DisplayHAL* display = nullptr;
  hal::TouchInput* touch = nullptr;
  hal::GyroInput* gyro = nullptr;
  os::SettingsStore* store = nullptr;
  os::OsSettings settings{};
  ui::FaceEngine face;
  os::ClockApp* clockApp = nullptr;
  os::SettingsApp* settingsApp = nullptr;
  os::MenuModel menu;
  os::SerialCli cli;
  os::PowerManager* power = nullptr;
  Screen screen = Screen::HOME;
  uint8_t activeApp = 0;
  const ui::Theme* theme = nullptr;
  bool headless = false;
  uint32_t lastHeartbeat = 0;
  uint32_t bootDoneAt = 0;
};

extern Shell shell;

// Implemented in boot_sequence.cpp / main.cpp.
void enterHome(uint32_t now);
void applySettings(uint32_t now);

// Boot plumbing (defined in boot_report.cpp / boot_sequence.cpp).
void bootLog(const char* msg);
void bootLogStep(int step, const char* msg);
void bootSteps1to3();   // console banner, hardware profile, I2C scan
void bootSteps4to8();   // display, boot screen, input, apps, home
void runShellBoot();    // full 8-step boot (ESP-side entry)

}  // namespace shell_rt
