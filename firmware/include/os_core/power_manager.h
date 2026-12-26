// ============================================================
// power_manager.h — sleep/wake management (ESP-side)
//
// M1 implements SOFT SLEEP: the controller stays on, the OLED panel is
// powered down (controller 0xAE) and the OS idles until touch, gyro or
// serial activity. True deep-sleep (RTC timers, GPIO wake) is deferred
// to hardware validation — documented as an M1 limitation.
// ============================================================
#pragma once

#include <stdint.h>

#include "hal/display_hal.h"
#include "hal/input_hal.h"
#include "os_core/settings_store.h"

namespace os {

enum class PowerState : uint8_t { AWAKE, SLEEPING };

class PowerManager {
 public:
  PowerManager(hal::DisplayHAL* display, hal::InputHAL* touch,
               hal::InputHAL* gyro);

  void begin(const OsSettings& settings, uint32_t now);
  void applySettings(const OsSettings& settings);

  PowerState state() const { return state_; }

  // Poll for wake triggers while sleeping / auto-sleep countdown while
  // awake. Returns an event only when a state change is requested:
  //  - TAP/HOLD/UP/DOWN while sleeping  -> wake request
  bool serialActivity = false;  // set by the CLI when bytes arrive

  // Returns true when a wake was requested this tick.
  bool tick(uint32_t now);

  // Enter soft sleep immediately (menu item "Sleep").
  void sleep(uint32_t now);

  // Wake (serial `wake` or input event).
  void wake(uint32_t now);

 private:
  hal::DisplayHAL* display_;
  hal::InputHAL* touch_;
  hal::InputHAL* gyro_;
  OsSettings settings_;
  PowerState state_;
  uint32_t lastActivity_;
};

}  // namespace os
