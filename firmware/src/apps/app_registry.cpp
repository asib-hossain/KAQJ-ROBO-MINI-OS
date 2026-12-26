// ============================================================
// app_registry.cpp — application registry
//
// Adding an app for a future milestone = one instance + one row here.
// ============================================================
#include "apps/app_registry.h"

#include "apps/clock_app.h"
#include "apps/game_app.h"
#include "apps/settings_app.h"
#include "os_core/settings_store.h"

namespace os {

namespace {

// Owned static instances; SettingsApp borrows the platform store.
SettingsStore* platformStore() { return createPlatformSettingsStore(); }

struct AppSlots {
  ClockApp clock;
  GameApp game;
  SettingsApp settings{platformStore()};
};

AppSlots& slots() {
  static AppSlots s;
  return s;
}

}  // namespace

App* appByIndex(uint8_t index) {
  switch (index) {
    case 0: return &slots().clock;
    case 1: return &slots().game;
    case 2: return &slots().settings;
    default: return nullptr;
  }
}

uint8_t appCount() { return 3; }

}  // namespace os
