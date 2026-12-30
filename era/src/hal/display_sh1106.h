// ============================================================
// display_sh1106.h — SH1106 backend (custom page-addressing driver)
//
// STATUS: COMPILE-VERIFIED / HARDWARE-PENDING. All controller values
// below are DATASHEET-DERIVED; Wokwi has no SH1106 part, so runtime
// proof is only possible on physical hardware (HW-8 bring-up). The
// info() string carries an explicit "(unverified)" marker until a
// hardware PASS — do not remove it before that evidence exists.
//
// Controller specifics (SH1106 vs SSD1306):
//   - RAM is 132x64; visible columns are RAM columns 2..129
//     -> +2 column offset before every page transfer
//   - page addressing only (no horizontal mode): 0xB0|page,
//     column low 0x00|n, column high 0x10|n
//   - VCOMH deselect 0xDB 0x35
//   - charge pump 0x8D 0x14 (some clone panels use DC-DC 0xAD —
//     hardware bring-up contingency, NOT a code change in advance)
// ============================================================
#pragma once

#include <Adafruit_GFX.h>

#include "hal/display_hal.h"

namespace hal {

class Sh1106Display : public DisplayHAL {
 public:
  explicit Sh1106Display(const hw::HardwareProfile& profile);
  bool begin() override;
  void present() override;
  void clear() override;
  void setContrast(uint8_t v) override;
  void setInvert(bool invert) override;
  void setPower(bool on) override;
  Adafruit_GFX& gfx() override;
  const char* info() const override;

 private:
  void drawPixel(int16_t x, int16_t y, uint16_t color);

  hw::HardwareProfile p_;
  // Local GFX surface: forwards pixels into our page-format framebuffer.
  class Gfx : public Adafruit_GFX {
   public:
    explicit Gfx(Sh1106Display* owner, uint8_t w, uint8_t h)
        : Adafruit_GFX(w, h), owner_(owner) {}
    void drawPixel(int16_t x, int16_t y, uint16_t color) override {
      owner_->drawPixel(x, y, color);
    }

   private:
    Sh1106Display* owner_;
  };

  static constexpr uint8_t SH1106_COL_OFFSET = 2;  // RAM cols 2..129

  uint8_t* fb_;  // 1024 bytes, page format (width * height/8)
  Gfx gfx_;
};

}  // namespace hal
