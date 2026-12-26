// ============================================================
// boot_sequence.cpp — boot steps 4-8: display HAL init (with
// graceful headless degradation), boot screen, input subsystem,
// NVS settings + face engine start, home screen entry.
// Serial anchors match docs/BOOT-AND-SERIAL-CONTRACT.md §1.
// ============================================================
#include <Arduino.h>

#include "apps/app_registry.h"
#include "apps/clock_app.h"
#include "apps/settings_app.h"
#include "hal/gyro_input.h"
#include "hal/touch_input.h"
#include "os_config/device_identity.h"
#include "os_config/hardware_profile.h"
#include "os_core/os_constants.h"
#include "os_core/shell.h"
#include "ui/boot_screen.h"

using namespace shell_rt;

Shell shell_rt::shell;

void shell_rt::enterHome(uint32_t now) {
  shell.screen = Screen::HOME;
  shell.face.setAutoEmotions(shell.settings.autoEmotions);
  shell.face.setAuto(now);  // resume auto sequence on returning home
}

void shell_rt::applySettings(uint32_t now) {
  if (shell.display) shell.display->setContrast(shell.settings.contrast);
  shell.face.setAutoEmotions(shell.settings.autoEmotions);
  if (shell.power) shell.power->applySettings(shell.settings);
  (void)now;
}

void shell_rt::bootSteps4to8() {
  const device::DeviceIdentity& identity = device::instance();
  const hw::HardwareProfile& profile = hw::profile();
  char buf[96];

  // ---- 4. display HAL (degrade to headless on failure) ----
  bootLogStep(4, "display init");
  shell.display = hal::createDisplayHal();
  if (shell.display && shell.display->begin()) {
    snprintf(buf, sizeof(buf), "[BOOT] display ready: %s",  // anchor
             shell.display->info());
    bootLog(buf);
  } else {
    delete shell.display;
    shell.display = nullptr;
  }
  shell.headless = (shell.display == nullptr);
  if (shell.headless) bootLog("display init failed");  // degraded anchor

  // ---- 5. boot screen (logo + BOOT_SCREEN_TEXT) ----
  bootLogStep(5, "boot screen");
  if (!shell.headless) {
    ui::drawBootScreen(shell.display->gfx(), profile.displayWidth,
                       profile.displayHeight);
    shell.display->present();
    shell.theme = ui::resolveTheme(identity.brand->homeScreenTheme);
    if (shell.theme->invert) shell.display->setInvert(true);
    shell.display->setContrast(0xCF);
    snprintf(buf, sizeof(buf), "[BOOT] boot screen: %s (%s theme)",
             identity.brand->bootScreenText, shell.theme->id);
    bootLog(buf);
    delay(os::BOOT_SCREEN_MS);
  } else {
    bootLog("[BOOT] boot screen skipped (headless)");
  }

  // ---- 6. input subsystem (touch + optional gyro probe) ----
  bootLogStep(6, "input");
  shell.touch = new hal::TouchInput(profile);
  shell.gyro = new hal::GyroInput(profile);
  const bool touchOk = shell.touch->begin();
  if (profile.touch == hw::TouchType::NONE || profile.touchPin < 0) {
    bootLog("[BOOT] input: touch none");
  } else {
    snprintf(buf, sizeof(buf), "[BOOT] input: touch %s on GPIO%d (%s)",
             touchOk ? "ready" : "init-failed", (int)profile.touchPin,
             profile.pinStatus);
    bootLog(buf);
  }
  const bool gyroOk = shell.gyro->begin();
  snprintf(buf, sizeof(buf), "[BOOT] input: gyro %s (%s)",
           gyroOk ? "ready" : "not present (optional)", profile.gyroDriver);
  bootLog(buf);

  // ---- 7. settings (NVS) + face engine start ----
  bootLogStep(7, "settings + face engine");
  shell.store = os::createPlatformSettingsStore();
  shell.store->load(&shell.settings);

  shell.clockApp = static_cast<os::ClockApp*>(os::appByIndex(0));
  shell.settingsApp = static_cast<os::SettingsApp*>(os::appByIndex(2));
  for (uint8_t i = 0; i < os::appCount(); i++) {
    os::App* app = os::appByIndex(i);
    if (app) app->begin();
  }

  // Soft clock: seeded from build time; serial `time_set` corrects it.
  shell.clockApp->clock().begin(
      os::ClockModel::buildTimeToEpoch(__DATE__, __TIME__), millis());

  shell.power = new os::PowerManager(shell.display, shell.touch, shell.gyro);
  shell.power->begin(shell.settings, millis());

  shell.face.bind(shell.display ? &shell.display->gfx() : nullptr,
                  profile.displayWidth, profile.displayHeight);
  if (!shell.headless) {
    shell.face.start(millis());
    bootLog("[BOOT] face engine started (auto sequence)");
  } else {
    bootLog("face engine NOT started");  // degraded anchor
  }
  applySettings(millis());

  // ---- 8. home screen ----
  bootLogStep(8, "home screen");
  if (!shell.headless) enterHome(millis());
  bootLog("[BOOT] home screen ready");

  // Serial CLI wiring.
  shell.cli.begin(&Serial, &shell.face, shell.store, &shell.settings,
                  shell.display, shell.clockApp);
  shell.bootDoneAt = millis();
}

void shell_rt::runShellBoot() {
  bootSteps1to3();
  bootSteps4to8();
}
