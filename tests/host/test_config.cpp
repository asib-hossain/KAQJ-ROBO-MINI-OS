// ============================================================
// test_config.cpp — branding / device identity chain
//
// Verifies the Brand-Independent configuration chain:
// brand.json -> generated header -> BrandIdentity -> DeviceIdentity,
// plus logo registry and theme resolution.
// ============================================================
#include <string.h>

#include "os_config/brand_config.h"
#include "os_config/brand_config_gen.h"
#include "os_config/device_identity.h"
#include "ui/theme.h"

#include "test_main.h"

void run_config_tests() {
  // ---- 1. Generated brand constants (defaults from config/brand.json) ----
  // Robot model: Era (Owner instruction 2026-12; QUBI is a separate
  // future robot and must not appear in this robot's UI).
  CHECK(strcmp(brand::BRAND_NAME, "OOFROBOT") == 0);
  CHECK(strcmp(brand::BRAND_SHORT_NAME, "OOFROBOT") == 0);
  CHECK(strcmp(brand::ROBOT_MODEL_NAME, "Era") == 0);
  CHECK(strcmp(brand::DEVICE_NAME, "Era-01") == 0);
  CHECK(strcmp(brand::BRAND_LOGO, "default") == 0);
  CHECK(strcmp(brand::BOOT_SCREEN_TEXT, "OOFROBOT") == 0);
  CHECK(strcmp(brand::HOME_SCREEN_THEME, "classic-dark") == 0);

  // ---- 2. Composed identity ----
  const brand::BrandIdentity& id = brand::identity();
  CHECK(id.osName != nullptr && strcmp(id.osName, "OOFROBOT OS") == 0);
  CHECK(id.modelFullName != nullptr &&
        strcmp(id.modelFullName, "OOFROBOT Era") == 0);

  // ---- 3. Logo registry ----
  CHECK(id.logo != nullptr);
  if (id.logo) {
    CHECK(strcmp(id.logo->id, "default") == 0);
    CHECK(id.logo->width == 32);
    CHECK(id.logo->height == 32);
    CHECK(id.logo->bits != nullptr);
  }
  CHECK(brand::findLogo("nonexistent") == nullptr);
  CHECK(brand::findLogo(nullptr) == nullptr);

  // ---- 4. Device identity (pure composition + MAC formatting) ----
  const uint8_t mac[6] = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF};
  char macBuf[18];
  device::formatMac(mac, macBuf);
  CHECK(strcmp(macBuf, "AA:BB:CC:DD:EE:FF") == 0);

  const device::DeviceIdentity dev = device::make(mac);
  CHECK(dev.brand == &id);
  CHECK(strcmp(dev.deviceId, "AA:BB:CC:DD:EE:FF") == 0);
  CHECK(strcmp(dev.osName, "OOFROBOT OS") == 0);
  CHECK(strcmp(dev.modelFullName, "OOFROBOT Era") == 0);

  const uint8_t mac2[6] = {0x01, 0x02, 0x03, 0x04, 0x05, 0x06};
  const device::DeviceIdentity dev2 = device::make(mac2);
  CHECK(strcmp(dev2.deviceId, "01:02:03:04:05:06") == 0);

  // ---- 5. Theme registry (HOME_SCREEN_THEME resolution) ----
  CHECK(ui::resolveTheme("classic-dark") == ui::defaultTheme());
  const ui::Theme* light = ui::resolveTheme("classic-light");
  CHECK(light != nullptr && light->invert == true);
  CHECK(ui::resolveTheme("brand.json-garbage-id") == ui::defaultTheme());
  CHECK(ui::resolveTheme(nullptr) == ui::defaultTheme());
}
