// ============================================================
// display_sh1106.cpp — SH1106 backend implementation
//
// Framebuffer identical to the SSD1306 page format (1024 bytes,
// heap_caps_calloc) so the shared GFX drawing path behaves exactly the
// same on both controllers. Only present()'s transfer strategy differs.
// ============================================================
#include "display_sh1106.h"

#include <stdio.h>
#include <string.h>

#include <esp_heap_caps.h>

#include "oled_i2c.h"

namespace hal {

Sh1106Display::Sh1106Display(const hw::HardwareProfile& profile)
    : p_(profile), fb_(nullptr), gfx_(this, profile.displayWidth, profile.displayHeight) {}

bool Sh1106Display::begin() {
  // Bus probe first: the device must ACK at the profile address.
  if (!oledProbe(Wire, p_.i2cAddress)) return false;

  fb_ = (uint8_t*)heap_caps_calloc(1, p_.displayWidth * p_.displayHeight / 8,
                                   MALLOC_CAP_8BIT);
  if (fb_ == nullptr) return false;

  // Full init command stream (datasheet-derived values).
  oledCommand(Wire, p_.i2cAddress, 0xAE);  // display off
  oledCommand2(Wire, p_.i2cAddress, 0xD5, 0x80);  // clock divide
  oledCommand2(Wire, p_.i2cAddress, 0xA8, 0x3F);  // multiplex 1/64
  oledCommand(Wire, p_.i2cAddress, 0x40);         // display start line 0
  oledCommand2(Wire, p_.i2cAddress, 0x8D, 0x14);  // charge pump ON
                                                  // (clone contingency: 0xAD DC-DC, HW-8)
  oledCommand(Wire, p_.i2cAddress, 0x20);         // memory addressing mode:
  oledCommand(Wire, p_.i2cAddress, 0x02);         //   page mode (SH1106 has no horizontal)
  oledCommand(Wire, p_.i2cAddress, 0xA1);         // segment remap
  oledCommand(Wire, p_.i2cAddress, 0xC8);         // COM scan direction
  oledCommand2(Wire, p_.i2cAddress, 0xDA, 0x12);  // COM pins
  oledCommand2(Wire, p_.i2cAddress, 0x81, 0xCF);  // contrast
  oledCommand2(Wire, p_.i2cAddress, 0xD9, 0xF1);  // precharge
  oledCommand2(Wire, p_.i2cAddress, 0xDB, 0x35);  // VCOMH deselect (SH1106 value)
  oledCommand(Wire, p_.i2cAddress, 0xA4);         // display RAM content
  oledCommand(Wire, p_.i2cAddress, 0xA6);         // normal (non-inverted)
  oledCommand(Wire, p_.i2cAddress, 0xAF);         // display on
  return true;
}

void Sh1106Display::drawPixel(int16_t x, int16_t y, uint16_t color) {
  if (x < 0 || y < 0 || x >= (int16_t)p_.displayWidth ||
      y >= (int16_t)p_.displayHeight || fb_ == nullptr)
    return;
  const uint16_t page = y / 8;
  const uint8_t bit = 1u << (y % 8);
  uint8_t& cell = fb_[page * p_.displayWidth + x];
  if (color) cell |= bit; else cell &= (uint8_t)~bit;
}

void Sh1106Display::present() {
  if (fb_ == nullptr) return;
  for (uint8_t page = 0; page < p_.displayHeight / 8; page++) {
    oledCommand(Wire, p_.i2cAddress, 0xB0 | page);               // page address
    oledCommand(Wire, p_.i2cAddress, 0x00 | (SH1106_COL_OFFSET & 0x0F));  // col low
    oledCommand(Wire, p_.i2cAddress, 0x10 | (SH1106_COL_OFFSET >> 4));    // col high
    oledData(Wire, p_.i2cAddress, fb_ + page * p_.displayWidth,
             p_.displayWidth);
  }
}

void Sh1106Display::clear() {
  if (fb_ != nullptr) memset(fb_, 0, p_.displayWidth * p_.displayHeight / 8);
}

void Sh1106Display::setContrast(uint8_t v) {
  oledCommand2(Wire, p_.i2cAddress, 0x81, v);
}

void Sh1106Display::setInvert(bool invert) {
  oledCommand(Wire, p_.i2cAddress, invert ? 0xA7 : 0xA6);
}

void Sh1106Display::setPower(bool on) {
  oledCommand(Wire, p_.i2cAddress, on ? 0xAF : 0xAE);
}

Adafruit_GFX& Sh1106Display::gfx() { return gfx_; }

const char* Sh1106Display::info() const {
  static char buf[64];
  snprintf(buf, sizeof(buf), "%s %ux%u I2C@0x%02X (unverified)",
           "SH1106", (unsigned)p_.displayWidth, (unsigned)p_.displayHeight,
           (unsigned)p_.i2cAddress);
  return buf;
}

}  // namespace hal
