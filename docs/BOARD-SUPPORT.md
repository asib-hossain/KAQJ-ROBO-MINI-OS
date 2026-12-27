# ESP32 Board Support Matrix

This matrix distinguishes configured profiles from compile-verified and physically validated hardware.

| Board / module | PlatformIO board ID | Profile IDs | Status |
|---|---|---|---|
| ESP32-C3 DevKitM-1 baseline | `esp32-c3-devkitm-1` | `c3-ssd1306`, `c3-sh1106` | Existing baseline |
| ESP32-C3 Super Mini | `esp32-c3-devkitm-1` compatible generic manifest | `c3-super-mini-ssd1306`, `c3-super-mini-sh1106` | Configured; compile and physical validation pending |
| ESP32 DevKit V1 / WROOM-32 | `esp32dev` | `esp32-devkit-v1-ssd1306`, `esp32-devkit-v1-sh1106` | Configured; compile and physical validation pending |
| ESP32-S3 DevKitC-1 | `esp32-s3-devkitc-1` | `s3-ssd1306`, `s3-sh1106` | Existing baseline; S3 pins remain provisional |

## Wiring defaults

| Profile family | OLED SDA | OLED SCL | TTP223 OUT |
|---|---:|---:|---:|
| C3 DevKitM-1 / C3 Super Mini | GPIO4 | GPIO5 | GPIO6 |
| Classic ESP32 DevKit V1 | GPIO21 | GPIO22 | GPIO27 |

These are external-module wiring defaults, not guaranteed onboard routing on every clone. Confirm exact board revision, exposed pins, and flash size before flashing.

## Validation gates

1. Configured: JSON profile, PlatformIO environment, compile-time selection, and host assertions exist.
2. Compile-verified: the exact PlatformIO environment exits successfully.
3. Simulation-verified: the exact runtime path passes in a simulator that represents the selected chip and display.
4. Hardware-verified: owner records board revision, flash size, pin inventory, I2C scan, OLED initialization, touch input, and boot/serial checks.

Never promote a target from another target's build. C3 DevKitM-1 compilation does not prove the Super Mini pinout; SSD1306 does not prove SH1106 runtime behavior.

## Next candidates (not yet implemented)

ESP32-S2 Saola-1, ESP32-C6 DevKitC-1, ESP32-H2 DevKitM-1, and additional ESP32-S3 module variants will be evaluated after these builds pass. Each needs verified framework support, a board manifest, flash size, and explicit pin profile.
