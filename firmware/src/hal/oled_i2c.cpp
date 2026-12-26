// ============================================================
// oled_i2c.cpp — shared I2C transport implementation
// ============================================================
#include "oled_i2c.h"

namespace hal {

bool oledProbe(TwoWire& wire, uint8_t address) {
  wire.beginTransmission(address);
  return wire.endTransmission() == 0;
}

int oledScan(TwoWire& wire, uint8_t* out, int maxOut) {
  int found = 0;
  for (uint8_t a = 0x03; a <= 0x77 && found < maxOut; a++) {
    wire.beginTransmission(a);
    if (wire.endTransmission() == 0) out[found++] = a;
  }
  return found;
}

void oledCommand(TwoWire& wire, uint8_t address, uint8_t cmd) {
  wire.beginTransmission(address);
  wire.write(0x00);  // command stream
  wire.write(cmd);
  wire.endTransmission();
}

void oledCommand2(TwoWire& wire, uint8_t address, uint8_t cmd, uint8_t arg) {
  wire.beginTransmission(address);
  wire.write(0x00);
  wire.write(cmd);
  wire.write(arg);
  wire.endTransmission();
}

void oledData(TwoWire& wire, uint8_t address, const uint8_t* data, size_t len) {
  size_t i = 0;
  while (i < len) {
    size_t chunk = (len - i > 32) ? 32 : (len - i);
    wire.beginTransmission(address);
    wire.write(0x40);  // data stream
    for (size_t k = 0; k < chunk; k++) wire.write(data[i + k]);
    wire.endTransmission();
    i += chunk;
  }
}

}  // namespace hal
