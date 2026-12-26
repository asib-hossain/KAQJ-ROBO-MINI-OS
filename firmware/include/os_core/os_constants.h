// ============================================================
// os_constants.h — OS-wide constants (brand-free)
// ============================================================
#pragma once

#include <stdint.h>

namespace os {

// Firmware version — intentionally separate from any brand/model identity
// (future Robot Identity storage also stays separate from versioning).
constexpr const char* FIRMWARE_VERSION = "0.1.0-m1";

// Frame cadence (~30 fps) inherited from the verified face engine tests.
constexpr uint32_t FRAME_MS = 33;

// Boot screen dwell time.
constexpr uint32_t BOOT_SCREEN_MS = 1200;

// Serial CLI line length limit.
constexpr size_t CLI_LINE_MAX = 64;

// Input semantics (single-touch + optional gyro):
constexpr uint32_t TOUCH_TAP_MS = 600;
constexpr uint32_t TOUCH_HOLD_MS = 600;

}  // namespace os
