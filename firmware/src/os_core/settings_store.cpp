// ============================================================
// settings_store.cpp — settings defaults + memory backend
// ============================================================
#include "os_core/settings_store.h"

namespace os {

uint32_t sleepTimeoutSeconds(SleepTimeout t) {
  switch (t) {
    case SleepTimeout::S30: return 30;
    case SleepTimeout::S60: return 60;
    case SleepTimeout::S120: return 120;
    case SleepTimeout::OFF:
    case SleepTimeout::COUNT:
      return 0;
  }
  return 0;
}

OsSettings defaultSettings() {
  OsSettings s{};
  s.contrast = 0xCF;  // matches the verified init value
  s.sleepTimeout = SleepTimeout::OFF;
  s.autoEmotions = true;
  return s;
}

bool MemorySettingsStore::load(OsSettings* out) {
  if (!valid_) {
    *out = defaultSettings();
    return false;  // no stored values yet
  }
  *out = stored_;
  return true;
}

bool MemorySettingsStore::save(const OsSettings& s) {
  stored_ = s;
  valid_ = true;
  return true;
}

}  // namespace os

// ============================================================
// NVS backend (ESP-only; excluded from host tests)
// ============================================================
#ifndef OS_HOST_TEST

#include <Preferences.h>

namespace os {

namespace {
constexpr const char* NVS_NS = "os-settings";
constexpr const char* KEY_CONTRAST = "contrast";
constexpr const char* KEY_SLEEP_IDX = "sleepidx";
constexpr const char* KEY_AUTO = "autoemo";
}  // namespace

class NvsSettingsStore : public SettingsStore {
 public:
  bool load(OsSettings* out) override {
    Preferences prefs;
    if (!prefs.begin(NVS_NS, true)) {
      *out = defaultSettings();
      return false;
    }
    *out = defaultSettings();
    out->contrast = prefs.getUChar(KEY_CONTRAST, out->contrast);
    out->sleepTimeout =
        (SleepTimeout)prefs.getUChar(KEY_SLEEP_IDX, (uint8_t)out->sleepTimeout);
    if ((uint8_t)out->sleepTimeout >= (uint8_t)SleepTimeout::COUNT)
      out->sleepTimeout = SleepTimeout::OFF;
    out->autoEmotions = prefs.getBool(KEY_AUTO, out->autoEmotions);
    prefs.end();
    return true;
  }

  bool save(const OsSettings& s) override {
    Preferences prefs;
    if (!prefs.begin(NVS_NS, false)) return false;
    prefs.putUChar(KEY_CONTRAST, s.contrast);
    prefs.putUChar(KEY_SLEEP_IDX, (uint8_t)s.sleepTimeout);
    prefs.putBool(KEY_AUTO, s.autoEmotions);
    prefs.end();
    return true;
  }

  const char* backend() const override { return "nvs"; }
};

SettingsStore* createPlatformSettingsStore() { return new NvsSettingsStore(); }

}  // namespace os

#endif  // OS_HOST_TEST
