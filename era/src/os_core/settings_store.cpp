// ============================================================
// settings_store.cpp — settings defaults + memory backend
// ============================================================
#include "os_core/settings_store.h"

#include "os_config/hardware_profile.h"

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
  // Factory audio volume: the hardware profile's audio.volume field
  // (0.6.4: this is what BOOT-AND-SERIAL-CONTRACT.md always documented,
  // but the value used to be hardcoded 50 — the passive-buzzer profile
  // could never boot at its intended full symmetric drive and its
  // default ended up near-silent). A device that already saved a
  // volume keeps its stored value; last writer wins.
  s.volume = hw::profile().audioVolume;
  if (s.volume > 100) s.volume = 100;
  s.gameSounds = true;  // in-game feedback cues on by default
  s.facePackIndex = 0;  // resting face = "Default" (the only engine)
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
constexpr const char* KEY_INIT = "init";      // first-boot marker
constexpr const char* KEY_CONTRAST = "contrast";
constexpr const char* KEY_SLEEP_IDX = "sleepidx";
// KEY_AUTO ("autoemo") and KEY_PACKEN ("packen") are no longer read or
// written (0.6.3: the auto-sequence toggle and the pack-enable toggle
// belonged to the removed original Era face engine). Stale keys left
// in NVS by 0.6.x firmware are harmless and simply ignored.
constexpr const char* KEY_VOLUME = "volume";
constexpr const char* KEY_GAMESFX = "gamesfx";
constexpr const char* KEY_PACKIDX = "packidx";  // resting expression

// Write the factory defaults + the init marker (first-boot resolution:
// the namespace and all keys exist afterwards, so later read-only opens
// and key reads can never hit NVS NOT_FOUND).
void writeDefaults(Preferences& prefs) {
  const OsSettings def = defaultSettings();
  prefs.putUChar(KEY_CONTRAST, def.contrast);
  prefs.putUChar(KEY_SLEEP_IDX, (uint8_t)def.sleepTimeout);
  prefs.putUChar(KEY_VOLUME, def.volume);
  prefs.putBool(KEY_GAMESFX, def.gameSounds);
  prefs.putUChar(KEY_PACKIDX, def.facePackIndex);
  prefs.putBool(KEY_INIT, true);
}
}  // namespace

class NvsSettingsStore : public SettingsStore {
 public:
  bool load(OsSettings* out) override {
    Preferences prefs;
    if (!prefs.begin(NVS_NS, true)) {
      // First boot on fresh flash: the namespace does not exist yet, so
      // the read-only open fails (the NVS NOT_FOUND path). Create it in
      // read-write mode and persist the factory defaults ONCE; boot
      // continues immediately with defaults either way (never fatal).
      *out = defaultSettings();
      if (prefs.begin(NVS_NS, false)) {
        writeDefaults(prefs);
        prefs.end();
      }
      return false;  // false = defaults, nothing was restored
    }

    *out = defaultSettings();
    const bool initialized = prefs.isKey(KEY_INIT);
    out->contrast = prefs.getUChar(KEY_CONTRAST, out->contrast);
    out->sleepTimeout =
        (SleepTimeout)prefs.getUChar(KEY_SLEEP_IDX, (uint8_t)out->sleepTimeout);
    if ((uint8_t)out->sleepTimeout >= (uint8_t)SleepTimeout::COUNT)
      out->sleepTimeout = SleepTimeout::OFF;
    out->volume = prefs.getUChar(KEY_VOLUME, out->volume);
    if (out->volume > 100) out->volume = defaultSettings().volume;
    out->gameSounds = prefs.getBool(KEY_GAMESFX, out->gameSounds);
    // Face pack resting expression: absent keys (pre-0.5.0 namespaces)
    // fall back to the default ("Default", index 0) — upgrades never
    // lose a valid face. 0.6.3: the old packen/autoemo flags are no
    // longer read (the pack is the only engine, always on).
    out->facePackIndex = prefs.getUChar(KEY_PACKIDX, out->facePackIndex);
    if (!initialized) {
      // Legacy/partial namespace: backfill defaults + marker, then
      // report first boot (defaults were not restored from storage).
      writeDefaults(prefs);
    }
    prefs.end();
    return initialized;
  }

  bool save(const OsSettings& s) override {
    Preferences prefs;
    if (!prefs.begin(NVS_NS, false)) return false;
    prefs.putUChar(KEY_CONTRAST, s.contrast);
    prefs.putUChar(KEY_SLEEP_IDX, (uint8_t)s.sleepTimeout);
    prefs.putUChar(KEY_VOLUME, s.volume);
    prefs.putBool(KEY_GAMESFX, s.gameSounds);
    prefs.putUChar(KEY_PACKIDX, s.facePackIndex);
    prefs.putBool(KEY_INIT, true);
    prefs.end();
    return true;
  }

  const char* backend() const override { return "nvs"; }
};

SettingsStore* createPlatformSettingsStore() { return new NvsSettingsStore(); }

}  // namespace os

#endif  // OS_HOST_TEST
