// ============================================================
// GENERATED FILE - DO NOT EDIT BY HAND.
// Source of truth: config/profiles/*.json
// Regenerate with: python3 scripts/generate_config_headers.py
// (The PlatformIO pre-build script re-runs this automatically.)
// ============================================================
#pragma once

#include <stdint.h>
#include "os_config/hardware_profile.h"

// Hardware profiles - one compile-time constant per board target.
// Selected per build via OS_PROFILE_* macros in firmware/platformio.ini.
// Hardware configuration is deliberately separate from brand identity.
namespace hw {
namespace profiles {

// boardId: c3-sh1106
// pins status:      VALIDATED-SIMULATION (same bus as c3-ssd1306)
// hw validation:    COMPILE-VERIFIED / HARDWARE-PENDING (no Wokwi SH1106 model exists)
static constexpr HardwareProfile PROFILE_C3_SH1106 = {
  /* boardId        */ "c3-sh1106",
  /* chip           */ ChipFamily::ESP32_C3,
  /* chipName       */ "ESP32-C3",
  /* flashBytes     */ 4194304u,
  /* display        */ DisplayDriver::SH1106,
  /* displayWidth   */ 128u,
  /* displayHeight  */ 64u,
  /* i2cAddress     */ 0x3Cu,
  /* sda            */ 4,
  /* scl            */ 5,
  /* touch          */ TouchType::DIGITAL,
  /* touchPin       */ 6,
  /* touchActive    */ 1u,
  /* gyroPresent    */ false,
  /* gyroDriver     */ "none",
  /* gyroI2cAddr    */ 0x68u,
  /* pinStatus      */ "VALIDATED-SIMULATION (same bus as c3-ssd1306)",
  /* hwStatus       */ "COMPILE-VERIFIED / HARDWARE-PENDING (no Wokwi SH1106 model exists)",
};

// boardId: c3-ssd1306
// pins status:      VALIDATED-SIMULATION (Wokwi SSD1306, tests 005/006)
// hw validation:    SIMULATION-VERIFIED; physical ESP32-C3-MINI-1 pending (HW-*)
static constexpr HardwareProfile PROFILE_C3_SSD1306 = {
  /* boardId        */ "c3-ssd1306",
  /* chip           */ ChipFamily::ESP32_C3,
  /* chipName       */ "ESP32-C3",
  /* flashBytes     */ 4194304u,
  /* display        */ DisplayDriver::SSD1306,
  /* displayWidth   */ 128u,
  /* displayHeight  */ 64u,
  /* i2cAddress     */ 0x3Cu,
  /* sda            */ 4,
  /* scl            */ 5,
  /* touch          */ TouchType::DIGITAL,
  /* touchPin       */ 6,
  /* touchActive    */ 1u,
  /* gyroPresent    */ false,
  /* gyroDriver     */ "none",
  /* gyroI2cAddr    */ 0x68u,
  /* pinStatus      */ "VALIDATED-SIMULATION (Wokwi SSD1306, tests 005/006)",
  /* hwStatus       */ "SIMULATION-VERIFIED; physical ESP32-C3-MINI-1 pending (HW-*)",
};

// boardId: s3-sh1106
// pins status:      PROVISIONAL / HARDWARE-PENDING (promotion requires HW-0 + HW-3 evidence)
// hw validation:    COMPILE-VERIFIED / HARDWARE-PENDING
static constexpr HardwareProfile PROFILE_S3_SH1106 = {
  /* boardId        */ "s3-sh1106",
  /* chip           */ ChipFamily::ESP32_S3,
  /* chipName       */ "ESP32-S3",
  /* flashBytes     */ 8388608u,
  /* display        */ DisplayDriver::SH1106,
  /* displayWidth   */ 128u,
  /* displayHeight  */ 64u,
  /* i2cAddress     */ 0x3Cu,
  /* sda            */ 8,
  /* scl            */ 9,
  /* touch          */ TouchType::DIGITAL,
  /* touchPin       */ 6,
  /* touchActive    */ 1u,
  /* gyroPresent    */ false,
  /* gyroDriver     */ "none",
  /* gyroI2cAddr    */ 0x68u,
  /* pinStatus      */ "PROVISIONAL / HARDWARE-PENDING (promotion requires HW-0 + HW-3 evidence)",
  /* hwStatus       */ "COMPILE-VERIFIED / HARDWARE-PENDING",
};

// boardId: s3-ssd1306
// pins status:      PROVISIONAL / HARDWARE-PENDING (promotion requires HW-0 + HW-3 evidence)
// hw validation:    COMPILE-VERIFIED; build/QEMU/Wokwi results never promote the pin map
static constexpr HardwareProfile PROFILE_S3_SSD1306 = {
  /* boardId        */ "s3-ssd1306",
  /* chip           */ ChipFamily::ESP32_S3,
  /* chipName       */ "ESP32-S3",
  /* flashBytes     */ 8388608u,
  /* display        */ DisplayDriver::SSD1306,
  /* displayWidth   */ 128u,
  /* displayHeight  */ 64u,
  /* i2cAddress     */ 0x3Cu,
  /* sda            */ 8,
  /* scl            */ 9,
  /* touch          */ TouchType::DIGITAL,
  /* touchPin       */ 6,
  /* touchActive    */ 1u,
  /* gyroPresent    */ false,
  /* gyroDriver     */ "none",
  /* gyroI2cAddr    */ 0x68u,
  /* pinStatus      */ "PROVISIONAL / HARDWARE-PENDING (promotion requires HW-0 + HW-3 evidence)",
  /* hwStatus       */ "COMPILE-VERIFIED; build/QEMU/Wokwi results never promote the pin map",
};

}  // namespace profiles
}  // namespace hw
