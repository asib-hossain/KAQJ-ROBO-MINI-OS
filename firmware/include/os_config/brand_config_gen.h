// ============================================================
// GENERATED FILE - DO NOT EDIT BY HAND.
// Source of truth: config/brand.json
// Regenerate with: python3 scripts/generate_config_headers.py
// (The PlatformIO pre-build script re-runs this automatically.)
// ============================================================
#pragma once

#include <stdint.h>

// Device Identity and Branding Configuration (compile-time defaults).
// All OS modules read these through device_identity.h - never hardcode
// brand or model names in OS core, HAL, apps or drivers.

namespace brand {

// OS name is composed from the brand name only (never hardcoded elsewhere).
inline constexpr const char* BRAND_NAME                           = "OOFROBOT";
inline constexpr const char* BRAND_SHORT_NAME                     = "OOFROBOT";
inline constexpr const char* ROBOT_MODEL_NAME                     = "QUBI";
inline constexpr const char* DEVICE_NAME                          = "QUBI-01";
inline constexpr const char* BRAND_LOGO                           = "default";  // asset id in brand_logo_assets.cpp registry
inline constexpr const char* BOOT_SCREEN_TEXT                     = "OOFROBOT";
inline constexpr const char* HOME_SCREEN_THEME                    = "classic-dark";  // theme id resolved by ui/theme
}  // namespace brand
