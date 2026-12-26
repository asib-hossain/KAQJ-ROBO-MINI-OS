// ============================================================
// boot_report.cpp — boot steps 1-3: console banner, hardware
// profile report, I2C bus bring-up + device scan.
// Serial anchors match docs/BOOT-AND-SERIAL-CONTRACT.md §1.
// ============================================================
#include <Arduino.h>
#include <Wire.h>

#include "hal/oled_i2c.h"
#include "os_config/device_identity.h"
#include "os_config/hardware_profile.h"
#include "os_core/os_constants.h"
#include "os_core/shell.h"

namespace shell_rt {

void bootLog(const char* msg) { Serial.println(msg); }

void bootLogStep(int step, const char* msg) {
  char buf[80];
  snprintf(buf, sizeof(buf), "[BOOT] step %d/8 %s", step, msg);
  Serial.println(buf);
}

void bootSteps1to3() {
  const device::DeviceIdentity& identity = device::instance();
  const hw::HardwareProfile& profile = hw::profile();
  char buf[96];

  // ---- 1. console + identity banner ----
  Serial.begin(115200);
  Serial.setTimeout(30);
  bootLogStep(1, "console ready (115200)");
  snprintf(buf, sizeof(buf), "[BOOT] os: %s (firmware %s)", identity.osName,
           os::FIRMWARE_VERSION);
  bootLog(buf);
  snprintf(buf, sizeof(buf), "[BOOT] brand: %s (short: %s)",
           identity.brand->brandName, identity.brand->brandShortName);
  bootLog(buf);
  snprintf(buf, sizeof(buf), "[BOOT] model: %s device: %s id: %s",
           identity.brand->robotModelName, identity.brand->deviceName,
           identity.deviceId);
  bootLog(buf);

  // ---- 2. hardware profile ----
  bootLogStep(2, "hardware profile");
  snprintf(buf, sizeof(buf), "Board id: %s", profile.boardId);  // anchor
  Serial.println(buf);
  snprintf(buf, sizeof(buf), "chip: %s flash: %u bytes", profile.chipName,
           (unsigned)profile.flashBytes);
  Serial.println(buf);
  snprintf(buf, sizeof(buf), "CPU freq (MHz): %u",  // anchor
           (unsigned)getCpuFrequencyMhz());
  Serial.println(buf);
  snprintf(buf, sizeof(buf), "pins: SDA=%d SCL=%d (%s)", (int)profile.sda,
           (int)profile.scl, profile.pinStatus);
  Serial.println(buf);

  // ---- 3. I2C bus + scan ----
  bootLogStep(3, "i2c bus");
  snprintf(buf, sizeof(buf), "[I2C] bus on SDA=%d SCL=%d", (int)profile.sda,
           (int)profile.scl);  // anchor
  bootLog(buf);
  Wire.begin(profile.sda, profile.scl);
  Wire.setClock(400000);
  uint8_t found[8];
  const int n = hal::oledScan(Wire, found, 8);
  if (n == 0) {
    bootLog("[I2C] no devices found");  // degraded anchor
  } else {
    for (int i = 0; i < n; i++) {
      snprintf(buf, sizeof(buf), "[I2C] device at 0x%02X", (unsigned)found[i]);
      bootLog(buf);
    }
  }
}

}  // namespace shell_rt
