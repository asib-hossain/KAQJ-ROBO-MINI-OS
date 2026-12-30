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

// What caused the most recent wake (startled vs gentle wake UX).
// Names prefixed WAKE_: plain INPUT/SERIAL collide with Arduino macros.
enum class WakeCause : uint8_t { WAKE_NONE = 0, WAKE_INPUT, WAKE_SERIAL };

class PowerManager {
 public:
  PowerManager(hal::DisplayHAL* display, hal::InputHAL* touch,
               hal::InputHAL* gyro);

  void begin(const OsSettings& settings, uint32_t now);
  void applySettings(const OsSettings& settings);

  PowerState state() const { return state_; }

  // Cause of the last wake transition (valid after tick() returned true).
  WakeCause wakeCause() const { return wakeCause_; }

  // The shell polls each input HAL exactly once per loop and passes the
  // events here; the manager NEVER polls the HALs itself (double-poll
  // would swallow events before the shell router sees them).
  bool serialActivity = false;  // set by the CLI when bytes arrive

  // Returns true when a wake was requested this tick:
  //  - any input event while sleeping  -> wake request
  bool tick(uint32_t now, hal::InputEvent inputEv, hal::InputEvent gyroEv);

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
  WakeCause wakeCause_;
  uint32_t lastActivity_;
};

}  // namespace os
