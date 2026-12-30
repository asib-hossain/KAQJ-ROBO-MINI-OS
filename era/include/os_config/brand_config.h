// ============================================================
// brand_config.h — Branding module (compile-time defaults)
//
// The BrandIdentity struct is assembled from the GENERATED constants in
// brand_config_gen.h (source of truth: config/brand.json). Nothing in the
// OS core, HAL, navigation, apps or drivers may hardcode brand/model text;
// they call brand::identity() instead.
//
// Changing the brand:
//   1. edit config/brand.json
//   2. rebuild (the PlatformIO pre-script regenerates the header)
// No OS source file changes are needed or allowed.
// ============================================================
#pragma once

#include <stdint.h>

namespace brand {

// Logo asset registered in brand_logo_assets.cpp (firmware/src/os_config).
struct LogoAsset {
  const char* id;
  const uint8_t* bits;   // 1-bit-per-pixel, MSB-first rows (Adafruit_GFX drawBitmap)
  uint16_t width;
  uint16_t height;
};

struct BrandIdentity {
  // ---- verbatim fields from config/brand.json ----
  const char* brandName;         // BRAND_NAME         e.g. "KAQJ ROBO"
  const char* brandShortName;    // BRAND_SHORT_NAME   e.g. "KAQJ"
  const char* robotModelName;    // ROBOT_MODEL_NAME   e.g. "QUBI"
  const char* deviceName;        // DEVICE_NAME        e.g. "QUBI-01"
  const char* bootScreenText;    // BOOT_SCREEN_TEXT
  const char* homeScreenTheme;   // HOME_SCREEN_THEME  theme id for ui/theme
  // ---- logo asset (resolved from BRAND_LOGO id; null fields = no logo) ----
  const LogoAsset* logo;         // nullptr when the asset id is unknown
  // ---- composed identity strings (derived, not stored in the JSON) ----
  const char* osName;            // "<BRAND_NAME> OS"  — universal OS identity
  const char* modelFullName;     // "<BRAND_NAME> <ROBOT_MODEL_NAME>"
};

// Resolved once at startup from the generated constants + logo registry.
const BrandIdentity& identity();

// Look up a logo asset by id; returns nullptr when unknown.
const LogoAsset* findLogo(const char* id);

}  // namespace brand
