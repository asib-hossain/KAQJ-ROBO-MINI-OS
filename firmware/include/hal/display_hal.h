// ============================================================
// display_hal.h — Display HAL abstract interface (brand-free)
//
// Face Engine and all UI draw exclusively through the Adafruit_GFX&
// returned by gfx(). Backends:
//   - Ssd1306Display : Adafruit_SSD1306 wrapper (runtime-verified baseline)
//   - Sh1106Display  : custom page-addressing driver (datasheet-derived,
//                      COMPILE-VERIFIED / HARDWARE-PENDING)
// Factory: createDisplayHal() selects the backend from the hardware
// profile; unknown driver -> nullptr (boot degrades gracefully).
// ============================================================
#pragma once

#include <stdint.h>

#include <Adafruit_GFX.h>

#include "os_config/hardware_profile.h"

namespace hal {

class DisplayHAL {
 public:
  virtual ~DisplayHAL() {}

  // Probe the bus (device must ACK the profile I2C address) then run the
  // controller init sequence. Returns false on any failure — the caller
  // converts this into the verified degraded path.
  virtual bool begin() = 0;

  // Push the framebuffer to the panel.
  virtual void present() = 0;

  // Clear the framebuffer (not the panel; call present() after).
  virtual void clear() = 0;

  // Set contrast (0..255).
  virtual void setContrast(uint8_t v) = 0;

  // Invert the whole panel (theme support, command 0xA6/0xA7).
  virtual void setInvert(bool invert) = 0;

  // Display sleep/wake (controller 0xAE/0xAF; framebuffer is preserved).
  virtual void setPower(bool on) = 0;

  // Single drawing contract for the whole OS.
  virtual Adafruit_GFX& gfx() = 0;

  // Human-readable identity used by the boot banner and `info`.
  virtual const char* info() const = 0;
};

// Factory (display_factory.cpp). Never returns a bad type: unknown
// profile display driver -> nullptr.
DisplayHAL* createDisplayHal();

}  // namespace hal
