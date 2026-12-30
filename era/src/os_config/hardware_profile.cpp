// ============================================================
// hardware_profile.cpp — Hardware Configuration module (brand-free)
//
// Compile-time profile selection. Exactly one OS_PROFILE_* macro is
// defined per build target in firmware/platformio.ini; the selected
// HardwareProfile comes from the GENERATED hardware_profiles_gen.h
// (source of truth: config/profiles/*.json).
// ============================================================
#include "os_config/hardware_profile.h"

#include "os_config/hardware_profiles_gen.h"

namespace hw {

const char* displayDriverName(DisplayDriver d) {
  switch (d) {
    case DisplayDriver::SSD1306: return "SSD1306";
    case DisplayDriver::SH1106: return "SH1106";
  }
  return "UNKNOWN";
}

const char* audioTypeName(AudioOutputType a) {
  switch (a) {
    case AudioOutputType::NONE: return "NONE";
    case AudioOutputType::PWM: return "PWM";
  }
  return "UNKNOWN";
}

namespace {

#if defined(OS_PROFILE_ESP32_DEVKIT_V1_SSD1306)
static constexpr const HardwareProfile& SELECTED =
    hw::profiles::PROFILE_ESP32_DEVKIT_V1_SSD1306;
#elif defined(OS_PROFILE_ESP32_DEVKIT_V1_SH1106)
static constexpr const HardwareProfile& SELECTED =
    hw::profiles::PROFILE_ESP32_DEVKIT_V1_SH1106;
#elif defined(OS_PROFILE_C3_SUPER_MINI_SSD1306)
static constexpr const HardwareProfile& SELECTED =
    hw::profiles::PROFILE_C3_SUPER_MINI_SSD1306;
#elif defined(OS_PROFILE_C3_SUPER_MINI_SH1106)
static constexpr const HardwareProfile& SELECTED =
    hw::profiles::PROFILE_C3_SUPER_MINI_SH1106;
#elif defined(OS_PROFILE_C3_SUPER_MINI_SH1106_PAM8403)
static constexpr const HardwareProfile& SELECTED =
    hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PAM8403;
#elif defined(OS_PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER)
static constexpr const HardwareProfile& SELECTED =
    hw::profiles::PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER;
#elif defined(OS_PROFILE_C3_SSD1306)
static constexpr const HardwareProfile& SELECTED =
    hw::profiles::PROFILE_C3_SSD1306;
#elif defined(OS_PROFILE_C3_SH1106)
static constexpr const HardwareProfile& SELECTED =
    hw::profiles::PROFILE_C3_SH1106;
#elif defined(OS_PROFILE_S3_SSD1306)
static constexpr const HardwareProfile& SELECTED =
    hw::profiles::PROFILE_S3_SSD1306;
#elif defined(OS_PROFILE_S3_SH1106)
static constexpr const HardwareProfile& SELECTED =
    hw::profiles::PROFILE_S3_SH1106;
#else
#error "No OS_PROFILE_* macro defined. Add one in firmware/platformio.ini."
#endif

}  // namespace

const HardwareProfile& profile() { return SELECTED; }

}  // namespace hw
