// ============================================================
// display_ssd1306.h — SSD1306 backend (Adafruit_SSD1306 wrapper)
//
// Runtime-verified baseline path (Wokwi, tests 005/006 lineage).
// STATUS: SIMULATION-VERIFIED; physical pending (HW-*).
// ============================================================
#pragma once

#include <Adafruit_SSD1306.h>

#include "hal/display_hal.h"

namespace hal {

class Ssd1306Display : public DisplayHAL {
 public:
  explicit Ssd1306Display(const hw::HardwareProfile& profile);
  bool begin() override;
  void present() override;
  void clear() override;
  void setContrast(uint8_t v) override;
  void setInvert(bool invert) override;
  void setPower(bool on) override;
  Adafruit_GFX& gfx() override;
  const char* info() const override;

 private:
  hw::HardwareProfile p_;
  Adafruit_SSD1306 display_;
};

}  // namespace hal
