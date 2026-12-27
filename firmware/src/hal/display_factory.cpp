// ============================================================
// display_factory.cpp — backend selection from the hardware profile
//
// Factory pattern: the OS core never names a concrete display class.
// An unknown driver returns nullptr and boot degrades gracefully
// (headless mode with serial heartbeat) instead of failing hard.
// ============================================================
#include "hal/display_hal.h"

#include "display_ssd1306.h"
#include "display_sh1106.h"

namespace hal {

DisplayHAL* createDisplayHal() {
  const hw::HardwareProfile& p = hw::profile();
  switch (p.display) {
    case hw::DisplayDriver::SSD1306:
      return new Ssd1306Display(p);
    case hw::DisplayDriver::SH1106:
      return new Sh1106Display(p);
  }
  return nullptr;
}

}  // namespace hal
