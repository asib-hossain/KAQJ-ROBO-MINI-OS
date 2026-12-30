# ESP32 Board Support Matrix

This matrix distinguishes configured profiles from compile-verified and physically validated hardware.

| Board / module | PlatformIO board ID | Profile IDs | Status |
|---|---|---|---|
| ESP32-C3 DevKitM-1 baseline | `esp32-c3-devkitm-1` | `c3-ssd1306`, `c3-sh1106` | Existing baseline |
| ESP32-C3 Super Mini | `esp32-c3-devkitm-1` compatible generic manifest | `c3-super-mini-ssd1306`, `c3-super-mini-sh1106` | Configured; compile and physical validation pending |
| ESP32-C3 Super Mini + PAM8403 | `esp32-c3-devkitm-1` | `c3-super-mini-sh1106-pam8403` | Hardware-verified by owner test (boot, SH1106 face, touch + PWM audio init); tone/UX re-test pending on current build |
| ESP32-C3 Super Mini + Passive Buzzer | `esp32-c3-devkitm-1` | `c3-super-mini-sh1106-passive-buzzer` | Software-verified only (config validation, host tests, cross-build); passive buzzer audio NOT hardware-tested — see `PASSIVE-BUZZER-WIRING.md` |
| ESP32 DevKit V1 / WROOM-32 | `esp32dev` | `esp32-devkit-v1-ssd1306`, `esp32-devkit-v1-sh1106` | Configured; compile and physical validation pending |
| ESP32-S3 DevKitC-1 | `esp32-s3-devkitc-1` | `s3-ssd1306`, `s3-sh1106` | Existing baseline; S3 pins remain provisional |

## Wiring defaults

| Profile family | OLED SDA | OLED SCL | TTP223 OUT | Audio out |
|---|---:|---:|---:|---:|
| C3 DevKitM-1 / C3 Super Mini | GPIO4 | GPIO5 | GPIO6 | — |
| C3 Super Mini + PAM8403 | GPIO4 | GPIO5 | GPIO6 | GPIO7 (LEDC PWM) |
| C3 Super Mini + Passive Buzzer | GPIO4 | GPIO5 | GPIO6 | GPIO7 (LEDC PWM, direct drive) |
| Classic ESP32 DevKit V1 | GPIO21 | GPIO22 | GPIO27 | — |

These are external-module wiring defaults, not guaranteed onboard routing on every clone. Confirm exact board revision, exposed pins, and flash size before flashing.

### PAM8403 audio output (`c3-super-mini-sh1106-pam8403`)

The PAM8403 is an **analog-input** class-D amplifier, not an I2S/DAC device, and the
ESP32-C3 has no built-in DAC. The firmware therefore emits a LEDC square wave
(audio-frequency PWM) on **GPIO7**; volume is firmware duty scaling (profile default 50%)
plus the amplifier's own potentiometer. GPIO7 was chosen because it is unstrapped, unused
by the OS (I2C on GPIO4/5, touch on GPIO6) and outside the reserved ranges: flash
GPIO11-17, USB GPIO18/19, UART0 GPIO20/21, strapping GPIO2/3/8/9.

```
ESP32-C3 Super Mini                PAM8403 module
GPIO7  ----[R1 1k]----+------------ IN L (or IN R)   (module input coupling cap)
                      |
                     [C1 100nF]
                      |
GND  -----------------+------------ GND (common ground!)
5V    ------------------------------ VCC (5V from the board's 5V pin, USB powered)
                                   OUT L+ / OUT L- ---- 4-8 ohm speaker (<= 3 W)
```

Required/recommended external parts:

- R1 = 1 kOhm series resistor (current limiting; together with C1 an RC low-pass,
  fc ~ 1.6 kHz, that softens PWM edges before the amp input).
- C1 = 100 nF to GND (RC smoothing, see above).
- One coupling capacitor between the RC node and the amp input if the PAM8403 board
  has no input caps (bare chip wiring): 1 uF-10 uF electrolytic, + side to GPIO side.
  Typical PAM8403 breakout modules already include input capacitors and a volume pot.
- Speaker: 4-8 Ohm, <= 3 W, connected to the amplified output of the PAM8403.
- Common ground between the ESP32-C3 board and the PAM8403 module is mandatory.

Notes: GPIO7 idles LOW (LEDC duty 0) between tones, so an unwired or unpowered amp
changes nothing. A short beep (~1 kHz, 80 ms) plays once after boot as an audible
path check; serial `beep <hz>` / `volume <0-100>` repeat it on demand. Audio
loudness/fidelity of a square-wave path is a hardware-verification item.

### Passive buzzer audio output (`c3-super-mini-sh1106-passive-buzzer`)

Same LEDC square wave on **GPIO7**, but the buzzer is driven **directly** from the
GPIO — no PAM8403 module, no coupling/RC network, no speaker. The profile names its
load (`audio.device = "passive-buzzer"`) and carries a protective duty ceiling
(`audio.maxDutyPercent = 40`, percent of full scale at volume 100; amplifier profiles
keep the historical 50%). Volume scales the duty below that ceiling, and GPIO7 still
idles at duty 0 (silent) between tones. Wiring, compatible buzzer requirements,
electrical limits and the test procedure live in `PASSIVE-BUZZER-WIRING.md`.
Physical validation of the buzzer path is still pending — do not treat this profile
as hardware-verified.

## Validation gates

1. Configured: JSON profile, PlatformIO environment, compile-time selection, and host assertions exist.
2. Compile-verified: the exact PlatformIO environment exits successfully.
3. Simulation-verified: the exact runtime path passes in a simulator that represents the selected chip and display.
4. Hardware-verified: owner records board revision, flash size, pin inventory, I2C scan, OLED initialization, touch input, and boot/serial checks.

Never promote a target from another target's build. C3 DevKitM-1 compilation does not prove the Super Mini pinout; SSD1306 does not prove SH1106 runtime behavior.

## Next candidates (not yet implemented)

ESP32-S2 Saola-1, ESP32-C6 DevKitC-1, ESP32-H2 DevKitM-1, and additional ESP32-S3 module variants will be evaluated after these builds pass. Each needs verified framework support, a board manifest, flash size, and explicit pin profile.
