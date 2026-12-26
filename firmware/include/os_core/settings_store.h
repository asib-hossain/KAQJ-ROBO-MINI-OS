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
  bool autoEmotions;                      // home face auto sequence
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
