// ============================================================
// hardware_profile.h — Hardware Configuration module (brand-free)
//
// One HardwareProfile per board target. Contains chip family, display
// driver, pins, touch and optional gyro configuration. Deliberately
// contains NO brand or model identity: branding lives in the Branding
// module (config/brand.json -> brand_config_gen.h), device identity in
// device_identity.h. Values are generated from config/profiles/*.json
// (hardware_profiles_gen.h) so JSON is the human-editable source.
// ============================================================
#pragma once

#include <stdint.h>

namespace hw {

enum class DisplayDriver : uint8_t {
  SSD1306,  // runtime-verified baseline (Wokwi, tests 005/006)
  SH1106    // compile-verified / hardware-pending (no simulator model)
};

enum class ChipFamily : uint8_t {
  ESP32,
  ESP32_C3,
  ESP32_S3
};

enum class TouchType : uint8_t {
  NONE,
  DIGITAL  // TTP223-style module output, level-triggered
};

// Audio output capability of the board. The ESP32-C3 has NO built-in
// DAC; PWM means a LEDC square-wave output on a GPIO that feeds the
// analog input of an external amplifier (e.g. a PAM8403 module with
// its own input coupling). See BOARD-SUPPORT.md for the wiring notes.
enum class AudioOutputType : uint8_t {
  NONE,  // no audio output wired
  PWM    // LEDC PWM tone output on audioPin
};

struct HardwareProfile {
  const char* boardId;         // e.g. "c3-ssd1306" (boot anchor)
  ChipFamily chip;
  const char* chipName;        // e.g. "ESP32-C3"
  uint32_t flashBytes;         // 4 MB / 8 MB
  DisplayDriver display;
  uint8_t displayWidth;
  uint8_t displayHeight;
  uint8_t i2cAddress;          // display controller I2C address
  int8_t sda;                  // I2C data pin
  int8_t scl;                  // I2C clock pin
  TouchType touch;
  int8_t touchPin;             // -1 = absent
  uint8_t touchActiveLevel;    // logic level read when touched
  bool gyroPresent;            // optional gyro navigation
  const char* gyroDriver;      // "none" | "mpu6050"
  uint8_t gyroI2cAddr;
  AudioOutputType audio;       // audio output capability
  const char* audioDevice;     // what the pin drives: "none" | "amplifier"
                               // | "passive-buzzer" (informational)
  int8_t audioPin;             // PWM output GPIO, -1 = absent
  uint8_t audioVolume;         // default volume 0..100 (PWM duty scaling)
  uint8_t audioMaxDutyPercent; // duty-depth ceiling (percent of full scale at
                               // volume 100); protects GPIO / passive buzzer
  const char* pinStatus;       // provenance string from the profile JSON
  const char* hwStatus;        // validation status string from the profile JSON
};

const char* displayDriverName(DisplayDriver d);
const char* audioTypeName(AudioOutputType a);

// Compile-time selected profile for the current build (OS_PROFILE_* macro).
// Unknown/missing profile is a build error (never a silent fallback).
const HardwareProfile& profile();

}  // namespace hw
