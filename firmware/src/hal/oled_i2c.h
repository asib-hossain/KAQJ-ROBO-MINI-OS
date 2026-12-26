// ============================================================
// oled_i2c.h — shared I2C transport helpers for OLED controllers
//
// Control byte protocol: 0x00 = command stream, 0x40 = data stream.
// Data transactions are chunked to 32 bytes per I2C write.
// ============================================================
#pragma once

#include <stdint.h>

#include <Wire.h>

#include "os_config/hardware_profile.h"

namespace hal {

// Scan the bus: returns true when a device ACKs at the profile address.
bool oledProbe(TwoWire& wire, uint8_t address);

// Scan the whole 7-bit range; writes found addresses (up to 8) to out,
// returns the count. Used by the boot diagnostics.
int oledScan(TwoWire& wire, uint8_t* out, int maxOut);

// Send one command byte (control byte 0x00).
void oledCommand(TwoWire& wire, uint8_t address, uint8_t cmd);

// Send a command byte with one argument byte.
void oledCommand2(TwoWire& wire, uint8_t address, uint8_t cmd, uint8_t arg);

// Send a data stream (control byte 0x40), chunked at 32 bytes.
void oledData(TwoWire& wire, uint8_t address, const uint8_t* data, size_t len);

}  // namespace hal
