// ============================================================
// clock_app.h — clock application
// ============================================================
#pragma once

#include <Adafruit_GFX.h>

#include "apps/app.h"
#include "os_core/clock_model.h"

namespace os {

class ClockApp : public App {
 public:
  const char* id() const override { return "clock"; }
  const char* title() const override { return "Clock"; }
  void begin() override;
  void update(uint32_t now, hal::InputEvent ev) override;
  void draw(Adafruit_GFX& gfx) override;

  // Shared soft-clock model, seeded by the shell (build time) and by
  // serial `time_set`. Same instance reference for shell + app.
  ClockModel& clock() { return clock_; }

 private:
  ClockModel clock_;
};

}  // namespace os
