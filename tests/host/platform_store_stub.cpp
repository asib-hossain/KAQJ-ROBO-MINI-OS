// ============================================================
// platform_store_stub.cpp — host-test stand-in for the ESP-only
// NVS settings-store factory. settings_store.cpp excludes its NVS
// backend from host builds (OS_HOST_TEST); the app registry needs a
// store instance, so host tests get the in-RAM implementation.
// ============================================================
#include "os_core/settings_store.h"

namespace os {

SettingsStore* createPlatformSettingsStore() { return new MemorySettingsStore(); }

}  // namespace os
