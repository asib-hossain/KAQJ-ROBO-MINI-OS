// ============================================================
// settings_app.cpp — settings application
//
// Touch-only navigation (the one-sensor fix): TAP moves the selection
// down (wrap-around), MEDIUM_HOLD adjusts the selected item, LONG_HOLD
// returns to the menu (shell), UP/DOWN stay wired for gyro profiles.
// Every option is reachable; contrast changes apply only while the
// Contrast row is selected and adjusted. Values wrap so nothing gets
// stuck at a boundary.
//
// Items: Contrast, Sleep timeout, Volume, Game sfx, About.
// 0.6.3: the "Auto emotions" row was removed with the original Era
// face engine (it toggled the old auto-emotion sequence).
// The About page renders the DEVICE IDENTITY (brand, model, device
// name, device id, board, firmware version) — read from the identity
// modules, never hardcoded. Values persist to the local NVS
// (SettingsStore) — no cloud, no network.
// ============================================================
#include "apps/settings_app.h"

#include <stdio.h>

#include "os_config/device_identity.h"
#include "os_config/hardware_profile.h"
#include "os_core/os_constants.h"
#include "ui/list_view.h"
#include "ui/theme.h"

namespace os {

const char* SettingsModel::label(SettingsItem item) {
  switch (item) {
    case SettingsItem::CONTRAST: return "Contrast";
    case SettingsItem::SLEEP_TIMEOUT: return "Sleep";
    case SettingsItem::VOLUME: return "Volume";
    case SettingsItem::GAME_SFX: return "Game sfx";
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
  // Adjust the SELECTED item only. dir is +1 today (single sensor has
  // no decrement gesture); values wrap so every value stays reachable.
  dirty_ = true;
  switch (model_.current()) {
    case SettingsItem::CONTRAST: {
      int v = (int)settings_.contrast + dir * 16;
      if (v < 0) v += 256;
      if (v > 255) v -= 256;
      settings_.contrast = (uint8_t)v;
      break;
    }
    case SettingsItem::SLEEP_TIMEOUT: {
      int v = (int)settings_.sleepTimeout + dir;
      if (v < 0) v = (int)SleepTimeout::COUNT - 1;
      if (v >= (int)SleepTimeout::COUNT) v = 0;
      settings_.sleepTimeout = (SleepTimeout)v;
      break;
    }
    case SettingsItem::VOLUME: {
      int v = (int)settings_.volume + dir * 10;
      if (v < 0) v += 110;   // 0 -> wrap to 100
      if (v > 100) v -= 110;  // 100 -> wrap to 0
      settings_.volume = (uint8_t)v;
      break;
    }
    case SettingsItem::GAME_SFX:
      settings_.gameSounds = !settings_.gameSounds;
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
    case hal::InputEvent::UP:
      aboutPage_ = false;
      model_.prev();
      break;
    case hal::InputEvent::DOWN:
      aboutPage_ = false;
      model_.next();
      break;
    case hal::InputEvent::TAP:
      // Navigation: advance to the next item (wrap). Also closes the
      // About page. The first option can no longer capture all events.
      aboutPage_ = false;
      model_.next();
      break;
    case hal::InputEvent::MEDIUM_HOLD:
      // Adjustment gesture: applies to the selected item only. On the
      // About row it toggles the About page instead.
      if (model_.current() == SettingsItem::ABOUT) {
        aboutPage_ = !aboutPage_;
      } else if (!aboutPage_) {
        adjust(+1);
      } else {
        aboutPage_ = false;
      }
      break;
    default:
      break;  // LONG_HOLD = back to menu (shell), PRESS ignored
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

  // ---- Settings list (scrolling, with live value column) ----
  char values[(uint8_t)SettingsItem::COUNT][14];
  ui::ListViewRow rows[(uint8_t)SettingsItem::COUNT];
  for (uint8_t i = 0; i < (uint8_t)SettingsItem::COUNT; i++) {
    const SettingsItem item = (SettingsItem)i;
    rows[i].label = SettingsModel::label(item);
    switch (item) {
      case SettingsItem::CONTRAST:
        snprintf(values[i], sizeof(values[i]), "%u", (unsigned)settings_.contrast);
        break;
      case SettingsItem::SLEEP_TIMEOUT: {
        const uint32_t s = sleepTimeoutSeconds(settings_.sleepTimeout);
        if (s == 0)
          snprintf(values[i], sizeof(values[i]), "off");
        else
          snprintf(values[i], sizeof(values[i]), "%us", (unsigned)s);
        break;
      }
      case SettingsItem::VOLUME:
        snprintf(values[i], sizeof(values[i]), "%u%%", (unsigned)settings_.volume);
        break;
      case SettingsItem::GAME_SFX:
        snprintf(values[i], sizeof(values[i]), "%s",
                 settings_.gameSounds ? "on" : "off");
        break;
      default:
        snprintf(values[i], sizeof(values[i]), "info");
        break;
    }
    rows[i].value = values[i];
  }
  // Gesture hint (fits 128 px at size 1).
  ui::drawListView(gfx, (uint8_t)gfx.width(), (uint8_t)gfx.height(),
                   "Settings", rows, (uint8_t)SettingsItem::COUNT,
                   (uint8_t)model_.current(), "tap next - hold adj");
}

}  // namespace os
