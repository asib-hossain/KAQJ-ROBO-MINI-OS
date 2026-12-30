// ============================================================
// brand_logo_assets.cpp — logo asset registry (Branding module)
//
// Maps BRAND_LOGO asset ids (config/brand.json) to 1-bit bitmaps.
// Adding a new brand logo = add an asset header under
// firmware/include/os_assets/ + one registry row below. The OS core,
// HAL, apps and drivers never reference a logo directly — they read
// brand::identity()->logo.
// ============================================================
#include "os_config/brand_config.h"

#include <stddef.h>
#include <string.h>

#include "os_assets/brand_logo_default.h"

namespace brand {

namespace {

const LogoAsset g_logos[] = {
    /* id       */ /* bits                  */ /* w  */ /* h  */
    { "default",  LOGO_BITS_DEFAULT,          32,    32 },
};

constexpr size_t LOGO_COUNT = sizeof(g_logos) / sizeof(g_logos[0]);

}  // namespace

const LogoAsset* findLogo(const char* id) {
  if (id == nullptr) return nullptr;
  for (size_t i = 0; i < LOGO_COUNT; i++) {
    if (strcmp(g_logos[i].id, id) == 0) return &g_logos[i];
  }
  return nullptr;
}

}  // namespace brand
