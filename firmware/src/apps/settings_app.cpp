// ============================================================
// settings_app.cpp — settings application
//
// Items: Contrast, Sleep timeout, Auto emotions, About.
// The About page renders the DEVICE IDENTITY (brand, model, device
// name, device id, board, display, firmware version) — read from the
// identity modules, never hardcoded. Values persist to the local NVS
// (SettingsStore) — no cloud, no network.
// ============================================================
#include "apps/settings_app.h"

#include <stdio.h>

#include "os_config/device_identity.h"
#include "os_config/hardware_profile.h"
#include "os_core/os_constants.h"
#include "ui/theme.h"

namespace os {

const char* SettingsModel::label(SettingsItem item) {
  switch (item) {
    case SettingsItem::CONTRAST: return "Contrast";
    case SettingsItem::SLEEP_TIMEOUT: return "Sleep";
    case SettingsItem::AUTO_EMOTIONS: return "Auto emotions";
    case SettingsItem::ABOUT: return "About";
    case SettingsItem::COUNT: return "?";
  }
  return "?";
}

void SettingsApp::begin() {
  model_.reset();
  aboutPage_ = false;
  dirty_ = false;
}

void SettingsApp::setSettings(const OsSettings& s) {
  settings_ = s;
  dirty_ = false;
}

void SettingsApp::adjust(int8_t dir) {
  dirty_ = true;
  switch (model_.current()) {
    case SettingsItem::CONTRAST: {
      int v = (int)settings_.contrast + dir * 16;
      if (v < 0) v = 0;
      if (v > 255) v = 255;
      settings_.contrast = (uint8_t)v;
      break;
    }
    case SettingsItem::SLEEP_TIMEOUT: {
      int v = (int)settings_.sleepTimeout + dir;
      if (v < 0) v = 0;
      if (v >= (int)SleepTimeout::COUNT) v = (int)SleepTimeout::COUNT - 1;
      settings_.sleepTimeout = (SleepTimeout)v;
      break;
    }
    case SettingsItem::AUTO_EMOTIONS:
      settings_.autoEmotions = !settings_.autoEmotions;
      break;
    case SettingsItem::ABOUT:
      break;
    case SettingsItem::COUNT:
      break;
  }
}

void SettingsApp::update(uint32_t now, hal::InputEvent ev) {
  (void)now;
  switch (ev) {
    case hal::InputEvent::UP: aboutPage_ = false; model_.prev(); break;
    case hal::InputEvent::DOWN: aboutPage_ = false; model_.next(); break;
    case hal::InputEvent::TAP:
      if (model_.current() == SettingsItem::ABOUT) {
        aboutPage_ = !aboutPage_;  // TAP toggles the About page
      } else {
        adjust(+1);
      }
      break;
    default:
      break;
  }
}

void SettingsApp::draw(Adafruit_GFX& gfx) {
  gfx.fillScreen(0);
  gfx.setTextWrap(false);
  gfx.setTextSize(1);

  if (aboutPage_) {
    // ---- About page: full device identity ----
    const device::DeviceIdentity& d = device::instance();
    const hw::HardwareProfile& p = hw::profile();
    char line[28];

    gfx.setCursor(2, 2);
    gfx.print(d.osName);

    gfx.setCursor(2, 12);
    snprintf(line, sizeof(line), "brand: %s", d.brand->brandName);
    gfx.print(line);

    gfx.setCursor(2, 21);
    snprintf(line, sizeof(line), "model: %s", d.brand->robotModelName);
    gfx.print(line);

    gfx.setCursor(2, 30);
    snprintf(line, sizeof(line), "device: %s", d.brand->deviceName);
    gfx.print(line);

    gfx.setCursor(2, 39);
    snprintf(line, sizeof(line), "id: %s", d.deviceId);
    gfx.print(line);

    gfx.setCursor(2, 48);
    snprintf(line, sizeof(line), "%s v%s", p.boardId, os::FIRMWARE_VERSION);
    gfx.print(line);
    return;
  }

  // ---- Settings list ----
  char line[28];
  gfx.setCursor(2, 2);
  gfx.print("Settings");

  for (uint8_t i = 0; i < (uint8_t)SettingsItem::COUNT; i++) {
    const SettingsItem item = (SettingsItem)i;
    const int y = 12 + i * 11;
    if (item == model_.current()) {
      gfx.fillRect(0, y - 1, gfx.width(), 10, 1);
      gfx.setTextColor(0, 1);
    } else {
      gfx.setTextColor(1);
    }
    gfx.setCursor(3, y);
    snprintf(line, sizeof(line), "%s", SettingsModel::label(item));
    gfx.print(line);

    const int vw = 50;
    switch (item) {
      case SettingsItem::CONTRAST:
        snprintf(line, sizeof(line), "%u", (unsigned)settings_.contrast);
        break;
      case SettingsItem::SLEEP_TIMEOUT: {
        const uint32_t s = sleepTimeoutSeconds(settings_.sleepTimeout);
        if (s == 0)
          snprintf(line, sizeof(line), "off");
        else
          snprintf(line, sizeof(line), "%us", (unsigned)s);
        break;
      }
      case SettingsItem::AUTO_EMOTIONS:
        snprintf(line, sizeof(line), "%s",
                 settings_.autoEmotions ? "on" : "off");
        break;
      default:
        snprintf(line, sizeof(line), "info");
        break;
    }
    gfx.setCursor(gfx.width() - vw, y);
    gfx.print(line);
  }
  gfx.setTextColor(1);
}

}  // namespace os
