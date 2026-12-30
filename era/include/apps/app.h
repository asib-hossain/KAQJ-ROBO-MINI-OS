// ============================================================
// app.h — application interface (brand-free)
//
// Apps are registered in apps/app_registry.cpp. The OS shell drives
// begin/update/draw; brand-facing strings are injected from device
// identity, never hardcoded in apps.
// ============================================================
#pragma once

#include <stdint.h>

#include <Adafruit_GFX.h>

#include "hal/input_hal.h"
#include "os_core/settings_store.h"

namespace os {

class App {
 public:
  virtual ~App() {}
  virtual const char* id() const = 0;
  virtual const char* title() const = 0;
  virtual void begin() = 0;
  virtual void update(uint32_t now, hal::InputEvent ev) = 0;
  virtual void draw(Adafruit_GFX& gfx) = 0;

  // Apps that consume the whole gesture language (the games hub uses
  // LONG_HOLD as a game/exit input) override this; the shell then does
  // NOT pre-empt LONG_HOLD as "back". Default: shell handles it.
  virtual bool consumesAllGestures() const { return false; }

  // Set (transiently) by an app that wants the shell to return to the
  // menu (e.g. the games hub on LONG_HOLD from its select screen).
  // The shell checks after every update() call.
  virtual bool exitRequested() const { return false; }
};

}  // namespace os
