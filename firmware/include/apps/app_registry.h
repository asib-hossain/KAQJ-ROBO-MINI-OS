// ============================================================
// app_registry.h — application registry (brand-free)
// ============================================================
#pragma once

#include <stdint.h>

#include "apps/app.h"

namespace os {

// Returns the registered app by menu-slot index (0..2: clock, game,
// settings) or nullptr for slots the shell handles itself.
App* appByIndex(uint8_t index);
uint8_t appCount();

}  // namespace os
