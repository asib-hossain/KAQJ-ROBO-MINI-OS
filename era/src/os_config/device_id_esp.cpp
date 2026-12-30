// ============================================================
// device_id_esp.cpp — ESP32 device-id source (ESP-only)
//
// Reads the factory MAC (unique per chip) and exposes the composed
// DeviceIdentity. This is the seam where a future persistent Robot
// Identity (NVS-backed, F3/F5/F8) would be introduced.
// ============================================================
#include "os_config/device_identity.h"

#include <esp_mac.h>

namespace device {

static DeviceIdentity g_device{};

const DeviceIdentity& instance() {
  if (g_device.brand == nullptr) {
    uint8_t mac[MAC_LEN];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    g_device = make(mac);
  }
  return g_device;
}

}  // namespace device
