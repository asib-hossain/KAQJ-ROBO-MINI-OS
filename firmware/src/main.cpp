// ============================================================
// main.cpp — M1 OS shell: input routing, rendering, main loop
//
// Boots via runShellBoot() (os_core/boot_sequence.cpp), then runs the
// screen state machine. Brand-facing strings come exclusively from the
// identity modules; the shell contains no brand literals.
// ============================================================
#include <Arduino.h>

#include "apps/app_registry.h"
#include "os_config/device_identity.h"
#include "os_config/hardware_profile.h"
#include "os_core/shell.h"
#include "ui/main_menu.h"

using namespace shell_rt;

namespace {

// ---------------- input routing ----------------
void handleInput(uint32_t now) {
  if (shell.power->state() == os::PowerState::SLEEPING) return;

  const hal::InputEvent ev = shell.touch->poll(now);

  if (shell.screen == Screen::HOME) {
    // Home face: TAP = happy reaction (test-005 behavior), HOLD = menu.
    if (ev == hal::InputEvent::TAP) {
      shell.face.reactHappy(now);
    } else if (ev == hal::InputEvent::HOLD) {
      shell.menu.reset();
      shell.screen = Screen::MENU;
    } else if (shell.gyro->ready() &&
               shell.gyro->poll(now) != hal::InputEvent::NONE) {
      shell.menu.reset();
      shell.screen = Screen::MENU;
    }
    return;
  }

  if (shell.screen == Screen::MENU) {
    if (ev == hal::InputEvent::TAP) {
      shell.menu.next();
    } else if (ev == hal::InputEvent::HOLD) {
      switch (shell.menu.current()) {
        case os::MenuItem::FACE:
          enterHome(now);
          break;
        case os::MenuItem::CLOCK:
        case os::MenuItem::GAME:
        case os::MenuItem::SETTINGS: {
          shell.activeApp = shell.menu.index();
          os::App* app = os::appByIndex(shell.activeApp);
          if (app) app->begin();
          if (shell.activeApp == 2)
            shell.settingsApp->setSettings(shell.settings);
          shell.screen = Screen::APP;
          break;
        }
        case os::MenuItem::SLEEP:
          shell.power->sleep(now);
          break;
        case os::MenuItem::COUNT:
          break;
      }
    } else if (shell.gyro->ready()) {
      const hal::InputEvent gev = shell.gyro->poll(now);
      if (gev == hal::InputEvent::UP) shell.menu.prev();
      else if (gev == hal::InputEvent::DOWN) shell.menu.next();
    }
    return;
  }

  // APP screen: TAP goes to the app; HOLD exits to the menu.
  os::App* app = os::appByIndex(shell.activeApp);
  if (app == nullptr) {
    shell.screen = Screen::MENU;
    return;
  }
  if (ev == hal::InputEvent::HOLD) {
    shell.screen = Screen::MENU;
    return;
  }
  if (shell.gyro->ready()) shell.gyro->poll(now);
  app->update(now, ev);
  if (shell.activeApp == 2 && shell.settingsApp->dirty()) {
    shell.store->save(shell.settingsApp->settings());
    shell.settings = shell.settingsApp->settings();
    applySettings(now);
    shell.settingsApp->setSettings(shell.settings);  // clear dirty flag
  }
}

// ---------------- rendering ----------------
void render(uint32_t now) {
  if (shell.headless) return;
  if (shell.power->state() == os::PowerState::SLEEPING) return;

  switch (shell.screen) {
    case Screen::HOME:
      shell.face.tick(now);
      if (shell.theme && shell.theme->showFooter) {
        // Footer: device name from the identity module (brand-safe).
        Adafruit_GFX& g = shell.display->gfx();
        g.setTextSize(1);
        g.setTextColor(1);
        g.setCursor(2, g.height() - 8);
        g.print(device::instance().brand->deviceName);
      }
      shell.display->present();
      break;
    case Screen::MENU:
      ui::drawMainMenu(shell.display->gfx(), hw::profile().displayWidth,
                       hw::profile().displayHeight, device::instance(),
                       shell.menu);
      shell.display->present();
      break;
    case Screen::APP: {
      os::App* app = os::appByIndex(shell.activeApp);
      if (app) {
        app->draw(shell.display->gfx());
        shell.display->present();
      }
      break;
    }
  }
}

// ---------------- degraded headless heartbeat ----------------
void headlessHeartbeat(uint32_t now) {
  if (!shell.headless) return;
  if (now - shell.lastHeartbeat >= 2000) {  // 2 s heartbeat (verified path)
    shell.lastHeartbeat = now;
    Serial.println("[BOOT] heartbeat: headless mode, serial commands active");
  }
}

}  // namespace

void setup() { runShellBoot(); }

void loop() {
  const uint32_t now = millis();

  // Serial first: bytes also count as activity for wake/idle logic.
  shell.cli.poll(now);
  shell.power->serialActivity = shell.cli.sawSerialActivity();
  shell.cli.clearActivity();

  const bool woke = shell.power->tick(now);
  if (woke) enterHome(now);

  // CLI screen requests: face commands make the face visible again.
  if (shell.cli.request() == os::CliRequest::GO_HOME) {
    if (shell.screen != Screen::HOME) enterHome(now);
    shell.cli.clearRequest();
  }

  handleInput(now);
  render(now);
  headlessHeartbeat(now);
}
