// ============================================================
// settings_app.h — settings application
// ============================================================
#pragma once

#include <Adafruit_GFX.h>

#include "apps/app.h"
#include "os_core/settings_store.h"

namespace os {

enum class SettingsItem : uint8_t {
  CONTRAST = 0,
  SLEEP_TIMEOUT,
  VOLUME,
  GAME_SFX,
  ABOUT,
  COUNT
};

// Settings UI logic (pure): TAP moves the selection to the next item
// (wrap-around — every option is reachable on touch-only hardware),
// MEDIUM_HOLD adjusts ONLY the selected item, UP/DOWN move the item on
// gyro profiles (0.7.0 gyro list navigation: the shell routes tilts
// here while the list is the active screen), HOLD exits (handled by
// the shell). Host-testable.
class SettingsModel {
 public:
  void reset() { item_ = SettingsItem::CONTRAST; }
  void next() { item_ = (SettingsItem)(((uint8_t)item_ + 1) % (uint8_t)SettingsItem::COUNT); }
  void prev() {
    item_ = (SettingsItem)(((uint8_t)item_ + (uint8_t)SettingsItem::COUNT - 1) %
                           (uint8_t)SettingsItem::COUNT);
  }
  SettingsItem current() const { return item_; }
  static const char* label(SettingsItem item);

 private:
  SettingsItem item_ = SettingsItem::CONTRAST;
};

class SettingsApp : public App {
 public:
  SettingsApp(SettingsStore* store) : store_(store) {}
  const char* id() const override { return "settings"; }
  const char* title() const override { return "Settings"; }
  void begin() override;
  void update(uint32_t now, hal::InputEvent ev) override;
  void draw(Adafruit_GFX& gfx) override;

  // 0.7.0 gyro list navigation: the settings list is the app's primary
  // screen and always selectable. update() already maps UP = previous
  // item / DOWN = next item (selection only — a tilt never adjusts a
  // value); tilting while the About page is open closes it and moves
  // the selection, the same behavior the UP/DOWN cases already define.
  bool acceptsGyroNav() const override { return true; }

  bool dirty() const { return dirty_; }          // shell persists + applies
  const OsSettings& settings() const { return settings_; }
  void setSettings(const OsSettings& s);         // shell loads current values
  const SettingsModel& model() const { return model_; }
  bool aboutPage() const { return aboutPage_; }

 private:
  void adjust(int8_t dir);                       // adjust current item only
  SettingsStore* store_;
  OsSettings settings_{};
  SettingsModel model_;
  bool dirty_;
  bool aboutPage_;
};

}  // namespace os
