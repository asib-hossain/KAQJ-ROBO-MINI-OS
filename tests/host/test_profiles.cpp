// ============================================================
// test_profiles.cpp — hardware profile generation & selection
// ============================================================
#include <string.h>

#include "os_config/hardware_profile.h"
#include "os_config/hardware_profiles_gen.h"

#include "test_main.h"

void run_profile_tests() {
  // Host build selects c3-ssd1306 via -DOS_PROFILE_C3_SSD1306=1.
  const hw::HardwareProfile& p = hw::profile();
  CHECK(strcmp(p.boardId, "c3-ssd1306") == 0);
  CHECK(p.chip == hw::ChipFamily::ESP32_C3);
  CHECK(p.flashBytes == 4194304u);
  CHECK(p.display == hw::DisplayDriver::SSD1306);
  CHECK(p.displayWidth == 128 && p.displayHeight == 64);
  CHECK(p.i2cAddress == 0x3C);
  CHECK(p.sda == 4 && p.scl == 5);
  CHECK(p.touch == hw::TouchType::DIGITAL && p.touchPin == 6);
  CHECK(p.gyroPresent == false);
  CHECK(strcmp(hw::displayDriverName(p.display), "SSD1306") == 0);
  CHECK(strcmp(hw::displayDriverName(hw::DisplayDriver::SH1106), "SH1106") == 0);

  // ---- All four generated profiles ----
  CHECK(strcmp(hw::profiles::PROFILE_C3_SSD1306.boardId, "c3-ssd1306") == 0);
  CHECK(strcmp(hw::profiles::PROFILE_C3_SH1106.boardId, "c3-sh1106") == 0);
  CHECK(strcmp(hw::profiles::PROFILE_S3_SSD1306.boardId, "s3-ssd1306") == 0);
  CHECK(strcmp(hw::profiles::PROFILE_S3_SH1106.boardId, "s3-sh1106") == 0);

  CHECK(hw::profiles::PROFILE_C3_SH1106.display == hw::DisplayDriver::SH1106);
  CHECK(hw::profiles::PROFILE_C3_SH1106.sda == 4 &&
        hw::profiles::PROFILE_C3_SH1106.scl == 5);
  CHECK(hw::profiles::PROFILE_S3_SSD1306.chip == hw::ChipFamily::ESP32_S3);
  CHECK(hw::profiles::PROFILE_S3_SSD1306.flashBytes == 8388608u);
  CHECK(hw::profiles::PROFILE_S3_SSD1306.sda == 8 &&
        hw::profiles::PROFILE_S3_SSD1306.scl == 9);
  CHECK(hw::profiles::PROFILE_S3_SH1106.display == hw::DisplayDriver::SH1106);
  CHECK(hw::profiles::PROFILE_S3_SH1106.sda == 8 &&
        hw::profiles::PROFILE_S3_SH1106.scl == 9);

  // ---- ESP32-C3 Super Mini ----
  CHECK(strcmp(hw::profiles::PROFILE_C3_SUPER_MINI_SSD1306.boardId,
               "c3-super-mini-ssd1306") == 0);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SSD1306.chip == hw::ChipFamily::ESP32_C3);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SSD1306.sda == 4);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SSD1306.scl == 5);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106.display == hw::DisplayDriver::SH1106);

  // ---- ESP32-C3 Super Mini + SH1106 + PAM8403 (PWM audio) ----
  CHECK(strcmp(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PAM8403.boardId,
               "c3-super-mini-sh1106-pam8403") == 0);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PAM8403.chip ==
        hw::ChipFamily::ESP32_C3);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PAM8403.flashBytes == 4194304u);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PAM8403.display ==
        hw::DisplayDriver::SH1106);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PAM8403.displayWidth == 128 &&
        hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PAM8403.displayHeight == 64);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PAM8403.i2cAddress == 0x3C);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PAM8403.sda == 4);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PAM8403.scl == 5);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PAM8403.touchPin == 6);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PAM8403.audio ==
        hw::AudioOutputType::PWM);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PAM8403.audioPin == 7);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PAM8403.audioVolume == 50);
  CHECK(strcmp(hw::audioTypeName(hw::AudioOutputType::PWM), "PWM") == 0);
  CHECK(strcmp(hw::audioTypeName(hw::AudioOutputType::NONE), "NONE") == 0);
  // Legacy profiles keep no-audio defaults (audio section absent in JSON).
  CHECK(hw::profiles::PROFILE_C3_SSD1306.audio == hw::AudioOutputType::NONE);
  CHECK(hw::profiles::PROFILE_C3_SSD1306.audioPin == -1);
  CHECK(strcmp(hw::profiles::PROFILE_C3_SSD1306.audioDevice, "none") == 0);
  CHECK(hw::profiles::PROFILE_C3_SSD1306.audioMaxDutyPercent == 50);
  CHECK(hw::profiles::PROFILE_S3_SSD1306.audio == hw::AudioOutputType::NONE);

  // ---- ESP32-C3 Super Mini + SH1106 + Passive Buzzer (PWM, no amp) ----
  CHECK(strcmp(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER.boardId,
               "c3-super-mini-sh1106-passive-buzzer") == 0);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER.chip ==
        hw::ChipFamily::ESP32_C3);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER.flashBytes ==
        4194304u);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER.display ==
        hw::DisplayDriver::SH1106);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER.displayWidth ==
            128 &&
        hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER
                .displayHeight == 64);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER.i2cAddress ==
        0x3C);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER.sda == 4);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER.scl == 5);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER.touchPin == 6);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER.audio ==
        hw::AudioOutputType::PWM);
  CHECK(strcmp(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER
                   .audioDevice,
               "passive-buzzer") == 0);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER.audioPin == 7);
  // 0.6.4 BUZZER FIX: full symmetric drive by default (the old 40%
  // ceiling x 50% volume left the pin at ~20% duty depth — silent).
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER.audioVolume ==
        100);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER
            .audioMaxDutyPercent == 50);
  // The buzzer profile must NOT reference the PAM8403 amp anywhere.
  CHECK(strstr(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER
                   .pinStatus,
               "PAM8403") == nullptr);
  CHECK(strstr(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER
                   .hwStatus,
               "software-verified") != nullptr);  // 0.6.4 status wording
  CHECK(strstr(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER
                   .hwStatus,
               "physical re-test") != nullptr);   // loudness still needs HW
  // PAM8403 profile keeps its historical defaults (no device field in JSON).
  CHECK(strcmp(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PAM8403.audioDevice,
               "amplifier") == 0);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PAM8403.audioMaxDutyPercent ==
        50);

  // ---- 0.7.0 gyro configuration ----
  // The owner-facing Super Mini SH1106 boards enable the optional
  // MPU6050 (GY-521) on the shared I2C bus at 0x68.
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106.gyroPresent == true);
  CHECK(strcmp(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106.gyroDriver,
               "mpu6050") == 0);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106.gyroI2cAddr == 0x68);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER.gyroPresent ==
        true);
  CHECK(strcmp(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER
                   .gyroDriver,
               "mpu6050") == 0);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER.gyroI2cAddr ==
        0x68);
  // Every other profile ships gyro-disabled (enable = JSON edit + rebuild).
  CHECK(hw::profiles::PROFILE_C3_SSD1306.gyroPresent == false);
  CHECK(strcmp(hw::profiles::PROFILE_C3_SSD1306.gyroDriver, "none") == 0);
  CHECK(hw::profiles::PROFILE_C3_SH1106.gyroPresent == false);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SSD1306.gyroPresent == false);
  CHECK(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PAM8403.gyroPresent == false);
  CHECK(hw::profiles::PROFILE_ESP32_DEVKIT_V1_SSD1306.gyroPresent == false);
  CHECK(hw::profiles::PROFILE_ESP32_DEVKIT_V1_SH1106.gyroPresent == false);
  CHECK(hw::profiles::PROFILE_S3_SSD1306.gyroPresent == false);
  CHECK(hw::profiles::PROFILE_S3_SH1106.gyroPresent == false);
  // Status strings document the shared-bus wiring and pending HW test.
  CHECK(strstr(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER
                   .pinStatus,
               "0x68") != nullptr);
  CHECK(strstr(hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER
                   .hwStatus,
               "GYRO-MPU6050.md") != nullptr);

  // ---- Classic ESP32 DevKit V1 / WROOM-32 ----
  CHECK(strcmp(hw::profiles::PROFILE_ESP32_DEVKIT_V1_SSD1306.boardId,
               "esp32-devkit-v1-ssd1306") == 0);
  CHECK(hw::profiles::PROFILE_ESP32_DEVKIT_V1_SSD1306.chip == hw::ChipFamily::ESP32);
  CHECK(hw::profiles::PROFILE_ESP32_DEVKIT_V1_SSD1306.sda == 21);
  CHECK(hw::profiles::PROFILE_ESP32_DEVKIT_V1_SSD1306.scl == 22);
  CHECK(hw::profiles::PROFILE_ESP32_DEVKIT_V1_SSD1306.touchPin == 27);
  CHECK(hw::profiles::PROFILE_ESP32_DEVKIT_V1_SH1106.display == hw::DisplayDriver::SH1106);

  // S3 pin maps must carry the PROVISIONAL marker until HW evidence.
  CHECK(strstr(hw::profiles::PROFILE_S3_SSD1306.pinStatus, "PROVISIONAL") !=
        nullptr);
  CHECK(strstr(hw::profiles::PROFILE_C3_SSD1306.hwStatus, "SIMULATION") !=
        nullptr);
}
