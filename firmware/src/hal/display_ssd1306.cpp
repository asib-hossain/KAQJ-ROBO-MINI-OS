// ============================================================
// display_ssd1306.cpp — SSD1306 backend implementation
//
// Wraps Adafruit_SSD1306 (pinned 2.5.x line) exactly like the
// simulation-verified test-005/006 sketches: same constructor shape,
// same begin() call, same display() present path. The bus probe runs
// first so a missing panel degrades instead of hanging.
// ============================================================
#include "display_ssd1306.h"

#include <stdio.h>

#include "oled_i2c.h"

namespace hal {

Ssd1306Display::Ssd1306Display(const hw::HardwareProfile& profile)
    : p_(profile),
      display_(profile.displayWidth, profile.displayHeight, &Wire, -1) {}

bool Ssd1306Display::begin() {
  // Bus probe first: the device must ACK at the profile address.
  if (!oledProbe(Wire, p_.i2cAddress)) return false;
  return display_.begin(SSD1306_SWITCHCAPVCC, p_.i2cAddress);
}

void Ssd1306Display::present() { display_.display(); }

void Ssd1306Display::clear() { display_.clearDisplay(); }

void Ssd1306Display::setContrast(uint8_t v) {
  display_.ssd1306_command(SSD1306_SETCONTRAST);
  display_.ssd1306_command(v);
}

void Ssd1306Display::setInvert(bool invert) { display_.invertDisplay(invert); }

void Ssd1306Display::setPower(bool on) {
  display_.ssd1306_command(on ? SSD1306_DISPLAYON : SSD1306_DISPLAYOFF);
}

Adafruit_GFX& Ssd1306Display::gfx() { return display_; }

const char* Ssd1306Display::info() const {
  static char buf[48];
  snprintf(buf, sizeof(buf), "%s %ux%u I2C@0x%02X", "SSD1306",
           (unsigned)p_.displayWidth, (unsigned)p_.displayHeight,
           (unsigned)p_.i2cAddress);
  return buf;
}

}  // namespace hal
