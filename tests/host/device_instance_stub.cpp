// ============================================================
// device_instance_stub.cpp — host-test stand-in for the ESP-only
// device singleton (device_id_esp.cpp reads the factory MAC; on the
// host a fixed deterministic MAC is used instead).
// ============================================================
#include "os_config/device_identity.h"

namespace device {

const DeviceIdentity& instance() {
  static const uint8_t mac[MAC_LEN] = {0x02, 0x00, 0x00, 0x00, 0x00, 0x01};
  static const DeviceIdentity d = make(mac);
  return d;
}

}  // namespace device
