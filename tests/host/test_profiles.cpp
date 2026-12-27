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
