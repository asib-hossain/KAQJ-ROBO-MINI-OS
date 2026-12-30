// ============================================================
// device_identity.cpp — Device Identity module (pure logic)
//
// Composes the per-device identity from the branding module and a
// MAC-derived unique device id. Host-testable (no ESP APIs here).
// ============================================================
#include "os_config/device_identity.h"

#include <stdio.h>

namespace device {

void formatMac(const uint8_t mac[MAC_LEN], char out[18]) {
  snprintf(out, 18, "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2],
           mac[3], mac[4], mac[5]);
}

DeviceIdentity make(const uint8_t mac[MAC_LEN]) {
  DeviceIdentity d{};
  d.brand = &brand::identity();
  formatMac(mac, d.deviceId);
  snprintf(d.modelFullName, sizeof(d.modelFullName), "%s %s",
           d.brand->brandName, d.brand->robotModelName);
  snprintf(d.osName, sizeof(d.osName), "%s OS", d.brand->brandName);
  return d;
}

}  // namespace device
