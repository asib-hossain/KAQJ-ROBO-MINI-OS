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
// Selected per build via OS_PROFILE_* macros in era/platformio.ini.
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
  /* audio          */ AudioOutputType::NONE,
  /* audioDevice    */ "none",
  /* audioPin       */ -1,
  /* audioVolume    */ 50u,
  /* audioMaxDuty   */ 50u,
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
  /* audio          */ AudioOutputType::NONE,
  /* audioDevice    */ "none",
  /* audioPin       */ -1,
  /* audioVolume    */ 50u,
  /* audioMaxDuty   */ 50u,
  /* pinStatus      */ "VALIDATED-SIMULATION (Wokwi SSD1306, tests 005/006)",
  /* hwStatus       */ "SIMULATION-VERIFIED; physical ESP32-C3-MINI-1 pending (HW-*)",
};

// boardId: c3-super-mini-sh1106-pam8403
// pins status:      OWNER-CONFIRMED WIRING (GPIO4/5 I2C, GPIO6 TTP223, GPIO7 PWM-AUDIO)
// hw validation:    HARDWARE-VERIFIED BY OWNER TEST: boots, SH1106 face renders, touch and PWM audio initialize (serial log confirmed); audio tone/UX tests pending owner re-test on this build
static constexpr HardwareProfile PROFILE_C3_SUPER_MINI_SH1106_PAM8403 = {
  /* boardId        */ "c3-super-mini-sh1106-pam8403",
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
  /* audio          */ AudioOutputType::PWM,
  /* audioDevice    */ "amplifier",
  /* audioPin       */ 7,
  /* audioVolume    */ 50u,
  /* audioMaxDuty   */ 50u,
  /* pinStatus      */ "OWNER-CONFIRMED WIRING (GPIO4/5 I2C, GPIO6 TTP223, GPIO7 PWM-AUDIO)",
  /* hwStatus       */ "HARDWARE-VERIFIED BY OWNER TEST: boots, SH1106 face renders, touch and PWM audio initialize (serial log confirmed); audio tone/UX tests pending owner re-test on this build",
};

// boardId: c3-super-mini-sh1106-passive-buzzer
// pins status:      OWNER-SPECIFIED WIRING (GPIO4/5 I2C, GPIO6 TTP223, GPIO7 PASSIVE BUZZER PWM DIRECT DRIVE; MPU6050 GY-521 SHARES THE I2C BUS AT 0x68, AD0=GND)
// hw validation:    0.6.4: tone path software-verified (canonical ledcWriteTone start, 50% symmetric ceiling, profile volume 100); buzzer loudness still requires a physical re-test (see PASSIVE-BUZZER-WIRING.md). 0.7.0: MPU6050 gyro host-tested; physical tilt navigation HARDWARE-PENDING (see docs/GYRO-MPU6050.md)
static constexpr HardwareProfile PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER = {
  /* boardId        */ "c3-super-mini-sh1106-passive-buzzer",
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
  /* gyroPresent    */ true,
  /* gyroDriver     */ "mpu6050",
  /* gyroI2cAddr    */ 0x68u,
  /* audio          */ AudioOutputType::PWM,
  /* audioDevice    */ "passive-buzzer",
  /* audioPin       */ 7,
  /* audioVolume    */ 100u,
  /* audioMaxDuty   */ 50u,
  /* pinStatus      */ "OWNER-SPECIFIED WIRING (GPIO4/5 I2C, GPIO6 TTP223, GPIO7 PASSIVE BUZZER PWM DIRECT DRIVE; MPU6050 GY-521 SHARES THE I2C BUS AT 0x68, AD0=GND)",
  /* hwStatus       */ "0.6.4: tone path software-verified (canonical ledcWriteTone start, 50% symmetric ceiling, profile volume 100); buzzer loudness still requires a physical re-test (see PASSIVE-BUZZER-WIRING.md). 0.7.0: MPU6050 gyro host-tested; physical tilt navigation HARDWARE-PENDING (see docs/GYRO-MPU6050.md)",
};

// boardId: c3-super-mini-sh1106
// pins status:      OWNER-CONFIGURABLE DEFAULT (GPIO4/5 I2C, GPIO6 TTP223); MPU6050 GY-521 SHARES THE I2C BUS AT 0x68, AD0=GND; HARDWARE-PENDING
// hw validation:    CONFIGURED ONLY; exact Super Mini revision and physical pinout not validated. 0.7.0: MPU6050 gyro host-tested; physical tilt navigation HARDWARE-PENDING (see docs/GYRO-MPU6050.md)
static constexpr HardwareProfile PROFILE_C3_SUPER_MINI_SH1106 = {
  /* boardId        */ "c3-super-mini-sh1106",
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
  /* gyroPresent    */ true,
  /* gyroDriver     */ "mpu6050",
  /* gyroI2cAddr    */ 0x68u,
  /* audio          */ AudioOutputType::NONE,
  /* audioDevice    */ "none",
  /* audioPin       */ -1,
  /* audioVolume    */ 50u,
  /* audioMaxDuty   */ 50u,
  /* pinStatus      */ "OWNER-CONFIGURABLE DEFAULT (GPIO4/5 I2C, GPIO6 TTP223); MPU6050 GY-521 SHARES THE I2C BUS AT 0x68, AD0=GND; HARDWARE-PENDING",
  /* hwStatus       */ "CONFIGURED ONLY; exact Super Mini revision and physical pinout not validated. 0.7.0: MPU6050 gyro host-tested; physical tilt navigation HARDWARE-PENDING (see docs/GYRO-MPU6050.md)",
};

// boardId: c3-super-mini-ssd1306
// pins status:      OWNER-CONFIGURABLE DEFAULT (GPIO4/5 I2C, GPIO6 TTP223); HARDWARE-PENDING
// hw validation:    CONFIGURED ONLY; exact Super Mini revision and physical pinout not validated
static constexpr HardwareProfile PROFILE_C3_SUPER_MINI_SSD1306 = {
  /* boardId        */ "c3-super-mini-ssd1306",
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
  /* audio          */ AudioOutputType::NONE,
  /* audioDevice    */ "none",
  /* audioPin       */ -1,
  /* audioVolume    */ 50u,
  /* audioMaxDuty   */ 50u,
  /* pinStatus      */ "OWNER-CONFIGURABLE DEFAULT (GPIO4/5 I2C, GPIO6 TTP223); HARDWARE-PENDING",
  /* hwStatus       */ "CONFIGURED ONLY; exact Super Mini revision and physical pinout not validated",
};

// boardId: esp32-devkit-v1-sh1106
// pins status:      COMMON DEVKIT V1 DEFAULT (GPIO21/22 I2C, GPIO27 TTP223); HARDWARE-PENDING
// hw validation:    CONFIGURED ONLY; exact WROOM module flash and physical wiring not validated
static constexpr HardwareProfile PROFILE_ESP32_DEVKIT_V1_SH1106 = {
  /* boardId        */ "esp32-devkit-v1-sh1106",
  /* chip           */ ChipFamily::ESP32,
  /* chipName       */ "ESP32",
  /* flashBytes     */ 4194304u,
  /* display        */ DisplayDriver::SH1106,
  /* displayWidth   */ 128u,
  /* displayHeight  */ 64u,
  /* i2cAddress     */ 0x3Cu,
  /* sda            */ 21,
  /* scl            */ 22,
  /* touch          */ TouchType::DIGITAL,
  /* touchPin       */ 27,
  /* touchActive    */ 1u,
  /* gyroPresent    */ false,
  /* gyroDriver     */ "none",
  /* gyroI2cAddr    */ 0x68u,
  /* audio          */ AudioOutputType::NONE,
  /* audioDevice    */ "none",
  /* audioPin       */ -1,
  /* audioVolume    */ 50u,
  /* audioMaxDuty   */ 50u,
  /* pinStatus      */ "COMMON DEVKIT V1 DEFAULT (GPIO21/22 I2C, GPIO27 TTP223); HARDWARE-PENDING",
  /* hwStatus       */ "CONFIGURED ONLY; exact WROOM module flash and physical wiring not validated",
};

// boardId: esp32-devkit-v1-ssd1306
// pins status:      COMMON DEVKIT V1 DEFAULT (GPIO21/22 I2C, GPIO27 TTP223); HARDWARE-PENDING
// hw validation:    CONFIGURED ONLY; exact WROOM module flash and physical wiring not validated
static constexpr HardwareProfile PROFILE_ESP32_DEVKIT_V1_SSD1306 = {
  /* boardId        */ "esp32-devkit-v1-ssd1306",
  /* chip           */ ChipFamily::ESP32,
  /* chipName       */ "ESP32",
  /* flashBytes     */ 4194304u,
  /* display        */ DisplayDriver::SSD1306,
  /* displayWidth   */ 128u,
  /* displayHeight  */ 64u,
  /* i2cAddress     */ 0x3Cu,
  /* sda            */ 21,
  /* scl            */ 22,
  /* touch          */ TouchType::DIGITAL,
  /* touchPin       */ 27,
  /* touchActive    */ 1u,
  /* gyroPresent    */ false,
  /* gyroDriver     */ "none",
  /* gyroI2cAddr    */ 0x68u,
  /* audio          */ AudioOutputType::NONE,
  /* audioDevice    */ "none",
  /* audioPin       */ -1,
  /* audioVolume    */ 50u,
  /* audioMaxDuty   */ 50u,
  /* pinStatus      */ "COMMON DEVKIT V1 DEFAULT (GPIO21/22 I2C, GPIO27 TTP223); HARDWARE-PENDING",
  /* hwStatus       */ "CONFIGURED ONLY; exact WROOM module flash and physical wiring not validated",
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
  /* audio          */ AudioOutputType::NONE,
  /* audioDevice    */ "none",
  /* audioPin       */ -1,
  /* audioVolume    */ 50u,
  /* audioMaxDuty   */ 50u,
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
  /* audio          */ AudioOutputType::NONE,
  /* audioDevice    */ "none",
  /* audioPin       */ -1,
  /* audioVolume    */ 50u,
  /* audioMaxDuty   */ 50u,
  /* pinStatus      */ "PROVISIONAL / HARDWARE-PENDING (promotion requires HW-0 + HW-3 evidence)",
  /* hwStatus       */ "COMPILE-VERIFIED; build/QEMU/Wokwi results never promote the pin map",
};

}  // namespace profiles
}  // namespace hw
