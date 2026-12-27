// ============================================================
// device_identity.h — Device Identity module
//
// Separates DEVICE identity (this physical robot) from BRAND identity
// (the product family). Adds the runtime-unique device id (MAC-derived)
// on top of the compile-time defaults. A future persistent Robot
// Identity (NVS-backed overrides for model/name per F3–F8 of the
// architecture record) plugs in here WITHOUT touching OS core.
// ============================================================
#pragma once

#include <stddef.h>
#include <stdint.h>
#include "os_config/brand_config.h"

namespace device {

constexpr size_t MAC_LEN = 6;

struct DeviceIdentity {
  const brand::BrandIdentity* brand;  // pointer into the branding module
  char deviceId[18];                  // "AA:BB:CC:DD:EE:FF" + NUL, MAC-derived
  char modelFullName[48];             // "<BRAND_NAME> <ROBOT_MODEL_NAME>"
  char osName[40];                    // "<BRAND_NAME> OS"
};

// Initialize from the branding module + 6 MAC bytes (pure; used by tests).
DeviceIdentity make(const uint8_t mac[MAC_LEN]);

// Format "AA:BB:CC:DD:EE:FF" (pure; used by tests).
void formatMac(const uint8_t mac[MAC_LEN], char out[18]);

// ESP-only: lazily initialized singleton reading the factory MAC
// (implemented in device_id_esp.cpp; not compiled for host tests).
const DeviceIdentity& instance();

}  // namespace device
