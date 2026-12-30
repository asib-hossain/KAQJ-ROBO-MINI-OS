// ============================================================
// app_registry.h — application registry (brand-free)
// ============================================================
#pragma once

#include <stdint.h>

#include "apps/app.h"

namespace os {

// Returns the registered app by menu-slot index (0 clock, 1 legacy
// game, 2 settings, 3 sound test, 4 games hub, 5 timer, 6 website) or
// nullptr for unknown slots. 0.6.4: the FacesApp slot (7) was removed
// with the duplicate face menu rows.
App* appByIndex(uint8_t index);
uint8_t appCount();

}  // namespace os
