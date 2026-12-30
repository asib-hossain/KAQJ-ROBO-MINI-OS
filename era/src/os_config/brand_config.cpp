// ============================================================
// brand_config.cpp — Branding module implementation
//
// Assembles BrandIdentity from the GENERATED brand constants and the
// logo asset registry. This file belongs to the Branding module: it is
// the ONLY place (besides generated headers and logo assets) where
// brand-facing concepts live, and it contains no hardcoded brand text
// (the text itself comes from config/brand.json).
// ============================================================
#include "os_config/brand_config.h"

#include <stdio.h>

#include "os_config/brand_config_gen.h"

namespace brand {

namespace {

// Static identity storage; brandName changes require a rebuild, which is
// by design (compile-time default identity, deterministic and offline).
BrandIdentity g_identity = {
    /* brandName       */ brand::BRAND_NAME,
    /* brandShortName  */ brand::BRAND_SHORT_NAME,
    /* robotModelName  */ brand::ROBOT_MODEL_NAME,
    /* deviceName      */ brand::DEVICE_NAME,
    /* bootScreenText  */ brand::BOOT_SCREEN_TEXT,
    /* homeScreenTheme */ brand::HOME_SCREEN_THEME,
    /* logo            */ nullptr,   // resolved below from the registry
    /* osName          */ nullptr,   // resolved below (composed)
    /* modelFullName   */ nullptr,   // resolved below (composed)
};

char g_osName[40];
char g_modelFullName[48];

}  // namespace

const BrandIdentity& identity() {
  g_identity.logo = findLogo(brand::BRAND_LOGO);

  // "<BRAND_NAME> OS" — universal OS identity across all models.
  snprintf(g_osName, sizeof(g_osName), "%s OS", brand::BRAND_NAME);
  g_identity.osName = g_osName;

  // "<BRAND_NAME> <ROBOT_MODEL_NAME>" — e.g. "KAQJ ROBO QUBI".
  snprintf(g_modelFullName, sizeof(g_modelFullName), "%s %s",
           brand::BRAND_NAME, brand::ROBOT_MODEL_NAME);
  g_identity.modelFullName = g_modelFullName;

  return g_identity;
}

}  // namespace brand
