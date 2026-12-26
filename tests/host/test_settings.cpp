// ============================================================
// test_settings.cpp — settings defaults + memory store roundtrip
// ============================================================
#include "os_core/settings_store.h"

#include "test_main.h"

using namespace os;

void run_settings_tests() {
  // ---- factory defaults ----
  const OsSettings def = defaultSettings();
  CHECK(def.contrast == 0xCF);
  CHECK(def.sleepTimeout == SleepTimeout::OFF);
  CHECK(def.autoEmotions == true);

  // ---- timeout mapping ----
  CHECK(sleepTimeoutSeconds(SleepTimeout::OFF) == 0);
  CHECK(sleepTimeoutSeconds(SleepTimeout::S30) == 30);
  CHECK(sleepTimeoutSeconds(SleepTimeout::S60) == 60);
  CHECK(sleepTimeoutSeconds(SleepTimeout::S120) == 120);

  // ---- memory store: first load returns defaults ----
  MemorySettingsStore store;
  OsSettings s{};
  const bool hadStored = store.load(&s);
  CHECK(!hadStored);
  CHECK(s.contrast == 0xCF);

  // ---- roundtrip ----
  s.contrast = 0x80;
  s.sleepTimeout = SleepTimeout::S60;
  s.autoEmotions = false;
  CHECK(store.save(s));
  OsSettings loaded{};
  const bool ok = store.load(&loaded);
  CHECK(ok);
  CHECK(loaded.contrast == 0x80);
  CHECK(loaded.sleepTimeout == SleepTimeout::S60);
  CHECK(loaded.autoEmotions == false);
}
