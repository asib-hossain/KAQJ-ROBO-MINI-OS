// ============================================================
// power_manager.cpp — sleep/wake implementation
// ============================================================
#include "os_core/power_manager.h"

namespace os {

PowerManager::PowerManager(hal::DisplayHAL* display, hal::InputHAL* touch,
                           hal::InputHAL* gyro)
    : display_(display),
      touch_(touch),
      gyro_(gyro),
      settings_{},
      state_(PowerState::AWAKE),
      lastActivity_(0) {}

void PowerManager::begin(const OsSettings& settings, uint32_t now) {
  applySettings(settings);
  state_ = PowerState::AWAKE;
  lastActivity_ = now;
}

void PowerManager::applySettings(const OsSettings& settings) {
  settings_ = settings;
}

bool PowerManager::tick(uint32_t now) {
  if (state_ == PowerState::SLEEPING) {
    // Any input event wakes; serial activity wakes too.
    if (serialActivity) {
      serialActivity = false;
      wake(now);
      return true;
    }
    const hal::InputEvent ev = touch_ ? touch_->poll(now) : hal::InputEvent::NONE;
    if (ev != hal::InputEvent::NONE) {
      wake(now);
      return true;
    }
    if (gyro_ && gyro_->ready() &&
        gyro_->poll(now) != hal::InputEvent::NONE) {
      wake(now);
      return true;
    }
    return false;
  }

  // Awake: track input for the idle countdown.
  if (serialActivity) {
    serialActivity = false;
    lastActivity_ = now;
  }
  if (touch_ && touch_->poll(now) != hal::InputEvent::NONE) lastActivity_ = now;

  const uint32_t idleSec =
      sleepTimeoutSeconds(settings_.sleepTimeout);
  if (idleSec > 0 && now - lastActivity_ >= idleSec * 1000u) {
    sleep(now);
  }
  return false;
}

void PowerManager::sleep(uint32_t now) {
  if (state_ == PowerState::SLEEPING) return;
  state_ = PowerState::SLEEPING;
  lastActivity_ = now;
  if (display_) {
    display_->clear();
    display_->present();
    display_->setPower(false);  // OLED controller 0xAE
  }
}

void PowerManager::wake(uint32_t now) {
  if (state_ == PowerState::AWAKE) return;
  state_ = PowerState::AWAKE;
  lastActivity_ = now;
  if (display_) display_->setPower(true);  // OLED controller 0xAF
}

}  // namespace os
