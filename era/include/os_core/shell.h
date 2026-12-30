// ============================================================
// shell.h — OS shell state shared by boot_sequence.cpp and main.cpp
//
// Screen model: HOME (animated face) -> MENU (vertical) -> APP.
// Sleep: soft sleep (panel off) from menu/timeout; touch or serial wakes.
// All brand-facing strings flow through the identity modules — the
// shell itself contains no brand literals.
//
// 0.6.3 SINGLE FACE ENGINE: Dasai Mochi is the only face renderer.
// The shell carries NO original Era face engine anymore — the face is
// owned entirely by facepack (player + mood engine + supervisor).
// ============================================================
#pragma once

#include <stdint.h>

#include "apps/app_registry.h"
#include "apps/clock_app.h"
#include "apps/games_hub.h"
#include "apps/settings_app.h"
#include "apps/sound_test_app.h"
#include "apps/timer_app.h"
#include "apps/website_app.h"
#include "facepack/mood_engine.h"
#include "hal/audio_hal.h"
#include "hal/display_hal.h"
#include "hal/gyro_input.h"
#include "hal/touch_input.h"
#include "os_core/menu_model.h"
#include "os_core/power_manager.h"
#include "os_core/serial_cli.h"
#include "net/era_config.h"
#include "os_core/settings_store.h"
#include "ui/theme.h"

namespace shell_rt {

enum class Screen : uint8_t { HOME, MENU, APP };

struct Shell {
  hal::DisplayHAL* display = nullptr;
  hal::TouchInput* touch = nullptr;
  hal::GyroInput* gyro = nullptr;
  hal::AudioOutput* audio = nullptr;
  os::SettingsStore* store = nullptr;
  os::OsSettings settings{};
  // 0.6.3: the ui::FaceEngine member is GONE — Dasai Mochi owns the
  // face display exclusively (facepack::draw is the only face paint
  // path; see facepack/dasai_mochi.h).
  os::ClockApp* clockApp = nullptr;
  os::SettingsApp* settingsApp = nullptr;
  os::SoundTestApp* soundTestApp = nullptr;
  os::GamesHubApp* gamesHubApp = nullptr;
  os::TimerApp* timerApp = nullptr;
  os::WebsiteApp* websiteApp = nullptr;
  // 0.6.4: the on-device FacesApp (selector) is REMOVED together with
  // the duplicate face menu rows. The resting expression is selected
  // over the wire vocabulary (website facePack.index / serial emotion
  // words) and persisted in the settings store.
  os::MenuModel menu;
  os::SerialCli cli;
  os::PowerManager* power = nullptr;
  // 0.6.2 one-touch-one-reaction gate for the Dasai Mochi mood path:
  // deduplicates PRESS/TAP/long-contact so every physical contact
  // fires exactly one random reaction (works for momentary and
  // toggle-latch TTP223 wiring). Shared so the serial `face` report
  // can include the contact counter.
  facepack::MoodTouchGate packTouchGate;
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
// 0.6.0: advance the Pet Mood System's one-shot sound schedule (call
// every loop iteration, next to the AudioOutput tick; never blocks).
void serviceMoodSound(uint32_t now);

// Website-layer config application (boot_sequence.cpp, loop context).
// Theme/contrast/emotions come from the website; only firmware-
// supported fields exist in EraRemoteConfig by construction.
void applyWebConfig(const net::EraRemoteConfig& cfg, uint32_t now);

// Boot plumbing (defined in boot_report.cpp / boot_sequence.cpp).
void bootLog(const char* msg);
void bootLogStep(int step, const char* msg);
void bootSteps1to3();   // console banner, hardware profile, I2C scan
void bootSteps4to8();   // display, boot screen, input, apps, home
void runShellBoot();    // full 8-step boot (ESP-side entry)

}  // namespace shell_rt
