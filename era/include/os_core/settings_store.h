// ============================================================
// settings_store.h — persisted OS settings
//
// Stored in the device's local NVS (flash) — no cloud, no network.
// MemorySettingsStore is the host-testable in-RAM implementation.
// ============================================================
#pragma once

#include <stdint.h>

namespace os {

enum class SleepTimeout : uint8_t {
  OFF = 0,
  S30 = 1,
  S60 = 2,
  S120 = 3,
  COUNT
};

struct OsSettings {
  uint8_t contrast;                       // 0..255
  SleepTimeout sleepTimeout;              // auto-sleep idle timeout
  uint8_t volume;                         // audio volume 0..100 (PWM duty)
  bool gameSounds;                        // in-game feedback cues on/off
  // Dasai Mochi face pack (0.5.0). 0.6.3 SINGLE FACE ENGINE: the pack
  // IS the face — there is no enable flag and no original-face option
  // anymore. facePackIndex (0..24) selects the RESTING expression
  // among the approved 25; consumers clamp it against
  // facepack::DASAI_EXPRESSION_COUNT.
  uint8_t facePackIndex;                  // 0..24, expression order
};

// Seconds for each SleepTimeout slot (0 = disabled).
uint32_t sleepTimeoutSeconds(SleepTimeout t);

// Factory defaults (contrast matches the verified panel init value).
OsSettings defaultSettings();

class SettingsStore {
 public:
  virtual ~SettingsStore() {}
  virtual bool load(OsSettings* out) = 0;
  virtual bool save(const OsSettings& s) = 0;
  virtual const char* backend() const = 0;
};

// Platform factory: ESP builds return the NVS-backed store. The symbol
// exists only in firmware builds (host tests use MemorySettingsStore).
SettingsStore* createPlatformSettingsStore();

// In-memory implementation (host tests; also used as NVS fallback).
class MemorySettingsStore : public SettingsStore {
 public:
  bool load(OsSettings* out) override;
  bool save(const OsSettings& s) override;
  const char* backend() const override { return "memory"; }

 private:
  bool valid_ = false;
  OsSettings stored_{};
};

}  // namespace os
